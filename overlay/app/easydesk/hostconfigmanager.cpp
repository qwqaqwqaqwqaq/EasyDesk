#include "hostconfigmanager.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QProcess>
#include <QSslError>
#include <QUrl>

namespace EasyDesk {

HostConfigManager::HostConfigManager(QObject *parent)
    : QObject(parent) {
}

void HostConfigManager::setApiCredentials(const QString &apiUser, const QString &apiPass) {
    m_apiUser = apiUser;
    m_apiPass = apiPass;
}

void HostConfigManager::setBusy(bool b) {
    if (m_busy != b) {
        m_busy = b;
        emit busyChanged();
    }
}

QNetworkRequest HostConfigManager::buildLocalRequest(const QString &path) const {
    QUrl url;
    url.setScheme(QStringLiteral("https"));
    url.setHost(QStringLiteral("127.0.0.1"));
    url.setPort(47990);
    url.setPath(path);

    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    req.setTransferTimeout(4000);
    const QByteArray token = (m_apiUser + QLatin1Char(':') + m_apiPass).toUtf8().toBase64();
    req.setRawHeader("Authorization", QByteArrayLiteral("Basic ") + token);
    return req;
}

void HostConfigManager::fetchConfig() {
    if (m_apiUser.isEmpty() || m_apiPass.isEmpty()) {
        m_hostReachable = false;
        m_statusMessage = QStringLiteral("请先登录账号以连接本机被控服务");
        emit hostStateChanged();
        return;
    }

    setBusy(true);
    QNetworkReply *reply = m_nam.get(buildLocalRequest(QStringLiteral("/api/config")));
    connect(reply, &QNetworkReply::sslErrors, reply, [reply](const QList<QSslError> &) {
        reply->ignoreSslErrors();
    });

    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        const int httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray body = reply->readAll();
        const QNetworkReply::NetworkError netErr = reply->error();
        reply->deleteLater();
        setBusy(false);

        if (netErr == QNetworkReply::NoError && httpStatus == 200) {
            const QJsonDocument doc = QJsonDocument::fromJson(body);
            if (doc.isObject()) {
                m_hostConfig = doc.object().toVariantMap();
                m_hostReachable = true;
                m_statusMessage = QStringLiteral("本机被控服务运行中（Apollo / Sunshine）");
                emit hostConfigChanged();
                emit hostStateChanged();
                return;
            }
        }

        m_hostReachable = false;
        if (httpStatus == 401 || httpStatus == 403) {
            m_statusMessage = QStringLiteral("本机已运行被控服务，但凭据尚未同步（点击“同步本机被控服务”）");
        } else {
            m_statusMessage = QStringLiteral("本机被控服务未运行或未安装（点击“一键配置本机被控”）");
        }
        emit hostStateChanged();
    });
}

void HostConfigManager::saveConfig(const QVariantMap &updates) {
    if (!m_hostReachable) {
        emit configSaved(false, QStringLiteral("本机被控服务未连接，无法保存配置"));
        return;
    }

    QVariantMap merged = m_hostConfig;
    for (auto it = updates.cbegin(); it != updates.cend(); ++it) {
        merged.insert(it.key(), it.value());
    }
    // Always preserve lan access so EasyTier auto-pairing continues to work
    merged.insert(QStringLiteral("origin_web_ui_allowed"), QStringLiteral("lan"));

    setBusy(true);
    const QJsonObject obj = QJsonObject::fromVariantMap(merged);
    QNetworkReply *reply = m_nam.post(buildLocalRequest(QStringLiteral("/api/config")),
                                      QJsonDocument(obj).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::sslErrors, reply, [reply](const QList<QSslError> &) {
        reply->ignoreSslErrors();
    });

    connect(reply, &QNetworkReply::finished, this, [this, reply, merged]() {
        const int httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QNetworkReply::NetworkError netErr = reply->error();
        const QString errStr = reply->errorString();
        reply->deleteLater();
        setBusy(false);

        if (netErr == QNetworkReply::NoError && httpStatus >= 200 && httpStatus < 300) {
            m_hostConfig = merged;
            emit hostConfigChanged();
            emit configSaved(true, QStringLiteral("被控端配置已保存并生效"));
        } else {
            emit configSaved(false, QStringLiteral("保存失败（HTTP %1）：%2").arg(httpStatus).arg(errStr));
        }
    });
}

