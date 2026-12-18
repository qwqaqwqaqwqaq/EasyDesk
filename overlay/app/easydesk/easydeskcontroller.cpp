#include "easydeskcontroller.h"

#include "settings/streamingpreferences.h"

#include <QClipboard>
#include <QDateTime>
#include <QGuiApplication>
#include <QHostInfo>
#include <QJsonDocument>
#include <QQmlEngine>
#include <QReadLocker>
#include <QSettings>

namespace EasyDesk {

namespace {

constexpr const char *kSettingsGroup = "EasyDesk";

QString obfuscateSecret(const QString &plain) {
    if (plain.isEmpty()) return QString();
    QByteArray raw = plain.toUtf8();
    const QByteArray mask = QByteArrayLiteral("EasyDeskLocalKeyV1!");
    for (int i = 0; i < raw.size(); ++i) {
        raw[i] = static_cast<char>(raw[i] ^ mask[i % mask.size()]);
    }
    return QString::fromLatin1(raw.toBase64());
}

QString deobfuscateSecret(const QString &encoded) {
    if (encoded.isEmpty()) return QString();
    QByteArray raw = QByteArray::fromBase64(encoded.toLatin1());
    const QByteArray mask = QByteArrayLiteral("EasyDeskLocalKeyV1!");
    for (int i = 0; i < raw.size(); ++i) {
        raw[i] = static_cast<char>(raw[i] ^ mask[i % mask.size()]);
    }
    return QString::fromUtf8(raw);
}

int pickDesktopAppIndex(const QVector<NvApp> &apps) {
    if (apps.isEmpty()) return -1;
    for (int i = 0; i < apps.size(); ++i) {
        const QString lower = apps.at(i).name.trimmed().toLower();
        if (lower == QLatin1String("virtual display") || lower == QLatin1String("desktop")) {
            return i;
        }
    }
    for (int i = 0; i < apps.size(); ++i) {
        const QString lower = apps.at(i).name.trimmed().toLower();
        if (lower.contains(QLatin1String("desktop")) || apps.at(i).name.contains(QStringLiteral("桌面"))) {
            return i;
        }
    }
    return 0;
}

QString primaryAddressOfComputer(NvComputer *pc) {
    if (!pc) return QString();
    QReadLocker lock(&pc->lock);
    if (!pc->activeAddress.address().isEmpty()) return pc->activeAddress.address();
    if (!pc->manualAddress.address().isEmpty()) return pc->manualAddress.address();
    if (!pc->localAddress.address().isEmpty()) return pc->localAddress.address();
    if (!pc->remoteAddress.address().isEmpty()) return pc->remoteAddress.address();
    const QVector<NvAddress> addrs = pc->uniqueAddresses();
    for (const NvAddress &a : addrs) {
        if (!a.address().isEmpty()) return a.address();
    }
    return QString();
}

} // namespace

EasyDeskController::EasyDeskController(QObject *parent)
    : QObject(parent),
      m_etManager(this),
      m_deviceModel(this),
      m_autoPairManager(this),
      m_hostConfigManager(this) {
    m_machineName = QHostInfo::localHostName();
    if (m_machineName.isEmpty()) {
        m_machineName = QStringLiteral("EasyDesk-PC");
    }

    connect(&m_etManager, &EasyTierManager::stateChanged,
            this, &EasyDeskController::handleEasyTierStateChanged);
    connect(&m_etManager, &EasyTierManager::localVirtualIpChanged,
            this, [this](const QString &) {
        updateStatusText();
        emit stateChanged();
    });
    connect(&m_etManager, &EasyTierManager::externalDetectedChanged,
            this, [this](bool) {
        updateStatusText();
        emit stateChanged();
    });
    connect(&m_etManager, &EasyTierManager::peersUpdated,
            this, &EasyDeskController::handleEasyTierPeersUpdated);
    connect(&m_etManager, &EasyTierManager::errorOccurred,
            this, [this](const QString &msg) { setError(msg); });

    connect(&m_autoPairManager, &AutoPairManager::pinSubmitted,
            this, &EasyDeskController::handleAutoPinSubmitted);

    m_pendingTimer.setSingleShot(true);
    m_pendingTimer.setInterval(12000);
    connect(&m_pendingTimer, &QTimer::timeout, this, &EasyDeskController::handlePendingTimeout);

    loadSavedSettings();
}

EasyDeskController::~EasyDeskController() {
    m_etManager.stop();
    if (m_pendingSession) {
        delete m_pendingSession;
        m_pendingSession = nullptr;
    }
}

void EasyDeskController::attachComputerManager(ComputerManager *cm) {
    if (!cm || m_computerManager == cm) {
        return;
    }
    m_computerManager = cm;

    connect(m_computerManager, &ComputerManager::computerStateChanged,
            this, &EasyDeskController::handleComputerStateChanged);
    connect(m_computerManager, &ComputerManager::pairingCompleted,
            this, &EasyDeskController::handlePairingCompleted);

    // Restore derived credentials if saved (useful for auto-PIN in both modes)
    if (!m_username.isEmpty() && !m_savedPassword.isEmpty()) {
        m_activePassword = m_savedPassword;
        m_creds = AuthDerivation::derive(m_username, m_savedPassword);
        if (m_creds.valid) {
            m_autoPairManager.setApiCredentials(m_creds.hostApiUser, m_creds.hostApiPass);
            m_hostConfigManager.setApiCredentials(m_creds.hostApiUser, m_creds.hostApiPass);
        }
    }

    QTimer::singleShot(250, this, [this]() {
        applyCurrentMode();
    });
}

void EasyDeskController::loadSavedSettings() {
    QSettings s;
    s.beginGroup(QLatin1String(kSettingsGroup));
    const QString mode = s.value(QStringLiteral("networkMode"), QStringLiteral("easytier")).toString();
    m_networkMode = (mode == QLatin1String("lan")) ? QStringLiteral("lan") : QStringLiteral("easytier");
    m_externalRpcPort = s.value(QStringLiteral("externalRpcPort"), EasyTierManager::kDefaultExternalRpcPort).toInt();
    if (m_externalRpcPort <= 0 || m_externalRpcPort > 65535) {
        m_externalRpcPort = EasyTierManager::kDefaultExternalRpcPort;
    }

    m_vpsUrl = s.value(QStringLiteral("vpsUrl")).toString();
    m_username = s.value(QStringLiteral("username")).toString();
    m_rememberPassword = s.value(QStringLiteral("rememberPassword"), true).toBool();
    m_latencyFirst = s.value(QStringLiteral("latencyFirst"), true).toBool();
    const QString savedHost = s.value(QStringLiteral("machineName")).toString().trimmed();
    if (!savedHost.isEmpty()) {
        m_machineName = savedHost;
    }
    if (m_rememberPassword) {
        m_savedPassword = deobfuscateSecret(s.value(QStringLiteral("passwordEnc")).toString());
    }
    s.endGroup();

    updateStatusText();
    emit modeChanged();
    emit accountChanged();
}

void EasyDeskController::saveSettings() {
    QSettings s;
    s.beginGroup(QLatin1String(kSettingsGroup));
    s.setValue(QStringLiteral("networkMode"), m_networkMode);
    s.setValue(QStringLiteral("externalRpcPort"), m_externalRpcPort);
    s.setValue(QStringLiteral("vpsUrl"), m_vpsUrl);
    s.setValue(QStringLiteral("username"), m_username);
    s.setValue(QStringLiteral("machineName"), m_machineName);
    s.setValue(QStringLiteral("rememberPassword"), m_rememberPassword);
    s.setValue(QStringLiteral("latencyFirst"), m_latencyFirst);
    if (m_rememberPassword && !m_activePassword.isEmpty()) {
        s.setValue(QStringLiteral("passwordEnc"), obfuscateSecret(m_activePassword));
    } else if (!m_rememberPassword) {
        s.remove(QStringLiteral("passwordEnc"));
    }
    s.endGroup();
}

void EasyDeskController::loadDeviceHistory() {
    const QString key = isLanMode()
                            ? QStringLiteral("history_lan_reuse")
                            : (m_creds.valid ? (QStringLiteral("history_") + m_creds.networkName) : QString());
    if (key.isEmpty()) return;

    QSettings s;
    s.beginGroup(QLatin1String(kSettingsGroup));
    const QByteArray raw = s.value(key).toByteArray();
    s.endGroup();
    if (!raw.isEmpty()) {
        const QJsonDocument doc = QJsonDocument::fromJson(raw);
        if (doc.isArray()) {
            m_deviceModel.loadHistory(doc.array());
        }
    }
}

void EasyDeskController::saveDeviceHistory() {
    const QString key = isLanMode()
                            ? QStringLiteral("history_lan_reuse")
                            : (m_creds.valid ? (QStringLiteral("history_") + m_creds.networkName) : QString());
    if (key.isEmpty()) return;

    QSettings s;
    s.beginGroup(QLatin1String(kSettingsGroup));
    s.setValue(key, QJsonDocument(m_deviceModel.exportHistory()).toJson(QJsonDocument::Compact));
    s.endGroup();
}

void EasyDeskController::setNetworkMode(const QString &mode) {
    const QString normalized = (mode.trimmed().toLower() == QLatin1String("lan"))
                                   ? QStringLiteral("lan")
                                   : QStringLiteral("easytier");
    if (m_networkMode == normalized) {
        return;
    }

    m_networkMode = normalized;
    saveSettings();
    emit modeChanged();
    applyCurrentMode();
}

void EasyDeskController::setExternalRpcPort(int port) {
    if (port <= 0 || port > 65535) {
        setError(QStringLiteral("外部 EasyTier RPC 端口无效（需为 1–65535）"));
        return;
    }
    m_externalRpcPort = port;
    saveSettings();
    emit modeChanged();
    if (isLanMode()) {
        m_etManager.startExternalProbe(m_externalRpcPort);
    }
}

void EasyDeskController::applyCurrentMode() {
    clearError();
    clearPendingConnect();
    setActivity(QString());
    m_addedHostIps.clear();
    m_deviceModel.clearAll();

    if (isLanMode()) {
        // LAN / Reuse-Existing-EasyTier mode:
        // Never start our own easytier-core; silently probe existing EasyTier RPC + show Moonlight LAN hosts.
        m_loggedIn = false;
        m_etManager.startExternalProbe(m_externalRpcPort);
        loadDeviceHistory();
        syncFromComputerManager();
        if (m_creds.valid) {
            m_hostConfigManager.fetchConfig();
        }
        updateStatusText();
        emit stateChanged();
        return;
    }

    // Managed EasyTier mode
    m_etManager.stop();
    if (m_rememberPassword && !m_vpsUrl.isEmpty() && !m_username.isEmpty() && !m_savedPassword.isEmpty()) {
        login(m_vpsUrl, m_username, m_savedPassword, m_machineName, m_rememberPassword, m_latencyFirst);
    } else {
        m_loggedIn = false;
        updateStatusText();
        emit stateChanged();
    }
}

void EasyDeskController::updateStatusText() {
    if (isLanMode()) {
        if (m_etManager.externalEasyTierDetected()) {
            const QString ip = m_etManager.localVirtualIp();
            m_statusText = ip.isEmpty()
                               ? QStringLiteral("复用本机 EasyTier（端口 %1）").arg(m_externalRpcPort)
                               : QStringLiteral("复用本机 EasyTier · %1").arg(ip);
        } else {
            m_statusText = QStringLiteral("内网直连模式（mDNS + 手动 IP）");
        }
        return;
    }

    switch (m_etManager.state()) {
    case EasyTierManager::Disconnected:
        m_statusText = m_loggedIn ? QStringLiteral("组网已断开") : QStringLiteral("未登录");
        break;
    case EasyTierManager::Connecting:
        m_statusText = QStringLiteral("正在连接 VPS 节点...");
        break;
    case EasyTierManager::Connected:
        m_statusText = m_etManager.attachedToSystemService()
                           ? QStringLiteral("已通过独立服务接入 P2P 虚拟网")
                           : QStringLiteral("已接入独立 P2P 虚拟网");
        break;
    case EasyTierManager::Error:
        m_statusText = QStringLiteral("组网异常");
        break;
    }
}

void EasyDeskController::addManualHost(const QString &address) {
    clearError();
    const QString clean = address.trimmed();
    if (clean.isEmpty()) return;
    if (!m_computerManager) {
        setError(QStringLiteral("Moonlight 主机管理器尚未初始化"));
        return;
    }
    m_addedHostIps.insert(clean);
    m_computerManager->addNewHostManually(clean);
    setActivity(QStringLiteral("正在探测主机 %1 ...").arg(clean));
    QTimer::singleShot(2500, this, [this]() {
        if (m_pendingConnectIp.isEmpty()) {
            setActivity(QString());
        }
        syncFromComputerManager();
    });
}

void EasyDeskController::setError(const QString &msg) {
    if (m_errorMessage != msg) {
        m_errorMessage = msg;
        emit errorChanged();
    }
}

void EasyDeskController::setActivity(const QString &msg) {
    if (m_activityMessage != msg) {
        m_activityMessage = msg;
        emit activityChanged();
    }
}

void EasyDeskController::clearError() {
    setError(QString());
}

void EasyDeskController::login(const QString &vpsUrl,
                               const QString &username,
                               const QString &password,
                               const QString &machineName,
                               bool rememberPassword,
                               bool latencyFirst) {
    clearError();
    clearPendingConnect();

    const QString normVps = AuthDerivation::normalizeVpsUrl(vpsUrl);
    const DerivedCredentials derived = AuthDerivation::derive(username, password);
    if (!derived.valid) {
        setError(QStringLiteral("请输入有效的用户名和密码"));
        return;
    }
    if (!isLanMode() && normVps.isEmpty()) {
        setError(QStringLiteral("EasyTier 组网模式需要填写 VPS 服务器地址"));
        return;
    }

    if (!normVps.isEmpty()) {
        m_vpsUrl = normVps;
    }
    m_username = username.trimmed();
    m_activePassword = password;
    m_savedPassword = rememberPassword ? password : QString();
    m_machineName = machineName.trimmed().isEmpty() ? QHostInfo::localHostName() : machineName.trimmed();
    m_rememberPassword = rememberPassword;
    m_latencyFirst = latencyFirst;
    m_creds = derived;

    saveSettings();

    m_autoPairManager.setApiCredentials(m_creds.hostApiUser, m_creds.hostApiPass);
    m_hostConfigManager.setApiCredentials(m_creds.hostApiUser, m_creds.hostApiPass);

    if (isLanMode()) {
        // In LAN / Reuse mode, credentials only enable silent auto-PIN & local host config API
        m_loggedIn = false;
        emit accountChanged();
        emit stateChanged();
        m_hostConfigManager.fetchConfig();
        return;
    }

    m_loggedIn = true;
    m_addedHostIps.clear();
    m_deviceModel.clearAll();
    loadDeviceHistory();
    syncFromComputerManager();

    updateStatusText();
    emit accountChanged();
    emit stateChanged();

    m_etManager.start(m_vpsUrl, m_creds.networkName, m_creds.networkSecret, m_machineName, m_managedRpcPort, m_latencyFirst);
    m_hostConfigManager.fetchConfig();
}

void EasyDeskController::logout() {
    clearPendingConnect();
    clearError();
    setActivity(QString());

    if (!isLanMode()) {
        m_etManager.stop();
        m_deviceModel.clearAll();
    }
    m_loggedIn = false;
    m_activePassword.clear();
    m_savedPassword.clear();
    m_creds = DerivedCredentials{};
    m_addedHostIps.clear();

    QSettings s;
    s.beginGroup(QLatin1String(kSettingsGroup));
    s.remove(QStringLiteral("passwordEnc"));
    s.endGroup();

    updateStatusText();
    emit accountChanged();
    emit stateChanged();
}

void EasyDeskController::refreshDevices() {
    if (isLanMode() || m_loggedIn) {
        m_etManager.pollPeersNow();
    }
    syncFromComputerManager();
}

void EasyDeskController::handleEasyTierStateChanged(EasyTierManager::ConnectionState state) {
    if (state == EasyTierManager::Connected) {
        clearError();
    }
    updateStatusText();
    emit stateChanged();
}

void EasyDeskController::handleEasyTierPeersUpdated(const QList<EasyTierDevice> &peers) {
    m_deviceModel.updateOnlinePeers(peers);
    if (!peers.isEmpty()) {
        saveDeviceHistory();
    }

    if (m_computerManager) {
        for (const EasyTierDevice &dev : peers) {
            if (!dev.online || dev.ipv4.isEmpty()) continue;
            if (!findComputerByIp(dev.ipv4) && !m_addedHostIps.contains(dev.ipv4)) {
                m_addedHostIps.insert(dev.ipv4);
                m_computerManager->addNewHostManually(dev.ipv4);
            }
        }
        syncFromComputerManager();
    }
}

bool EasyDeskController::computerMatchesIp(NvComputer *pc, const QString &ipv4) const {
    if (!pc || ipv4.isEmpty()) return false;
    QReadLocker lock(&pc->lock);
    const QVector<NvAddress> addrs = pc->uniqueAddresses();
    for (const NvAddress &addr : addrs) {
        if (addr.address() == ipv4) {
            return true;
        }
    }
    return pc->activeAddress.address() == ipv4 ||
           pc->manualAddress.address() == ipv4 ||
           pc->localAddress.address() == ipv4;
}

NvComputer* EasyDeskController::findComputerByIp(const QString &ipv4, int *outIndex) const {
    if (!m_computerManager || ipv4.isEmpty()) return nullptr;
    const QVector<NvComputer*> list = m_computerManager->getComputers();
    for (int i = 0; i < list.size(); ++i) {
        if (computerMatchesIp(list.at(i), ipv4)) {
            if (outIndex) *outIndex = i;
            return list.at(i);
        }
    }
    return nullptr;
}

void EasyDeskController::syncFromComputerManager() {
    if (!m_computerManager) return;

    QSet<QString> pairedIps;
    QList<EasyTierDevice> lanDevices;
    const qint64 nowEpoch = QDateTime::currentSecsSinceEpoch();
    const QVector<NvComputer*> list = m_computerManager->getComputers();

    for (NvComputer *pc : list) {
        QString addr = primaryAddressOfComputer(pc);
        QReadLocker lock(&pc->lock);
        if (pc->pairState == NvComputer::PS_PAIRED) {
            for (const NvAddress &a : pc->uniqueAddresses()) {
                if (!a.address().isEmpty()) {
                    pairedIps.insert(a.address());
                }
            }
            if (!pc->activeAddress.address().isEmpty()) {
                pairedIps.insert(pc->activeAddress.address());
            }
        }

        if (isLanMode() && !addr.isEmpty()) {
            EasyTierDevice d;
            d.hostname = pc->name.isEmpty() ? addr : pc->name;
            d.ipv4 = addr;
            d.online = (pc->state == NvComputer::CS_ONLINE);
            d.isP2p = d.online;
            d.routeType = d.online ? QStringLiteral("LAN") : QStringLiteral("Offline");
            d.latencyMs = -1.0;
            d.tunnelProto = QStringLiteral("LAN");
            d.lastSeenEpoch = d.online ? nowEpoch : 0;
            lanDevices.append(d);
        }
    }

    if (isLanMode()) {
        m_deviceModel.updateLanDevices(lanDevices);
    } else {
        m_deviceModel.updateLanDevices({});
    }
    m_deviceModel.setPairedIps(pairedIps);
}

void EasyDeskController::connectToDevice(const QString &ipv4, bool openAppListOnly) {
    clearError();
    if (!m_computerManager) {
        setError(QStringLiteral("Moonlight 主机管理器尚未初始化"));
        return;
    }

    const QString targetIp = ipv4.trimmed();
    if (targetIp.isEmpty()) return;

    clearPendingConnect();
    m_pendingConnectIp = targetIp;
    m_pendingOpenAppListOnly = openAppListOnly;
    m_pendingPairingTriggered = false;
    m_pendingActivePin.clear();
    m_deviceModel.setPairingBusy(targetIp, true);
    m_pendingTimer.start();

    NvComputer *pc = findComputerByIp(targetIp);
    if (!pc) {
        setActivity(QStringLiteral("正在探测主机 %1 的 Apollo / Sunshine 服务...").arg(targetIp));
        m_addedHostIps.insert(targetIp);
        m_computerManager->addNewHostManually(targetIp);
        return;
    }

    advancePendingConnect(pc);
}

void EasyDeskController::advancePendingConnect(NvComputer *pc) {
    if (!pc || m_pendingConnectIp.isEmpty()) return;

    NvComputer::ComputerState st;
    NvComputer::PairState ps;
    int appCount = 0;
    {
        QReadLocker lock(&pc->lock);
        st = pc->state;
        ps = pc->pairState;
        appCount = pc->appList.size();
    }

    if (st != NvComputer::CS_ONLINE) {
        setActivity(QStringLiteral("正在等待主机 %1 的串流服务响应（47989 端口）...").arg(m_pendingConnectIp));
        return;
    }

    if (ps != NvComputer::PS_PAIRED) {
        if (!m_pendingPairingTriggered) {
            m_pendingPairingTriggered = true;
            m_pendingActivePin = m_computerManager->generatePinString();
            m_computerManager->pairHost(pc, m_pendingActivePin);

            if (m_creds.valid) {
                setActivity(QStringLiteral("首次连接 %1：正在自动静默配对（免输 PIN）...").arg(m_pendingConnectIp));
                m_autoPairManager.submitPin(m_pendingConnectIp, m_pendingActivePin, m_machineName);
            } else {
                // Pure LAN mode without EasyDesk password: show PIN immediately
                setActivity(QString());
                emit manualPinFallbackRequired(
                    m_pendingConnectIp,
                    m_pendingActivePin,
                    QStringLiteral("当前为内网免登录模式（可在「账号登录」填写统一密码以开启自动免 PIN 配对）")
                );
            }
        }
        return;
    }

    if (!m_pendingOpenAppListOnly && appCount == 0) {
        setActivity(QStringLiteral("配对成功，正在获取 %1 的桌面应用列表...").arg(m_pendingConnectIp));
        return;
    }

    int pcIndex = -1;
    NvComputer *resolved = findComputerByIp(m_pendingConnectIp, &pcIndex);
    if (!resolved || pcIndex < 0) return;

    launchDesktopOrApps(resolved, pcIndex);
}

void EasyDeskController::launchDesktopOrApps(NvComputer *pc, int pcIndex) {
    const bool openAppsOnly = m_pendingOpenAppListOnly;
    clearPendingConnect();
    setActivity(QString());

    QString pcName;
    QVector<NvApp> apps;
    int currentGameId = 0;
    {
        QReadLocker lock(&pc->lock);
        pcName = pc->name;
        apps = pc->appList;
        currentGameId = pc->currentGameId;
    }

    if (openAppsOnly || apps.isEmpty()) {
        emit openAppViewRequested(pcIndex, pcName);
        return;
    }

    int appIdx = pickDesktopAppIndex(apps);
    if (appIdx < 0) {
        emit openAppViewRequested(pcIndex, pcName);
        return;
    }

    NvApp targetApp = apps[appIdx];
    const bool isResume = (currentGameId != 0 && currentGameId == targetApp.id);

    if (m_pendingSession) {
        delete m_pendingSession;
        m_pendingSession = nullptr;
    }
    m_pendingSession = new Session(pc, targetApp, StreamingPreferences::get());
    QQmlEngine::setObjectOwnership(m_pendingSession, QQmlEngine::JavaScriptOwnership);

    emit launchPendingStream(targetApp.name, isResume);
}

Session* EasyDeskController::takePendingSession() {
    Session *s = m_pendingSession;
    m_pendingSession = nullptr;
    return s;
}

void EasyDeskController::handleComputerStateChanged(NvComputer *computer) {
    syncFromComputerManager();
    if (!m_pendingConnectIp.isEmpty() && computerMatchesIp(computer, m_pendingConnectIp)) {
        advancePendingConnect(computer);
    }
}

void EasyDeskController::handlePairingCompleted(NvComputer *computer, QString error) {
    syncFromComputerManager();
    if (m_pendingConnectIp.isEmpty() || !computerMatchesIp(computer, m_pendingConnectIp)) {
        return;
    }

    if (!error.isEmpty()) {
        const QString ip = m_pendingConnectIp;
        clearPendingConnect();
        setActivity(QString());
        setError(QStringLiteral("主机 %1 配对失败：%2").arg(ip, error));
        return;
    }

    advancePendingConnect(computer);
}

void EasyDeskController::handleAutoPinSubmitted(const QString &hostIp, bool success, const QString &message) {
    if (m_mobileApprovalIps.remove(hostIp)) {
        emit mobilePinResult(hostIp, success, message);
        return;
    }

    if (hostIp == m_pendingConnectIp) {
        if (success) {
            setActivity(QStringLiteral("自动 PIN 授权成功，正在建立加密串流连接..."));
        } else {
            const QString pin = m_pendingActivePin;
            setActivity(QString());
            emit manualPinFallbackRequired(hostIp, pin, message);
        }
    }
}

void EasyDeskController::handlePendingTimeout() {
    if (m_pendingConnectIp.isEmpty()) return;
    const QString ip = m_pendingConnectIp;

    int pcIndex = -1;
    NvComputer *pc = findComputerByIp(ip, &pcIndex);
    if (pc && pcIndex >= 0) {
        QReadLocker lock(&pc->lock);
        if (pc->state == NvComputer::CS_ONLINE && pc->pairState == NvComputer::PS_PAIRED) {
            const QString pcName = pc->name;
            lock.unlock();
            clearPendingConnect();
            setActivity(QString());
            emit openAppViewRequested(pcIndex, pcName);
            return;
        }
    }

    clearPendingConnect();
    setActivity(QString());
    setError(QStringLiteral("连接主机 %1 超时：请确认目标电脑已运行 Apollo / Sunshine 并放行 47984–48010 端口").arg(ip));
}

void EasyDeskController::clearPendingConnect() {
    m_pendingTimer.stop();
    if (!m_pendingConnectIp.isEmpty()) {
        m_deviceModel.setPairingBusy(m_pendingConnectIp, false);
        m_pendingConnectIp.clear();
    }
    m_pendingPairingTriggered = false;
    m_pendingActivePin.clear();
}

void EasyDeskController::approveMobilePin(const QString &hostIp, const QString &pin, const QString &deviceName) {
    const QString ip = hostIp.trimmed();
    m_mobileApprovalIps.insert(ip);
    m_autoPairManager.submitPin(ip, pin, deviceName, 2, 0);
}

void EasyDeskController::installOrSyncHostService() {
    if (!m_creds.valid) {
        setError(QStringLiteral("请先设置账号密码，再同步本机被控服务"));
        return;
    }
    const bool installEt = !isLanMode();
    m_hostConfigManager.runHostInstallHelper(
        m_vpsUrl,
        m_username,
        m_activePassword,
        m_creds.networkName,
        m_creds.networkSecret,
        m_machineName,
        installEt,
        m_managedRpcPort
    );
}

void EasyDeskController::removeOfflineDevice(const QString &ipv4) {
    if (m_computerManager && isLanMode()) {
        if (NvComputer *pc = findComputerByIp(ipv4)) {
            m_computerManager->deleteHost(pc);
        }
    }
    m_deviceModel.removeDevice(ipv4);
    saveDeviceHistory();
}

void EasyDeskController::copyToClipboard(const QString &text) {
    if (QClipboard *cb = QGuiApplication::clipboard()) {
        cb->setText(text);
    }
}

} // namespace EasyDesk
