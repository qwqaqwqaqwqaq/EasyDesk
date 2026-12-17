#pragma once

#include <QNetworkAccessManager>
#include <QObject>
#include <QString>

namespace EasyDesk {

// Automates Sunshine / Apollo PIN pairing over the EasyTier private network
// via POST https://<hostIp>:47990/api/pin (HTTP Basic Auth).
// Also supports remote PIN approval for Android Moonlight V+ devices.
class AutoPairManager : public QObject {
    Q_OBJECT

public:
    explicit AutoPairManager(QObject *parent = nullptr);

    void setApiCredentials(const QString &apiUser, const QString &apiPass);

    // Submits a 4-digit PIN to a target host's Sunshine/Apollo API with automatic
    // retry (waiting for the incoming GameStream pairing session to appear on the host).
    void submitPin(const QString &hostIp,
                   const QString &pin,
                   const QString &clientName,
                   int maxRetries = 4,
                   int initialDelayMs = 300);

signals:
    void pinSubmitted(const QString &hostIp, bool success, const QString &message);

private:
    void sendPinAttempt(const QString &hostIp,
                        const QString &pin,
                        const QString &clientName,
                        int attempt,
                        int maxRetries);

    QNetworkAccessManager m_nam;
    QString m_apiUser;
    QString m_apiPass;
};

} // namespace EasyDesk
