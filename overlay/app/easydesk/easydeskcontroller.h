#pragma once

#include "authderivation.h"
#include "autopairmanager.h"
#include "easytierdevicemodel.h"
#include "easytiermanager.h"
#include "hostconfigmanager.h"

#include "backend/computermanager.h"
#include "streaming/session.h"

#include <QObject>
#include <QSet>
#include <QString>
#include <QTimer>

namespace EasyDesk {

class EasyDeskController : public QObject {
    Q_OBJECT

    Q_PROPERTY(QString networkMode READ networkMode NOTIFY modeChanged)
    Q_PROPERTY(bool isLanMode READ isLanMode NOTIFY modeChanged)
    Q_PROPERTY(int managedRpcPort READ managedRpcPort NOTIFY modeChanged)
    Q_PROPERTY(int externalRpcPort READ externalRpcPort NOTIFY modeChanged)
    Q_PROPERTY(bool externalEasyTierDetected READ externalEasyTierDetected NOTIFY stateChanged)

    Q_PROPERTY(QString vpsUrl READ vpsUrl NOTIFY accountChanged)
    Q_PROPERTY(QString username READ username NOTIFY accountChanged)
    Q_PROPERTY(QString savedPassword READ savedPassword NOTIFY accountChanged)
    Q_PROPERTY(QString machineName READ machineName NOTIFY accountChanged)
    Q_PROPERTY(bool rememberPassword READ rememberPassword NOTIFY accountChanged)
    Q_PROPERTY(bool latencyFirst READ latencyFirst NOTIFY accountChanged)

    Q_PROPERTY(bool loggedIn READ loggedIn NOTIFY stateChanged)
    Q_PROPERTY(bool hasAccountCredentials READ hasAccountCredentials NOTIFY accountChanged)
    Q_PROPERTY(bool connecting READ connecting NOTIFY stateChanged)
    Q_PROPERTY(bool connected READ connected NOTIFY stateChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY stateChanged)
    Q_PROPERTY(QString localVirtualIp READ localVirtualIp NOTIFY stateChanged)
    Q_PROPERTY(QString errorMessage READ errorMessage NOTIFY errorChanged)
    Q_PROPERTY(QString activityMessage READ activityMessage NOTIFY activityChanged)

    Q_PROPERTY(QString derivedNetworkName READ derivedNetworkName NOTIFY accountChanged)
    Q_PROPERTY(QString derivedNetworkSecret READ derivedNetworkSecret NOTIFY accountChanged)
    Q_PROPERTY(QString derivedHostUser READ derivedHostUser NOTIFY accountChanged)
    Q_PROPERTY(QString derivedHostPass READ derivedHostPass NOTIFY accountChanged)

    Q_PROPERTY(EasyTierDeviceModel* deviceModel READ deviceModel CONSTANT)
    Q_PROPERTY(HostConfigManager* hostConfigManager READ hostConfigManager CONSTANT)

public:
    explicit EasyDeskController(QObject *parent = nullptr);
    ~EasyDeskController() override;

    QString networkMode() const { return m_networkMode; }
    bool isLanMode() const { return m_networkMode == QLatin1String("lan"); }
    int managedRpcPort() const { return m_managedRpcPort; }
    int externalRpcPort() const { return m_externalRpcPort; }
    bool externalEasyTierDetected() const { return m_etManager.externalEasyTierDetected(); }

    QString vpsUrl() const { return m_vpsUrl; }
    QString username() const { return m_username; }
    QString savedPassword() const { return m_savedPassword; }
    QString machineName() const { return m_machineName; }
    bool rememberPassword() const { return m_rememberPassword; }
    bool latencyFirst() const { return m_latencyFirst; }

    bool loggedIn() const { return m_loggedIn; }
    bool hasAccountCredentials() const { return m_creds.valid; }
    bool connecting() const { return !isLanMode() && m_etManager.state() == EasyTierManager::Connecting; }
    bool connected() const { return isLanMode() ? m_etManager.externalEasyTierDetected() : (m_etManager.state() == EasyTierManager::Connected); }
    QString statusText() const { return m_statusText; }
    QString localVirtualIp() const { return m_etManager.localVirtualIp(); }
    QString errorMessage() const { return m_errorMessage; }
    QString activityMessage() const { return m_activityMessage; }

