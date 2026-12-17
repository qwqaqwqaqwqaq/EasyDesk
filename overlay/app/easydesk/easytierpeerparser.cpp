#include "easytierpeerparser.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QRegularExpression>

namespace EasyDesk {

namespace {

double parseLatencyMs(const QJsonValue &val) {
    if (val.isDouble()) {
        return val.toDouble(-1.0);
    }
    if (val.isString()) {
        QString s = val.toString().trimmed().toLower();
        if (s.isEmpty() || s == QLatin1String("-") || s == QLatin1String("n/a")) {
            return -1.0;
        }
        bool isUs = s.endsWith(QLatin1String("us")) || s.endsWith(QStringLiteral("µs"));
        static const QRegularExpression numRe(QStringLiteral("([-+]?[0-9]*\\.?[0-9]+)"));
        const auto m = numRe.match(s);
        if (!m.hasMatch()) {
            return -1.0;
        }
        bool ok = false;
        double v = m.captured(1).toDouble(&ok);
        if (!ok) {
            return -1.0;
        }
        return isUs ? (v / 1000.0) : v;
    }
    return -1.0;
}

QString firstNonEmptyString(const QJsonObject &obj, const QStringList &keys) {
    for (const QString &k : keys) {
        const QJsonValue v = obj.value(k);
        if (v.isString()) {
            const QString s = v.toString().trimmed();
            if (!s.isEmpty() && s != QLatin1String("-")) {
                return s;
            }
        }
    }
    return QString();
}

} // namespace

QString EasyTierPeerParser::stripCidr(const QString &rawIp) {
    const QString trimmed = rawIp.trimmed();
    const int slash = trimmed.indexOf(QLatin1Char('/'));
    return (slash > 0) ? trimmed.left(slash) : trimmed;
}

ParsedPeerSnapshot EasyTierPeerParser::parsePeerJson(const QByteArray &jsonBytes, qint64 nowEpoch) {
    ParsedPeerSnapshot snap;
    if (nowEpoch <= 0) {
        nowEpoch = QDateTime::currentSecsSinceEpoch();
    }

    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(jsonBytes, &err);
    if (err.error != QJsonParseError::NoError) {
        return snap;
    }

    QJsonArray arr;
    if (doc.isArray()) {
        arr = doc.array();
    } else if (doc.isObject()) {
        const QJsonObject root = doc.object();
        if (root.value(QStringLiteral("peers")).isArray()) {
            arr = root.value(QStringLiteral("peers")).toArray();
        } else if (root.value(QStringLiteral("routes")).isArray()) {
            arr = root.value(QStringLiteral("routes")).toArray();
        } else {
            return snap;
        }
    } else {
        return snap;
    }

    snap.parseOk = true;

    for (const QJsonValue &itemVal : arr) {
        if (!itemVal.isObject()) {
            continue;
        }
        const QJsonObject obj = itemVal.toObject();

        const QString ipv4 = stripCidr(firstNonEmptyString(obj, {
            QStringLiteral("ipv4"),
            QStringLiteral("ipv4_addr"),
            QStringLiteral("virtual_ipv4")
        }));

        // Skip public/VPS relay-only nodes that do not hold a virtual IPv4 in our mesh
        if (ipv4.isEmpty() || ipv4 == QLatin1String("0.0.0.0")) {
            continue;
        }

        const QString hostname = firstNonEmptyString(obj, {
            QStringLiteral("hostname"),
            QStringLiteral("host_name"),
            QStringLiteral("name")
        });

        const QJsonValue costVal = obj.value(QStringLiteral("cost"));
        bool isLocal = false;
        bool isP2p = false;
        QString routeType = QStringLiteral("Relay");

        if (costVal.isString()) {
            const QString cs = costVal.toString().trimmed().toLower();
            if (cs == QLatin1String("local") || cs == QLatin1String("0")) {
                isLocal = true;
                routeType = QStringLiteral("Local");
            } else if (cs == QLatin1String("p2p") || cs == QLatin1String("1")) {
                isP2p = true;
                routeType = QStringLiteral("P2P");
            } else if (cs.startsWith(QLatin1String("relay"))) {
                isP2p = false;
                routeType = QStringLiteral("Relay");
            } else {
                bool ok = false;
                int c = cs.toInt(&ok);
                if (ok && c == 0) {
                    isLocal = true;
                    routeType = QStringLiteral("Local");
                } else if (ok && c == 1) {
                    isP2p = true;
                    routeType = QStringLiteral("P2P");
                }
            }
        } else if (costVal.isDouble()) {
            const int c = costVal.toInt(-1);
            if (c == 0) {
                isLocal = true;
                routeType = QStringLiteral("Local");
            } else if (c == 1) {
                isP2p = true;
                routeType = QStringLiteral("P2P");
            }
        }

        // Also detect local node when tunnel_proto says "Local" or "-" with cost Local
        const QString tunnelProto = firstNonEmptyString(obj, {
            QStringLiteral("tunnel_proto"),
            QStringLiteral("tunnel"),
            QStringLiteral("proto")
        });
        if (tunnelProto.compare(QLatin1String("local"), Qt::CaseInsensitive) == 0) {
            isLocal = true;
            routeType = QStringLiteral("Local");
        }

        if (isLocal) {
            snap.localIpv4 = ipv4;
            snap.localHostname = hostname;
            continue;
        }

        EasyTierDevice dev;
        dev.hostname = hostname.isEmpty() ? ipv4 : hostname;
        dev.ipv4 = ipv4;
        dev.online = true;
        dev.isP2p = isP2p;
        dev.isLocalSelf = false;
        dev.routeType = routeType;
        dev.latencyMs = parseLatencyMs(obj.contains(QStringLiteral("lat_ms"))
                                           ? obj.value(QStringLiteral("lat_ms"))
                                           : obj.value(QStringLiteral("latency_ms")));
        dev.tunnelProto = tunnelProto.toUpper();
        dev.natType = firstNonEmptyString(obj, {
            QStringLiteral("nat_type"),
            QStringLiteral("nat")
        });
        dev.lastSeenEpoch = nowEpoch;

        snap.remotePeers.append(dev);
    }

    return snap;
}

QString EasyTierPeerParser::escapeToml(const QString &value) {
    QString out = value;
    out.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
    out.replace(QLatin1Char('"'), QStringLiteral("\\\""));
    out.replace(QLatin1Char('\n'), QStringLiteral("\\n"));
    out.replace(QLatin1Char('\r'), QStringLiteral("\\r"));
    return out;
}

QString EasyTierPeerParser::generateConfigToml(
    const QString &hostname,
    const QString &networkName,
    const QString &networkSecret,
    const QString &vpsPeerUrl,
    int rpcPort,
    const QString &devName,
    bool latencyFirst
) {
    QString toml;
    toml += QStringLiteral("instance_name = \"easydesk\"\n");
    toml += QStringLiteral("hostname = \"%1\"\n").arg(escapeToml(hostname));
    toml += QStringLiteral("dhcp = true\n");
    toml += QStringLiteral("rpc_portal = \"127.0.0.1:%1\"\n").arg(rpcPort);
    toml += QStringLiteral("listeners = [\n");
    toml += QStringLiteral("    \"tcp://0.0.0.0:11010\",\n");
    toml += QStringLiteral("    \"udp://0.0.0.0:11010\"\n");
    toml += QStringLiteral("]\n\n");

    toml += QStringLiteral("[network_identity]\n");
    toml += QStringLiteral("network_name = \"%1\"\n").arg(escapeToml(networkName));
    toml += QStringLiteral("network_secret = \"%1\"\n\n").arg(escapeToml(networkSecret));

    if (!vpsPeerUrl.trimmed().isEmpty()) {
        toml += QStringLiteral("[[peer]]\n");
        toml += QStringLiteral("uri = \"%1\"\n\n").arg(escapeToml(vpsPeerUrl.trimmed()));
    }

    toml += QStringLiteral("[flags]\n");
    toml += QStringLiteral("dev_name = \"%1\"\n").arg(escapeToml(devName));
    toml += QStringLiteral("latency_first = %1\n").arg(latencyFirst ? QStringLiteral("true") : QStringLiteral("false"));
    return toml;
}

} // namespace EasyDesk
