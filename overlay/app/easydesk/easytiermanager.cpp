#include "easytiermanager.h"
#include "easytierpeerparser.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>

namespace EasyDesk {

EasyTierManager::EasyTierManager(QObject *parent)
    : QObject(parent) {
    m_pollTimer.setInterval(3000);
    connect(&m_pollTimer, &QTimer::timeout, this, &EasyTierManager::pollPeersNow);
}

EasyTierManager::~EasyTierManager() {
    stop();
}

QString EasyTierManager::findBinary(const QString &baseName) {
    QStringList candidateNames;
    if (baseName == QLatin1String("easytier-core")) {
        candidateNames << QStringLiteral("easydesk-et-core") << QStringLiteral("easytier-core");
    } else if (baseName == QLatin1String("easytier-cli")) {
        candidateNames << QStringLiteral("easydesk-et-cli") << QStringLiteral("easytier-cli");
    } else {
        candidateNames << baseName;
    }

    const QString appDir = QCoreApplication::applicationDirPath();
    const QStringList searchDirs = {
        appDir,
        QDir(appDir).filePath(QStringLiteral("easytier")),
        QDir(appDir).filePath(QStringLiteral("../bin")),
        QStringLiteral("/opt/easydesk/bin"),
        QStringLiteral("/usr/local/bin"),
        QStringLiteral("/usr/bin")
    };

    for (const QString &rawName : candidateNames) {
#ifdef Q_OS_WIN
        const QString exeName = rawName.endsWith(QLatin1String(".exe"), Qt::CaseInsensitive)
                                    ? rawName
                                    : (rawName + QStringLiteral(".exe"));
#else
        const QString exeName = rawName;
#endif
        for (const QString &dir : searchDirs) {
            const QString full = QDir(dir).filePath(exeName);
            if (QFileInfo::exists(full) && QFileInfo(full).isExecutable()) {
                return QFileInfo(full).canonicalFilePath();
            }
        }
        const QString inPath = QStandardPaths::findExecutable(exeName);
        if (!inPath.isEmpty()) {
            return inPath;
        }
    }

    return QString();
}

void EasyTierManager::setState(ConnectionState st) {
    if (m_state != st) {
        m_state = st;
        emit stateChanged(m_state);
    }
}

void EasyTierManager::setExternalDetected(bool detected) {
    if (m_externalDetected != detected) {
        m_externalDetected = detected;
        emit externalDetectedChanged(m_externalDetected);
    }
}

void EasyTierManager::start(const QString &vpsPeerUrl,
                            const QString &networkName,
                            const QString &networkSecret,
                            const QString &hostname,
                            int rpcPort,
                            bool latencyFirst) {
    stop();

    m_externalProbeOnly = false;
    m_vpsPeerUrl = vpsPeerUrl.trimmed();
    m_networkName = networkName.trimmed();
    m_networkSecret = networkSecret.trimmed();
    m_hostname = hostname.trimmed();
    m_rpcPort = rpcPort;
    m_latencyFirst = latencyFirst;
    m_lastError.clear();
    m_consecutivePollFailures = 0;

    if (m_networkName.isEmpty() || m_networkSecret.isEmpty()) {
        m_lastError = QStringLiteral("EasyTier 网络凭据为空");
        setState(Error);
        emit errorOccurred(m_lastError);
        return;
    }

    setState(Connecting);
    probeExistingServiceThenStart();
}

void EasyTierManager::startExternalProbe(int externalRpcPort) {
    stop();

    m_externalProbeOnly = true;
    m_rpcPort = (externalRpcPort > 0 && externalRpcPort <= 65535) ? externalRpcPort : kDefaultExternalRpcPort;
    m_lastError.clear();
    m_consecutivePollFailures = 0;
    setExternalDetected(false);

    // Stay in Disconnected/Connected cleanly without spawning any process
    setState(Disconnected);

    const QString cliBin = findBinary(QStringLiteral("easytier-cli"));
    if (cliBin.isEmpty()) {
        return;
    }

    m_pollTimer.start();
    pollPeersNow();
}

void EasyTierManager::stop() {
    m_pollTimer.stop();
    m_attachedToService = false;
    m_externalProbeOnly = false;
    m_pollInFlight = false;
    setExternalDetected(false);

    if (m_coreProcess) {
        disconnect(m_coreProcess, nullptr, this, nullptr);
        if (m_coreProcess->state() != QProcess::NotRunning) {
            m_coreProcess->terminate();
            if (!m_coreProcess->waitForFinished(1500)) {
                m_coreProcess->kill();
                m_coreProcess->waitForFinished(1000);
            }
        }
        m_coreProcess->deleteLater();
        m_coreProcess = nullptr;
    }

    if (!m_localVirtualIp.isEmpty()) {
        m_localVirtualIp.clear();
        emit localVirtualIpChanged(m_localVirtualIp);
    }

    setState(Disconnected);
}

void EasyTierManager::probeExistingServiceThenStart() {
    const QString cliBin = findBinary(QStringLiteral("easytier-cli"));
    if (cliBin.isEmpty()) {
        m_lastError = QStringLiteral("未找到 easytier-cli 可执行文件，请检查安装包是否完整");
        setState(Error);
        emit errorOccurred(m_lastError);
        return;
    }

    // Check if EasyDesk's own isolated EasyTier service is already serving m_rpcPort
    QProcess *probe = new QProcess(this);
    connect(probe, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, [this, probe](int exitCode, QProcess::ExitStatus exitStatus) {
        const QByteArray out = probe->readAllStandardOutput();
        probe->deleteLater();

        if (m_state == Disconnected || m_externalProbeOnly) {
            return;
        }

        if (exitStatus == QProcess::NormalExit && exitCode == 0) {
            if (out.contains(m_networkName.toUtf8())) {
                m_attachedToService = true;
                setState(Connected);
                m_pollTimer.start();
                pollPeersNow();
                return;
            }
        }

        launchChildProcess();
    });

    probe->start(cliBin, {
        QStringLiteral("-p"), QStringLiteral("127.0.0.1:%1").arg(m_rpcPort),
        QStringLiteral("-o"), QStringLiteral("json"),
        QStringLiteral("node")
    });
}

void EasyTierManager::launchChildProcess() {
    const QString coreBin = findBinary(QStringLiteral("easytier-core"));
    if (coreBin.isEmpty()) {
        m_lastError = QStringLiteral("未找到 easytier-core 可执行文件，请检查安装包是否完整");
        setState(Error);
        emit errorOccurred(m_lastError);
        return;
    }

    const QString dataDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dataDir);
    m_configFilePath = QDir(dataDir).filePath(QStringLiteral("easytier-session.toml"));