void HostConfigManager::runHostInstallHelper(const QString &vpsUrl,
                                             const QString &username,
                                             const QString &password,
                                             const QString &networkName,
                                             const QString &networkSecret,
                                             const QString &hostname,
                                             bool installEasyTier,
                                             int managedRpcPort) {
    setBusy(true);
    const QString appDir = QCoreApplication::applicationDirPath();

#ifdef Q_OS_WIN
    QString scriptPath = QDir(appDir).filePath(QStringLiteral("easydesk-host-config.ps1"));
    if (!QFileInfo::exists(scriptPath)) {
        setBusy(false);
        emit hostHelperFinished(false, QStringLiteral("未找到 Windows 服务配置脚本：%1").arg(scriptPath));
        return;
    }

    auto escapePs = [](QString s) {
        return s.replace(QLatin1Char('\''), QStringLiteral("''"));
    };

    QString innerCmd;
    if (installEasyTier) {
        innerCmd += QStringLiteral(
            "& '%1' -Action install-easytier -VpsUrl '%2' -NetworkName '%3' -NetworkSecret '%4' -Hostname '%5' -BinDir '%6' -RpcPort %7; "
        ).arg(
            escapePs(scriptPath),
            escapePs(vpsUrl),
            escapePs(networkName),
            escapePs(networkSecret),
            escapePs(hostname),
            escapePs(appDir),
            QString::number(managedRpcPort)
        );
    }
    if (!m_apiPass.isEmpty()) {
        innerCmd += QStringLiteral(
            "& '%1' -Action configure-host -HostUser '%2' -HostPass '%3' -Hostname '%4'"
        ).arg(
            escapePs(scriptPath),
            escapePs(m_apiUser),
            escapePs(m_apiPass),
            escapePs(hostname)
        );
    }

    if (innerCmd.trimmed().isEmpty()) {
        setBusy(false);
        emit hostHelperFinished(false, QStringLiteral("当前模式无需安装 EasyTier 且未设置被控 API 凭据"));
        return;
    }

    const QString launcher = QStringLiteral(
        "Start-Process powershell.exe -Verb RunAs -Wait -ArgumentList @('-NoProfile','-ExecutionPolicy','Bypass','-Command', \"%1\")"
    ).arg(QString(innerCmd).replace(QLatin1Char('"'), QStringLiteral("`\"")));

    QProcess *proc = new QProcess(this);
    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, [this, proc, installEasyTier](int exitCode, QProcess::ExitStatus status) {
        const QString err = QString::fromLocal8Bit(proc->readAllStandardError()).trimmed();
        proc->deleteLater();
        setBusy(false);
        if (status == QProcess::NormalExit && exitCode == 0) {
            emit hostHelperFinished(true, installEasyTier
                                              ? QStringLiteral("本机 EasyTier（独立端口）与 Apollo 被控服务配置完成")
                                              : QStringLiteral("本机 Apollo 被控服务已同步（未改动系统现有 EasyTier）"));
            fetchConfig();
        } else {
            emit hostHelperFinished(false, err.isEmpty() ? QStringLiteral("管理员授权取消或执行失败") : err);
        }
    });
    proc->start(QStringLiteral("powershell.exe"),
                {QStringLiteral("-NoProfile"), QStringLiteral("-ExecutionPolicy"),
                 QStringLiteral("Bypass"), QStringLiteral("-Command"), launcher});
#elif defined(Q_OS_LINUX)
    QStringList candidates = {
        QDir(appDir).filePath(QStringLiteral("../share/easydesk/linux-host-install.sh")),
        QDir(appDir).filePath(QStringLiteral("linux-host-install.sh")),
        QStringLiteral("/usr/local/share/easydesk/linux-host-install.sh")
    };
    QString scriptPath;
    for (const QString &c : candidates) {
        if (QFileInfo::exists(c)) {
            scriptPath = QFileInfo(c).canonicalFilePath();
            break;
        }
    }
    if (scriptPath.isEmpty()) {
        setBusy(false);
        emit hostHelperFinished(false, QStringLiteral("未找到 Linux 被控配置脚本 linux-host-install.sh"));
        return;
    }

    QStringList args;
    args << QStringLiteral("bash") << scriptPath
         << QStringLiteral("--vps") << (vpsUrl.isEmpty() ? QStringLiteral("tcp://127.0.0.1:11010") : vpsUrl)
         << QStringLiteral("--user") << username
         << QStringLiteral("--password") << password
         << QStringLiteral("--hostname") << hostname
         << QStringLiteral("--et-bin-dir") << appDir
         << QStringLiteral("--rpc-port") << QString::number(managedRpcPort)
         << QStringLiteral("--desktop-user") << qEnvironmentVariable("USER");
    if (!installEasyTier) {
        args << QStringLiteral("--skip-easytier");
    }

    QProcess *proc = new QProcess(this);
    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, [this, proc, installEasyTier](int exitCode, QProcess::ExitStatus status) {
        const QString out = QString::fromUtf8(proc->readAllStandardOutput()).trimmed();
        const QString err = QString::fromUtf8(proc->readAllStandardError()).trimmed();
        proc->deleteLater();
        setBusy(false);
        if (status == QProcess::NormalExit && exitCode == 0) {
            emit hostHelperFinished(true, installEasyTier
                                              ? QStringLiteral("本机 Linux systemd 被控服务配置成功（独立端口隔离）")
                                              : QStringLiteral("本机 Sunshine 被控服务已同步（未改动现有 EasyTier）"));
            fetchConfig();
        } else {
            emit hostHelperFinished(false, err.isEmpty() ? out.right(200) : err.right(200));
        }
    });
    Q_UNUSED(networkName);
    Q_UNUSED(networkSecret);
    proc->start(QStringLiteral("pkexec"), args);
#else
    Q_UNUSED(vpsUrl);
    Q_UNUSED(username);
    Q_UNUSED(password);
    Q_UNUSED(networkName);
    Q_UNUSED(networkSecret);
    Q_UNUSED(hostname);
    Q_UNUSED(installEasyTier);
    Q_UNUSED(managedRpcPort);
    setBusy(false);
    emit hostHelperFinished(false, QStringLiteral("当前操作系统暂不支持自动安装被控服务"));
#endif
}

} // namespace EasyDesk
