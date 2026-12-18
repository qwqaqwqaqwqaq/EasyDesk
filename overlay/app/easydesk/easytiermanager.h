#pragma once

#include "easytierdevice.h"

#include <QList>
#include <QObject>
#include <QProcess>
#include <QString>
#include <QTimer>

namespace EasyDesk {

class EasyTierManager : public QObject {
    Q_OBJECT

public:
    enum ConnectionState {
        Disconnected = 0,
        Connecting,
        Connected,
        Error
    };
    Q_ENUM(ConnectionState)

    static constexpr int kManagedRpcPort = 15898;
    static constexpr int kDefaultExternalRpcPort = 15888;

    explicit EasyTierManager(QObject *parent = nullptr);
    ~EasyTierManager() override;

    ConnectionState state() const { return m_state; }
    QString localVirtualIp() const { return m_localVirtualIp; }
    QString lastError() const { return m_lastError; }
    bool attachedToSystemService() const { return m_attachedToService; }
    bool isExternalProbeMode() const { return m_externalProbeOnly; }
    bool externalEasyTierDetected() const { return m_externalDetected; }
    int rpcPort() const { return m_rpcPort; }

    // Managed EasyTier mode: connects to isolated EasyDesk EasyTier service or spawns
    // an isolated child process (RPC port 15898, dynamic listener ports 0) without
    // interfering with any pre-existing EasyTier instance on port 15888/11010.
    void start(const QString &vpsPeerUrl,
               const QString &networkName,
               const QString &networkSecret,
               const QString &hostname,
               int rpcPort = kManagedRpcPort,
               bool latencyFirst = true);

    // Read-only external probe mode (used in LAN / Reuse-Existing-EasyTier mode):
    // never starts or kills easytier-core; silently reads peer list from an existing
    // EasyTier RPC portal (default 127.0.0.1:15888) if one is running.
    void startExternalProbe(int externalRpcPort = kDefaultExternalRpcPort);

    void stop();
    void pollPeersNow();

    static QString findBinary(const QString &baseName);

signals:
    void stateChanged(ConnectionState state);
    void localVirtualIpChanged(const QString &ip);
    void externalDetectedChanged(bool detected);
    void peersUpdated(const QList<EasyTierDevice> &onlinePeers);
    void errorOccurred(const QString &message);

private:
    void setState(ConnectionState st);
    void setExternalDetected(bool detected);
    void probeExistingServiceThenStart();
    void launchChildProcess();
    void handlePeerCliFinished(int exitCode, QProcess::ExitStatus exitStatus, const QByteArray &stdoutData, const QByteArray &stderrData);

    ConnectionState m_state = Disconnected;
    QString m_vpsPeerUrl;
    QString m_networkName;
    QString m_networkSecret;
    QString m_hostname;
    int m_rpcPort = kManagedRpcPort;
    bool m_latencyFirst = true;

    bool m_externalProbeOnly = false;
    bool m_externalDetected = false;
    bool m_attachedToService = false;
    QString m_localVirtualIp;
    QString m_lastError;
    QString m_configFilePath;

    QProcess *m_coreProcess = nullptr;
    bool m_pollInFlight = false;
    int m_consecutivePollFailures = 0;
    QTimer m_pollTimer;
};

} // namespace EasyDesk