    const QString toml = EasyTierPeerParser::generateConfigToml(
        m_hostname,
        m_networkName,
        m_networkSecret,
        m_vpsPeerUrl,
        m_rpcPort,
        QStringLiteral("easydesk0"),
        m_latencyFirst
    );

    QFile cfgFile(m_configFilePath);
    if (!cfgFile.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        m_lastError = QStringLiteral("无法写入 EasyTier 配置文件：%1").arg(m_configFilePath);
        setState(Error);
        emit errorOccurred(m_lastError);
        return;
    }
    cfgFile.write(toml.toUtf8());
    cfgFile.close();
    cfgFile.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);

    m_attachedToService = false;
    m_coreProcess = new QProcess(this);
    m_coreProcess->setProcessChannelMode(QProcess::MergedChannels);

    connect(m_coreProcess, &QProcess::readyReadStandardOutput, this, [this]() {
        if (!m_coreProcess) return;
        const QString chunk = QString::fromUtf8(m_coreProcess->readAllStandardOutput());
        if (chunk.contains(QLatin1String("Operation not permitted"), Qt::CaseInsensitive) ||
            chunk.contains(QLatin1String("Access is denied"), Qt::CaseInsensitive) ||
            chunk.contains(QLatin1String("Permission denied"), Qt::CaseInsensitive)) {
            m_lastError = QStringLiteral("创建虚拟网卡权限不足：请点击「配置中心 → 一键配置开机被控服务」或切换为「内网 / 复用组网」模式");
            emit errorOccurred(m_lastError);
        }
    });

    connect(m_coreProcess, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, [this](int exitCode, QProcess::ExitStatus exitStatus) {
        if (m_state == Disconnected || m_externalProbeOnly) {
            return;
        }
        m_pollTimer.stop();
        if (m_lastError.isEmpty()) {
            m_lastError = QStringLiteral("EasyTier 进程已退出（code=%1, status=%2），如需虚拟网卡权限请安装本机后台服务或切换内网模式")
                              .arg(exitCode)
                              .arg(static_cast<int>(exitStatus));
        }
        setState(Error);
        emit errorOccurred(m_lastError);
    });

    m_coreProcess->start(coreBin, {
        QStringLiteral("--rpc-portal"), QStringLiteral("127.0.0.1:%1").arg(m_rpcPort),
        QStringLiteral("--config-file"), m_configFilePath
    });
    if (!m_coreProcess->waitForStarted(3000)) {
        m_lastError = QStringLiteral("启动 easytier-core 失败：%1").arg(m_coreProcess->errorString());
        setState(Error);
        emit errorOccurred(m_lastError);
        return;
    }

    m_pollTimer.start();
    QTimer::singleShot(1200, this, &EasyTierManager::pollPeersNow);
}

