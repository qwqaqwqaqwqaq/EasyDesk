#include "easytierdevicemodel.h"

#include <QDateTime>
#include <algorithm>

namespace EasyDesk {

EasyTierDeviceModel::EasyTierDeviceModel(QObject *parent)
    : QAbstractListModel(parent) {
}

int EasyTierDeviceModel::rowCount(const QModelIndex &parent) const {
    if (parent.isValid()) {
        return 0;
    }
    return m_ordered.size();
}

int EasyTierDeviceModel::onlineCount() const {
    int n = 0;
    for (const Entry &e : m_ordered) {
        if (e.dev.online) {
            ++n;
        }
    }
    return n;
}

QHash<int, QByteArray> EasyTierDeviceModel::roleNames() const {
    return {
        {HostnameRole, "hostname"},
        {Ipv4Role, "ipv4"},
        {OnlineRole, "online"},
        {IsP2pRole, "isP2p"},
        {RouteTypeRole, "routeType"},
        {LatencyMsRole, "latencyMs"},
        {LatencyTextRole, "latencyText"},
        {TunnelProtoRole, "tunnelProto"},
        {NatTypeRole, "natType"},
        {LastSeenTextRole, "lastSeenText"},
        {PairedRole, "paired"},
        {PairingBusyRole, "pairingBusy"}
    };
}

QVariant EasyTierDeviceModel::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= m_ordered.size()) {
        return QVariant();
    }

    const Entry &e = m_ordered.at(index.row());
    switch (role) {
    case HostnameRole:
        return e.dev.hostname;
    case Ipv4Role:
        return e.dev.ipv4;
    case OnlineRole:
        return e.dev.online;
    case IsP2pRole:
        return e.dev.isP2p;
    case RouteTypeRole:
        return e.dev.routeType;
    case LatencyMsRole:
        return e.dev.latencyMs;
    case LatencyTextRole:
        if (!e.dev.online || e.dev.latencyMs < 0.0) {
            return QStringLiteral("--");
        }
        return QStringLiteral("%1 ms").arg(QString::number(e.dev.latencyMs, 'f', 1));
    case TunnelProtoRole:
        return e.dev.tunnelProto;
    case NatTypeRole:
        return e.dev.natType;
    case LastSeenTextRole:
        return formatLastSeen(e.dev.lastSeenEpoch, e.dev.online);
    case PairedRole:
        return e.paired;
    case PairingBusyRole:
        return e.pairingBusy;
    default:
        return QVariant();
    }
}

QString EasyTierDeviceModel::formatLastSeen(qint64 epochSecs, bool online) {
    if (online) {
        return QStringLiteral("在线");
    }
    if (epochSecs <= 0) {
        return QStringLiteral("离线");
    }
    const QDateTime dt = QDateTime::fromSecsSinceEpoch(epochSecs);
    return QStringLiteral("上次在线 %1").arg(dt.toString(QStringLiteral("MM-dd HH:mm")));
}

void EasyTierDeviceModel::loadHistory(const QJsonArray &historyArray) {
    m_etByIp.clear();
    for (const QJsonValue &v : historyArray) {
        if (!v.isObject()) continue;
        EasyTierDevice d = EasyTierDevice::fromJson(v.toObject());
        if (d.ipv4.isEmpty()) continue;
        m_etByIp.insert(d.ipv4, d);
    }
    rebuildSortedList();
}

QJsonArray EasyTierDeviceModel::exportHistory() const {
    QJsonArray arr;
    for (auto it = m_etByIp.cbegin(); it != m_etByIp.cend(); ++it) {
        arr.append(it.value().toJson());
    }
    return arr;
}

void EasyTierDeviceModel::updateOnlinePeers(const QList<EasyTierDevice> &onlinePeers) {
    for (auto it = m_etByIp.begin(); it != m_etByIp.end(); ++it) {
        it->online = false;
        it->isP2p = false;
        it->routeType = QStringLiteral("Offline");
        it->latencyMs = -1.0;
    }

    for (const EasyTierDevice &peer : onlinePeers) {
        if (peer.ipv4.isEmpty()) continue;
        m_etByIp.insert(peer.ipv4, peer);
    }

    rebuildSortedList();
}

