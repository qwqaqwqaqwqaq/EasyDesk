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
    m_byIp.clear();
    for (const QJsonValue &v : historyArray) {
        if (!v.isObject()) continue;
        EasyTierDevice d = EasyTierDevice::fromJson(v.toObject());
        if (d.ipv4.isEmpty()) continue;
        Entry e;
        e.dev = d;
        e.paired = m_pairedIps.contains(d.ipv4);
        e.pairingBusy = m_pairingBusyIps.contains(d.ipv4);
        m_byIp.insert(d.ipv4, e);
    }
    rebuildSortedList();
}

QJsonArray EasyTierDeviceModel::exportHistory() const {
    QJsonArray arr;
    for (const Entry &e : m_ordered) {
        arr.append(e.dev.toJson());
    }
    return arr;
}

void EasyTierDeviceModel::updateOnlinePeers(const QList<EasyTierDevice> &onlinePeers) {
    // Mark all currently known devices offline before applying live snapshot
    for (auto it = m_byIp.begin(); it != m_byIp.end(); ++it) {
        it->dev.online = false;
        it->dev.isP2p = false;
        it->dev.routeType = QStringLiteral("Offline");
        it->dev.latencyMs = -1.0;
    }

    for (const EasyTierDevice &peer : onlinePeers) {
        if (peer.ipv4.isEmpty()) continue;
        Entry e;
        e.dev = peer;
        e.paired = m_pairedIps.contains(peer.ipv4);
        e.pairingBusy = m_pairingBusyIps.contains(peer.ipv4);
        m_byIp.insert(peer.ipv4, e);
    }

    rebuildSortedList();
}

void EasyTierDeviceModel::setPairedIps(const QSet<QString> &pairedIps) {
    m_pairedIps = pairedIps;
    for (auto it = m_byIp.begin(); it != m_byIp.end(); ++it) {
        it->paired = m_pairedIps.contains(it.key());
    }
    rebuildSortedList();
}

void EasyTierDeviceModel::setPairingBusy(const QString &ipv4, bool busy) {
    if (busy) {
        m_pairingBusyIps.insert(ipv4);
    } else {
        m_pairingBusyIps.remove(ipv4);
    }
    if (m_byIp.contains(ipv4)) {
        m_byIp[ipv4].pairingBusy = busy;
        rebuildSortedList();
    }
}

void EasyTierDeviceModel::removeDevice(const QString &ipv4) {
    if (m_byIp.remove(ipv4) > 0) {
        rebuildSortedList();
    }
}

void EasyTierDeviceModel::clearAll() {
    beginResetModel();
    m_byIp.clear();
    m_ordered.clear();
    endResetModel();
    emit countChanged();
}

void EasyTierDeviceModel::rebuildSortedList() {
    beginResetModel();
    m_ordered = m_byIp.values();
    std::sort(m_ordered.begin(), m_ordered.end(), [](const Entry &a, const Entry &b) {
        // 1. Online devices first
        if (a.dev.online != b.dev.online) {
            return a.dev.online;
        }
        // 2. P2P before Relay
        if (a.dev.isP2p != b.dev.isP2p) {
            return a.dev.isP2p;
        }
        // 3. Lower latency first when both online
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