    QString derivedNetworkName() const { return m_creds.networkName; }
    QString derivedNetworkSecret() const { return m_creds.networkSecret; }
    QString derivedHostUser() const { return m_creds.hostApiUser; }
    QString derivedHostPass() const { return m_creds.hostApiPass; }

    EasyTierDeviceModel* deviceModel() { return &m_deviceModel; }
    HostConfigManager* hostConfigManager() { return &m_hostConfigManager; }

    Q_INVOKABLE void attachComputerManager(ComputerManager *cm);
    Q_INVOKABLE void setNetworkMode(const QString &mode);
    Q_INVOKABLE void setExternalRpcPort(int port);
    Q_INVOKABLE void addManualHost(const QString &address);

    Q_INVOKABLE void login(const QString &vpsUrl,
                           const QString &username,
                           const QString &password,
                           const QString &machineName,
                           bool rememberPassword,
                           bool latencyFirst = true);
    Q_INVOKABLE void logout();
    Q_INVOKABLE void refreshDevices();
    Q_INVOKABLE void connectToDevice(const QString &ipv4, bool openAppListOnly = false);
    Q_INVOKABLE void approveMobilePin(const QString &hostIp, const QString &pin, const QString &deviceName);
    Q_INVOKABLE void installOrSyncHostService();
    Q_INVOKABLE void removeOfflineDevice(const QString &ipv4);
    Q_INVOKABLE void clearError();
    Q_INVOKABLE void copyToClipboard(const QString &text);
    Q_INVOKABLE Session* takePendingSession();

signals:
    void modeChanged();
    void accountChanged();
    void stateChanged();
    void errorChanged();
    void activityChanged();
    void launchPendingStream(const QString &appName, bool isResume);
    void openAppViewRequested(int computerIndex, const QString &computerName);
    void manualPinFallbackRequired(const QString &hostIp, const QString &pin, const QString &reason);
    void mobilePinResult(const QString &hostIp, bool success, const QString &message);

private slots:
    void handleEasyTierStateChanged(EasyTierManager::ConnectionState state);
    void handleEasyTierPeersUpdated(const QList<EasyTierDevice> &peers);
    void handleComputerStateChanged(NvComputer *computer);
    void handlePairingCompleted(NvComputer *computer, QString error);
    void handleAutoPinSubmitted(const QString &hostIp, bool success, const QString &message);
    void handlePendingTimeout();

private:
    void loadSavedSettings();
    void saveSettings();
    void loadDeviceHistory();
    void saveDeviceHistory();
    void applyCurrentMode();
    void updateStatusText();
    void setError(const QString &msg);
    void setActivity(const QString &msg);
    void syncFromComputerManager();
    NvComputer* findComputerByIp(const QString &ipv4, int *outIndex = nullptr) const;
    bool computerMatchesIp(NvComputer *pc, const QString &ipv4) const;
    void advancePendingConnect(NvComputer *pc);
    void launchDesktopOrApps(NvComputer *pc, int pcIndex);
    void clearPendingConnect();

    ComputerManager *m_computerManager = nullptr;
    EasyTierManager m_etManager;
    EasyTierDeviceModel m_deviceModel;
    AutoPairManager m_autoPairManager;
    HostConfigManager m_hostConfigManager;

    QString m_networkMode = QStringLiteral("easytier"); // "easytier" | "lan"
    int m_managedRpcPort = EasyTierManager::kManagedRpcPort;
    int m_externalRpcPort = EasyTierManager::kDefaultExternalRpcPort;

    QString m_vpsUrl;
    QString m_username;
    QString m_savedPassword;
    QString m_activePassword;
    QString m_machineName;
    bool m_rememberPassword = true;
    bool m_latencyFirst = true;
    bool m_loggedIn = false;

    DerivedCredentials m_creds;
    QString m_statusText = QStringLiteral("未登录");
    QString m_errorMessage;
    QString m_activityMessage;

    QSet<QString> m_addedHostIps;
    QString m_pendingConnectIp;
    bool m_pendingOpenAppListOnly = false;
    bool m_pendingPairingTriggered = false;
    QString m_pendingActivePin;
    QTimer m_pendingTimer;

    QSet<QString> m_mobileApprovalIps;
    Session *m_pendingSession = nullptr;
};

} // namespace EasyDesk