void EasyTierDeviceModel::updateLanDevices(const QList<EasyTierDevice> &lanDevices) {
    m_lanByIp.clear();
    for (const EasyTierDevice &d : lanDevices) {
        if (d.ipv4.isEmpty()) continue;
        m_lanByIp.insert(d.ipv4, d);
    }
    rebuildSortedList();
}

void EasyTierDeviceModel::setPairedIps(const QSet<QString> &pairedIps) {
    m_pairedIps = pairedIps;
    rebuildSortedList();
}

void EasyTierDeviceModel::setPairingBusy(const QString &ipv4, bool busy) {
    if (busy) {
        m_pairingBusyIps.insert(ipv4);
    } else {
        m_pairingBusyIps.remove(ipv4);
    }
    rebuildSortedList();
}

void EasyTierDeviceModel::removeDevice(const QString &ipv4) {
    bool removed = (m_etByIp.remove(ipv4) > 0);
    removed = (m_lanByIp.remove(ipv4) > 0) || removed;
    if (removed) {
        rebuildSortedList();
    }
}

void EasyTierDeviceModel::clearAll() {
    beginResetModel();
    m_etByIp.clear();
    m_lanByIp.clear();
    m_ordered.clear();
    endResetModel();
    emit countChanged();
}

void EasyTierDeviceModel::rebuildSortedList() {
    beginResetModel();
    QHash<QString, Entry> merged;

    // 1. Add EasyTier peers first (they carry richer P2P/Relay & latency metrics)
    for (auto it = m_etByIp.cbegin(); it != m_etByIp.cend(); ++it) {
        Entry e;
        e.dev = it.value();
        e.paired = m_pairedIps.contains(it.key());
        e.pairingBusy = m_pairingBusyIps.contains(it.key());
        merged.insert(it.key(), e);
    }

    // 2. Add LAN / manual Moonlight hosts without duplicating active EasyTier entries
    for (auto it = m_lanByIp.cbegin(); it != m_lanByIp.cend(); ++it) {
        if (merged.contains(it.key())) {
            // If EasyTier entry was offline but Moonlight says LAN reachable, prefer online status
            if (!merged[it.key()].dev.online && it.value().online) {
                merged[it.key()].dev = it.value();
            }
            continue;
        }
        Entry e;
        e.dev = it.value();
        e.paired = m_pairedIps.contains(it.key());
        e.pairingBusy = m_pairingBusyIps.contains(it.key());
        merged.insert(it.key(), e);
    }

    m_ordered = merged.values();
    std::sort(m_ordered.begin(), m_ordered.end(), [](const Entry &a, const Entry &b) {
        // 1. Online devices first
        if (a.dev.online != b.dev.online) {
            return a.dev.online;
        }
        // 2. Direct (P2P / LAN) before Relay
        const bool aDirect = a.dev.isP2p || a.dev.routeType == QLatin1String("LAN");
        const bool bDirect = b.dev.isP2p || b.dev.routeType == QLatin1String("LAN");
        if (aDirect != bDirect) {
            return aDirect;
        }
        // 3. Lower latency first when both online with measured latency
        if (a.dev.online && a.dev.latencyMs >= 0.0 && b.dev.latencyMs >= 0.0 &&
            a.dev.latencyMs != b.dev.latencyMs) {
            return a.dev.latencyMs < b.dev.latencyMs;
        }
        // 4. Recent lastSeen first when offline
        if (!a.dev.online && a.dev.lastSeenEpoch != b.dev.lastSeenEpoch) {
            return a.dev.lastSeenEpoch > b.dev.lastSeenEpoch;
        }
        return a.dev.hostname.compare(b.dev.hostname, Qt::CaseInsensitive) < 0;
    });
    endResetModel();
    emit countChanged();
}

} // namespace EasyDesk
