#pragma once

#include "easytierdevice.h"

#include <QAbstractListModel>
#include <QHash>
#include <QJsonArray>
#include <QList>
#include <QSet>
#include <QString>

namespace EasyDesk {

class EasyTierDeviceModel : public QAbstractListModel {
    Q_OBJECT

    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)
    Q_PROPERTY(int onlineCount READ onlineCount NOTIFY countChanged)

public:
    enum Roles {
        HostnameRole = Qt::UserRole + 1,
        Ipv4Role,
        OnlineRole,
        IsP2pRole,
        RouteTypeRole,
        LatencyMsRole,
        LatencyTextRole,
        TunnelProtoRole,
        NatTypeRole,
        LastSeenTextRole,
        PairedRole,
        PairingBusyRole
    };

    explicit EasyTierDeviceModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    int onlineCount() const;

    void loadHistory(const QJsonArray &historyArray);
    QJsonArray exportHistory() const;

    // Merges live online EasyTier peers (managed or read-only reused) with cached offline devices.
    void updateOnlinePeers(const QList<EasyTierDevice> &onlinePeers);

    // Replaces LAN / manually-added Moonlight hosts (used in LAN/Reuse mode, deduplicated against EasyTier IPs).
    void updateLanDevices(const QList<EasyTierDevice> &lanDevices);

    void setPairedIps(const QSet<QString> &pairedIps);
    void setPairingBusy(const QString &ipv4, bool busy);
    void removeDevice(const QString &ipv4);
    void clearAll();

signals:
    void countChanged();

private:
    struct Entry {
        EasyTierDevice dev;
        bool paired = false;
        bool pairingBusy = false;
    };

    static QString formatLastSeen(qint64 epochSecs, bool online);
    void rebuildSortedList();

    QHash<QString, EasyTierDevice> m_etByIp;
    QHash<QString, EasyTierDevice> m_lanByIp;
    QList<Entry> m_ordered;
    QSet<QString> m_pairedIps;
    QSet<QString> m_pairingBusyIps;
};

} // namespace EasyDesk
