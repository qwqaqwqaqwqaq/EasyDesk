#include "easydeskcontroller.h"

#include "settings/streamingpreferences.h"

#include <QClipboard>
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
    // Priority 1: Apollo Virtual Display / Desktop exact match
    for (int i = 0; i < apps.size(); ++i) {
        const QString lower = apps.at(i).name.trimmed().toLower();
        if (lower == QLatin1String("virtual display") || lower == QLatin1String("desktop")) {
            return i;
        }
    }
    // Priority 2: Contains desktop / 桌面
    for (int i = 0; i < apps.size(); ++i) {
        const QString lower = apps.at(i).name.trimmed().toLower();
        if (lower.contains(QLatin1String("desktop")) || apps.at(i).name.contains(QStringLiteral("桌面"))) {
            return i;
        }
    }
    // Priority 3: First available app
    return 0;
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
            this, [this](const QString &) { emit stateChanged(); });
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

    syncPairedStateFromComputerManager();

    // Auto-login if credentials were saved
    if (!m_loggedIn && m_rememberPassword && !m_vpsUrl.isEmpty() &&
        !m_username.isEmpty() && !m_savedPassword.isEmpty()) {
        QTimer::singleShot(350, this, [this]() {
            if (!m_loggedIn) {
                login(m_vpsUrl, m_username, m_savedPassword, m_machineName, m_rememberPassword, m_latencyFirst);
            }
        });
    }
}

void EasyDeskController::loadSavedSettings() {
    QSettings s;
    s.beginGroup(QLatin1String(kSettingsGroup));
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
    emit accountChanged();
}

void EasyDeskController::saveSettings() {
    QSettings s;
    s.beginGroup(QLatin1String(kSettingsGroup));
    s.setValue(QStringLiteral("vpsUrl"), m_vpsUrl);
    s.setValue(QStringLiteral("username"), m_username);
    s.setValue(QStringLiteral("machineName"), m_machineName);
    s.setValue(QStringLiteral("rememberPassword"), m_rememberPassword);
    s.setValue(QStringLiteral("latencyFirst"), m_latencyFirst);
    if (m_rememberPassword && !m_activePassword.isEmpty()) {
        s.setValue(QStringLiteral("passwordEnc"), obfuscateSecret(m_activePassword));
    } else {
        s.remove(QStringLiteral("passwordEnc"));
    }
    s.endGroup();
}

void EasyDeskController::loadDeviceHistory() {
    if (!m_creds.valid) return;
    QSettings s;
    s.beginGroup(QLatin1String(kSettingsGroup));
    const QByteArray raw = s.value(QStringLiteral("history_") + m_creds.networkName).toByteArray();
    s.endGroup();
    if (!raw.isEmpty()) {
        const QJsonDocument doc = QJsonDocument::fromJson(raw);
        if (doc.isArray()) {
            m_deviceModel.loadHistory(doc.array());
        }
    }
}

void EasyDeskController::saveDeviceHistory() {
    if (!m_creds.valid) return;
    QSettings s;
    s.beginGroup(QLatin1String(kSettingsGroup));
    s.setValue(QStringLiteral("history_") + m_creds.networkName,
               QJsonDocument(m_deviceModel.exportHistory()).toJson(QJsonDocument::Compact));
    s.endGroup();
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
    if (normVps.isEmpty() || !derived.valid) {
        setError(QStringLiteral("请填写有效的 VPS 地址、用户名和密码"));
        return;
    }

    m_vpsUrl = normVps;
    m_username = username.trimmed();
    m_activePassword = password;
    m_savedPassword = rememberPassword ? password : QString();
    m_machineName = machineName.trimmed().isEmpty() ? QHostInfo::localHostName() : machineName.trimmed();
    m_rememberPassword = rememberPassword;
    m_latencyFirst = latencyFirst;
    m_creds = derived;
    m_loggedIn = true;
    m_addedHostIps.clear();

    saveSettings();

    m_autoPairManager.setApiCredentials(m_creds.hostApiUser, m_creds.hostApiPass);
    m_hostConfigManager.setApiCredentials(m_creds.hostApiUser, m_creds.hostApiPass);

    m_deviceModel.clearAll();
    loadDeviceHistory();
    syncPairedStateFromComputerManager();

    m_statusText = QStringLiteral("正在连接 VPS 并接入 P2P 虚拟网...");
    emit accountChanged();
    emit stateChanged();

    m_etManager.start(m_vpsUrl, m_creds.networkName, m_creds.networkSecret, m_machineName, 15888, m_latencyFirst);
    m_hostConfigManager.fetchConfig();
}

