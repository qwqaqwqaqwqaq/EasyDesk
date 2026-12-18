#pragma once

#include "easytierdevice.h"

#include <QByteArray>
#include <QList>
#include <QString>

namespace EasyDesk {

struct ParsedPeerSnapshot {
    QString localIpv4;
    QString localHostname;
    QList<EasyTierDevice> remotePeers;
    bool parseOk = false;
};

class EasyTierPeerParser {
public:
    // Parses `easytier-cli -o json peer` output across EasyTier v2.x formats.
    static ParsedPeerSnapshot parsePeerJson(const QByteArray &jsonBytes, qint64 nowEpoch = 0);

    // Strips optional CIDR suffix (e.g. "10.126.126.2/24" -> "10.126.126.2").
    static QString stripCidr(const QString &rawIp);

    // Escapes a string value safely for TOML basic string literals.
    static QString escapeToml(const QString &value);

    // Generates a clean EasyTier TOML config file (keeping network_secret out of CLI argv).
    // Uses dynamic port 0 listeners and isolated RPC port 15898 so EasyDesk never conflicts
    // with any pre-existing EasyTier instance on the same machine.
    static QString generateConfigToml(
        const QString &hostname,
        const QString &networkName,
        const QString &networkSecret,
        const QString &vpsPeerUrl,
        int rpcPort = 15898,
        const QString &devName = QStringLiteral("easydesk0"),
        bool latencyFirst = true
    );
};

} // namespace EasyDesk