void EasyTierManager::pollPeersNow() {
    if (m_pollInFlight) {
        return;
    }
    if (!m_externalProbeOnly && m_state == Disconnected) {
        return;
    }

    const QString cliBin = findBinary(QStringLiteral("easytier-cli"));
    if (cliBin.isEmpty()) {
        return;
    }

    m_pollInFlight = true;
    QProcess *cli = new QProcess(this);
    connect(cli, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, [this, cli](int exitCode, QProcess::ExitStatus exitStatus) {
        const QByteArray out = cli->readAllStandardOutput();
        const QByteArray err = cli->readAllStandardError();
        cli->deleteLater();
        m_pollInFlight = false;
        handlePeerCliFinished(exitCode, exitStatus, out, err);
    });

    cli->start(cliBin, {
        QStringLiteral("-p"), QStringLiteral("127.0.0.1:%1").arg(m_rpcPort),
        QStringLiteral("-o"), QStringLiteral("json"),
        QStringLiteral("peer")
    });
}

void EasyTierManager::handlePeerCliFinished(int exitCode,
                                            QProcess::ExitStatus exitStatus,
                                            const QByteArray &stdoutData,
                                            const QByteArray &stderrData) {
    if (!m_externalProbeOnly && m_state == Disconnected) {
        return;
    }

    if (exitStatus != QProcess::NormalExit || exitCode != 0) {
        if (m_externalProbeOnly) {
            // In LAN/Reuse mode, absence of an external EasyTier instance is completely normal (pure LAN mode).
            setExternalDetected(false);
            if (!m_localVirtualIp.isEmpty()) {
                m_localVirtualIp.clear();
                emit localVirtualIpChanged(m_localVirtualIp);
            }
            emit peersUpdated({});
            return;
        }

        ++m_consecutivePollFailures;
        if (m_consecutivePollFailures >= 5 && m_state == Connecting) {
            const QString errTxt = QString::fromUtf8(stderrData).trimmed();
            m_lastError = errTxt.isEmpty()
                              ? QStringLiteral("无法连接 EasyTier RPC 端口 127.0.0.1:%1").arg(m_rpcPort)
                              : errTxt.left(180);
            setState(Error);
            emit errorOccurred(m_lastError);
        }
        return;
    }

    m_consecutivePollFailures = 0;
    const ParsedPeerSnapshot snap = EasyTierPeerParser::parsePeerJson(stdoutData);
    if (!snap.parseOk) {
        return;
    }

    if (!snap.localIpv4.isEmpty() && snap.localIpv4 != m_localVirtualIp) {
        m_localVirtualIp = snap.localIpv4;
        emit localVirtualIpChanged(m_localVirtualIp);
    }

    if (m_externalProbeOnly) {
        setExternalDetected(true);
    } else if (m_state != Connected && !snap.localIpv4.isEmpty()) {
        setState(Connected);
    }

    emit peersUpdated(snap.remotePeers);
}

} // namespace EasyDesk
