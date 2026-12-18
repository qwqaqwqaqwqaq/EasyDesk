#pragma once

#include <QNetworkAccessManager>
#include <QObject>
#include <QString>
#include <QVariantMap>

namespace EasyDesk {

// Inspects and updates the local Apollo / Sunshine host service via https://127.0.0.1:47990/api/config,
// and triggers OS-native elevated host/service setup scripts.
class HostConfigManager : public QObject {
    Q_OBJECT

    Q_PROPERTY(bool hostReachable READ hostReachable NOTIFY hostStateChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QString statusMessage READ statusMessage NOTIFY hostStateChanged)
    Q_PROPERTY(QVariantMap hostConfig READ hostConfig NOTIFY hostConfigChanged)

public:
    explicit HostConfigManager(QObject *parent = nullptr);

    void setApiCredentials(const QString &apiUser, const QString &apiPass);

    bool hostReachable() const { return m_hostReachable; }
    bool busy() const { return m_busy; }
    QString statusMessage() const { return m_statusMessage; }
    QVariantMap hostConfig() const { return m_hostConfig; }

    Q_INVOKABLE void fetchConfig();
    Q_INVOKABLE void saveConfig(const QVariantMap &updates);
    Q_INVOKABLE void runHostInstallHelper(const QString &vpsUrl,
                                          const QString &username,
                                          const QString &password,
                                          const QString &networkName,
                                          const QString &networkSecret,
                                          const QString &hostname,
                                          bool installEasyTier = true,
                                          int managedRpcPort = 15898);

signals:
    void hostStateChanged();
    void busyChanged();
    void hostConfigChanged();
    void configSaved(bool success, const QString &message);
    void hostHelperFinished(bool success, const QString &message);

private:
    QNetworkRequest buildLocalRequest(const QString &path) const;
    void setBusy(bool b);

    QNetworkAccessManager m_nam;
    QString m_apiUser;
    QString m_apiPass;
    bool m_hostReachable = false;
    bool m_busy = false;
    QString m_statusMessage = QStringLiteral("未检测本机被控服务");
    QVariantMap m_hostConfig;
};

} // namespace EasyDesk
