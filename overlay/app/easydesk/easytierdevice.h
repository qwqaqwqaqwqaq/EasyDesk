#pragma once

#include <QJsonObject>
#include <QString>

namespace EasyDesk {

struct EasyTierDevice {
    QString hostname;
    QString ipv4;
    bool online = false;
    bool isP2p = false;
    bool isLocalSelf = false;
    QString routeType;    // "P2P", "Relay", "Local", "Offline"
    double latencyMs = -1.0;
    QString tunnelProto;  // "UDP", "TCP", "QUIC", etc.
    QString natType;
    qint64 lastSeenEpoch = 0;

    QJsonObject toJson() const {
        QJsonObject obj;
        obj[QStringLiteral("hostname")] = hostname;
        obj[QStringLiteral("ipv4")] = ipv4;
        obj[QStringLiteral("routeType")] = routeType;
        obj[QStringLiteral("tunnelProto")] = tunnelProto;
        obj[QStringLiteral("natType")] = natType;
        obj[QStringLiteral("lastSeenEpoch")] = lastSeenEpoch;
        return obj;
    }

    static EasyTierDevice fromJson(const QJsonObject &obj) {
        EasyTierDevice d;
        d.hostname = obj.value(QStringLiteral("hostname")).toString();
        d.ipv4 = obj.value(QStringLiteral("ipv4")).toString();
        d.online = false;
        d.isP2p = false;
        d.isLocalSelf = false;
        d.routeType = QStringLiteral("Offline");
        d.latencyMs = -1.0;
        d.tunnelProto = obj.value(QStringLiteral("tunnelProto")).toString();
        d.natType = obj.value(QStringLiteral("natType")).toString();
        d.lastSeenEpoch = obj.value(QStringLiteral("lastSeenEpoch")).toVariant().toLongLong();
        return d;
    }
};

} // namespace EasyDesk
