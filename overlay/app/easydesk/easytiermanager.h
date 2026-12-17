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

    explicit EasyTierManager(QObject *parent = nullptr);
    ~EasyTierManager() override;

    ConnectionState state() const { return m_state; }
    QString localVirtualIp() const { return m_localVirtualIp; }
    QString lastError() const { return m_lastError; }
    bool attachedToSystemService() const { return m_attachedToService; }
    int rpcPort() const { return m_rpcPort; }

    void start(const QString &vpsPeerUrl,
               const QString &networkName,
               const QString &networkSecret,
               const QString &hostname,
               int rpcPort = 15888,
               bool latencyFirst = true);
    void stop();
    void pollPeersNow();

    static QString findBinary(const QString &baseName);

signals:
    void stateChanged(ConnectionState state);
    void localVirtualIpChanged(const QString &ip);
    void peersUpdated(const QList<EasyTierDevice> &onlinePeers);
    void errorOccurred(const QString &message);

private:
    void setState(ConnectionState st);
    void probeExistingServiceThenStart();
    void launchChildProcess();
    void handlePeerCliFinished(int exitCode, QProcess::ExitStatus exitStatus, const QByteArray &stdoutData, const QByteArray &stderrData);

    ConnectionState m_state = Disconnected;
    QString m_vpsPeerUrl;
    QString m_networkName;
    QString m_networkSecret;
    QString m_hostname;
    int m_rpcPort = 15888;
    bool m_latencyFirst = true;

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