void EasyDeskController::logout() {
    clearPendingConnect();
    clearError();
    setActivity(QString());

    m_etManager.stop();
    m_loggedIn = false;
    m_activePassword.clear();
    m_savedPassword.clear();
    m_creds = DerivedCredentials{};
    m_addedHostIps.clear();
    m_deviceModel.clearAll();
    m_statusText = QStringLiteral("未登录");

    QSettings s;
    s.beginGroup(QLatin1String(kSettingsGroup));
    s.remove(QStringLiteral("passwordEnc"));
    s.endGroup();

    emit accountChanged();
    emit stateChanged();
}

void EasyDeskController::refreshDevices() {
    if (!m_loggedIn) return;
    m_etManager.pollPeersNow();
    syncPairedStateFromComputerManager();
}

void EasyDeskController::handleEasyTierStateChanged(EasyTierManager::ConnectionState state) {
    switch (state) {
    case EasyTierManager::Disconnected:
        m_statusText = m_loggedIn ? QStringLiteral("组网已断开") : QStringLiteral("未登录");
        break;
    case EasyTierManager::Connecting:
        m_statusText = QStringLiteral("正在连接 VPS 节点...");
        break;
    case EasyTierManager::Connected:
        m_statusText = m_etManager.attachedToSystemService()
                           ? QStringLiteral("已通过系统服务接入 P2P 虚拟网")
                           : QStringLiteral("已接入 P2P 虚拟网");
        clearError();
        break;
    case EasyTierManager::Error:
        m_statusText = QStringLiteral("组网异常");
        break;
    }
    emit stateChanged();
}

void EasyDeskController::handleEasyTierPeersUpdated(const QList<EasyTierDevice> &peers) {
    m_deviceModel.updateOnlinePeers(peers);
    saveDeviceHistory();

    if (m_computerManager) {
        for (const EasyTierDevice &dev : peers) {
            if (!dev.online || dev.ipv4.isEmpty()) continue;
            if (!findComputerByIp(dev.ipv4) && !m_addedHostIps.contains(dev.ipv4)) {
                m_addedHostIps.insert(dev.ipv4);
                m_computerManager->addNewHostManually(dev.ipv4);
            }
        }
        syncPairedStateFromComputerManager();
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

void EasyDeskController::syncPairedStateFromComputerManager() {
    if (!m_computerManager) return;
    QSet<QString> pairedIps;
    const QVector<NvComputer*> list = m_computerManager->getComputers();
    for (NvComputer *pc : list) {
        QReadLocker lock(&pc->lock);
        if (pc->pairState == NvComputer::PS_PAIRED) {
            for (const NvAddress &addr : pc->uniqueAddresses()) {
                if (!addr.address().isEmpty()) {
                    pairedIps.insert(addr.address());
                }
            }
            if (!pc->activeAddress.address().isEmpty()) {
                pairedIps.insert(pc->activeAddress.address());
            }
        }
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
            setActivity(QStringLiteral("首次连接 %1：正在自动静默配对（免输 PIN）...").arg(m_pendingConnectIp));
            m_computerManager->pairHost(pc, m_pendingActivePin);
            m_autoPairManager.submitPin(m_pendingConnectIp, m_pendingActivePin, m_machineName);
        }
        return;
    }

    // Host is ONLINE and PAIRED!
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
    syncPairedStateFromComputerManager();
    if (!m_pendingConnectIp.isEmpty() && computerMatchesIp(computer, m_pendingConnectIp)) {
        advancePendingConnect(computer);
    }
}

void EasyDeskController::handlePairingCompleted(NvComputer *computer, QString error) {
    syncPairedStateFromComputerManager();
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

    // Pairing succeeded — wait briefly for appList or launch immediately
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
            // Gracefully fall back to manual PIN dialog if remote host uses custom Sunshine credentials
            const QString pin = m_pendingActivePin;
            setActivity(QString());
            emit manualPinFallbackRequired(hostIp, pin, message);
        }
    }
}

void EasyDeskController::handlePendingTimeout() {
    if (m_pendingConnectIp.isEmpty()) return;
    const QString ip = m_pendingConnectIp;

    // If host is already paired but appList still empty, open AppView as fallback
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
    if (!m_loggedIn || !m_creds.valid) {
        setError(QStringLiteral("请先登录账号，再同步本机被控服务"));
        return;
    }
    m_hostConfigManager.runHostInstallHelper(
        m_vpsUrl,
        m_username,
        m_activePassword,
        m_creds.networkName,
        m_creds.networkSecret,
        m_machineName
    );
}

void EasyDeskController::removeOfflineDevice(const QString &ipv4) {
    m_deviceModel.removeDevice(ipv4);
    saveDeviceHistory();
}

void EasyDeskController::copyToClipboard(const QString &text) {
    if (QClipboard *cb = QGuiApplication::clipboard()) {
        cb->setText(text);
    }
}

} // namespace EasyDesk
