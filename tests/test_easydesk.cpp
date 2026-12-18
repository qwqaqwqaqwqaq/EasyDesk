#include <QtTest>

#include "authderivation.h"
#include "easytierdevicemodel.h"
#include "easytierpeerparser.h"

using namespace EasyDesk;

class EasyDeskTest : public QObject {
    Q_OBJECT

private slots:
    void testAuthDerivationGoldenVector() {
        // Must match scripts/derive_credentials.py --user alice --password secret123
        const DerivedCredentials c = AuthDerivation::derive(QStringLiteral("alice"), QStringLiteral("secret123"));
        QVERIFY(c.valid);
        QCOMPARE(c.networkName, QStringLiteral("ed-cb58d966435d1f91e8046311"));
        QCOMPARE(c.networkSecret, QStringLiteral("479341d677508374a8fc467bccc5a121"));
        QCOMPARE(c.hostApiUser, QStringLiteral("easydesk"));
        QCOMPARE(c.hostApiPass, QStringLiteral("f96b4b512a222c8cafb1c1706d74a69d"));

        // Trimmed username yields identical credentials
        const DerivedCredentials trimmed = AuthDerivation::derive(QStringLiteral("  alice  "), QStringLiteral("secret123"));
        QCOMPARE(trimmed, c);

        // Empty inputs are rejected
        QVERIFY(!AuthDerivation::derive(QString(), QStringLiteral("secret123")).valid);
        QVERIFY(!AuthDerivation::derive(QStringLiteral("alice"), QString()).valid);
    }

    void testNormalizeVpsUrl() {
        QCOMPARE(AuthDerivation::normalizeVpsUrl(QStringLiteral("1.2.3.4")),
                 QStringLiteral("tcp://1.2.3.4:11010"));
        QCOMPARE(AuthDerivation::normalizeVpsUrl(QStringLiteral("1.2.3.4:22020")),
                 QStringLiteral("tcp://1.2.3.4:22020"));
        QCOMPARE(AuthDerivation::normalizeVpsUrl(QStringLiteral("udp://vps.example.com")),
                 QStringLiteral("udp://vps.example.com:11010"));
        QCOMPARE(AuthDerivation::normalizeVpsUrl(QStringLiteral("  tcp://vps.example.com:11010  ")),
                 QStringLiteral("tcp://vps.example.com:11010"));
        QCOMPARE(AuthDerivation::normalizeVpsUrl(QString()), QString());
    }

    void testPrivateIpv4Guard() {
        QVERIFY(AuthDerivation::isPrivateOrLoopbackIpv4(QStringLiteral("10.126.126.2")));
        QVERIFY(AuthDerivation::isPrivateOrLoopbackIpv4(QStringLiteral("127.0.0.1")));
        QVERIFY(AuthDerivation::isPrivateOrLoopbackIpv4(QStringLiteral("172.16.5.9")));
        QVERIFY(AuthDerivation::isPrivateOrLoopbackIpv4(QStringLiteral("192.168.1.50")));
        QVERIFY(AuthDerivation::isPrivateOrLoopbackIpv4(QStringLiteral("100.64.0.8")));

        QVERIFY(!AuthDerivation::isPrivateOrLoopbackIpv4(QStringLiteral("8.8.8.8")));
        QVERIFY(!AuthDerivation::isPrivateOrLoopbackIpv4(QStringLiteral("1.1.1.1")));
        QVERIFY(!AuthDerivation::isPrivateOrLoopbackIpv4(QStringLiteral("172.32.0.1")));
        QVERIFY(!AuthDerivation::isPrivateOrLoopbackIpv4(QStringLiteral("not-an-ip")));
    }

    void testParseEasyTierPeerJson() {
        const QByteArray sample = R"JSON([
          {
            "ipv4": "10.126.126.1/24",
            "hostname": "my-laptop",
            "cost": "Local",
            "lat_ms": "-",
            "tunnel_proto": "-",
            "nat_type": "Restricted"
          },
          {
            "ipv4": "",
            "hostname": "easydesk-vps",
            "cost": "p2p",
            "lat_ms": "28.4ms",
            "tunnel_proto": "tcp",
            "nat_type": "NoPat"
          },
          {
            "ipv4": "10.126.126.2/24",
            "hostname": "home-gaming-pc",
            "cost": "p2p",
            "lat_ms": "12.5ms",
            "tunnel_proto": "udp",
            "nat_type": "PortRestricted"
          },
          {
            "ipv4": "10.126.126.3",
            "hostname": "office-ubuntu",
            "cost": 2,
            "lat_ms": 46.2,
            "tunnel_proto": "tcp",
            "nat_type": "Symmetric"
          }
        ])JSON";

        const ParsedPeerSnapshot snap = EasyTierPeerParser::parsePeerJson(sample, 1700000000);
        QVERIFY(snap.parseOk);
        QCOMPARE(snap.localIpv4, QStringLiteral("10.126.126.1"));
        QCOMPARE(snap.localHostname, QStringLiteral("my-laptop"));
        QCOMPARE(snap.remotePeers.size(), 2);

        const EasyTierDevice &d0 = snap.remotePeers.at(0);
        QCOMPARE(d0.hostname, QStringLiteral("home-gaming-pc"));
        QCOMPARE(d0.ipv4, QStringLiteral("10.126.126.2"));
        QVERIFY(d0.online);
        QVERIFY(d0.isP2p);
        QCOMPARE(d0.routeType, QStringLiteral("P2P"));
        QCOMPARE(d0.latencyMs, 12.5);
        QCOMPARE(d0.tunnelProto, QStringLiteral("UDP"));

        const EasyTierDevice &d1 = snap.remotePeers.at(1);
        QCOMPARE(d1.hostname, QStringLiteral("office-ubuntu"));
        QCOMPARE(d1.ipv4, QStringLiteral("10.126.126.3"));
        QVERIFY(d1.online);
        QVERIFY(!d1.isP2p);
        QCOMPARE(d1.routeType, QStringLiteral("Relay"));
        QCOMPARE(d1.latencyMs, 46.2);

        // Malformed JSON fails safely
        const ParsedPeerSnapshot bad = EasyTierPeerParser::parsePeerJson(QByteArray("{not-json"));
        QVERIFY(!bad.parseOk);
    }

    void testGenerateConfigToml() {
        const QString toml = EasyTierPeerParser::generateConfigToml(
            QStringLiteral("dev-\"box\""),
            QStringLiteral("ed-123456"),
            QStringLiteral("secret\\abc"),
            QStringLiteral("tcp://1.2.3.4:11010"),
            15898,
            QStringLiteral("easydesk0"),
            true
        );

        QVERIFY(toml.contains(QStringLiteral("hostname = \"dev-\\\"box\\\"\"")));
        QVERIFY(toml.contains(QStringLiteral("network_name = \"ed-123456\"")));
        QVERIFY(toml.contains(QStringLiteral("network_secret = \"secret\\\\abc\"")));
        QVERIFY(toml.contains(QStringLiteral("uri = \"tcp://1.2.3.4:11010\"")));
        QVERIFY(toml.contains(QStringLiteral("dhcp = true")));
        QVERIFY(toml.contains(QStringLiteral("rpc_portal = \"127.0.0.1:15898\"")));
        QVERIFY(toml.contains(QStringLiteral("tcp://0.0.0.0:0")));
        QVERIFY(toml.contains(QStringLiteral("udp://0.0.0.0:0")));
    }

    void testDeviceModelMergeAndSorting() {
        EasyTierDeviceModel model;

        EasyTierDevice offlineOld;
        offlineOld.hostname = QStringLiteral("lab-box");
        offlineOld.ipv4 = QStringLiteral("10.126.126.9");
        offlineOld.lastSeenEpoch = 1700000000;
        QJsonArray hist;
        hist.append(offlineOld.toJson());
        model.loadHistory(hist);
        QCOMPARE(model.rowCount(), 1);
        QCOMPARE(model.onlineCount(), 0);

        EasyTierDevice relayDev;
        relayDev.hostname = QStringLiteral("office-relay");
        relayDev.ipv4 = QStringLiteral("10.126.126.5");
        relayDev.online = true;
        relayDev.isP2p = false;
        relayDev.routeType = QStringLiteral("Relay");
        relayDev.latencyMs = 45.0;

        EasyTierDevice p2pFast;
        p2pFast.hostname = QStringLiteral("home-fast");
        p2pFast.ipv4 = QStringLiteral("10.126.126.2");
        p2pFast.online = true;
        p2pFast.isP2p = true;
        p2pFast.routeType = QStringLiteral("P2P");
        p2pFast.latencyMs = 8.2;

        model.updateOnlinePeers({relayDev, p2pFast});
        QCOMPARE(model.rowCount(), 3);
        QCOMPARE(model.onlineCount(), 2);

        // Order: Online P2P -> Online Relay -> Offline history
        QCOMPARE(model.data(model.index(0), EasyTierDeviceModel::HostnameRole).toString(), QStringLiteral("home-fast"));
        QCOMPARE(model.data(model.index(1), EasyTierDeviceModel::HostnameRole).toString(), QStringLiteral("office-relay"));
        QCOMPARE(model.data(model.index(2), EasyTierDeviceModel::HostnameRole).toString(), QStringLiteral("lab-box"));

        // LAN merge deduplicates existing IP (10.126.126.2) and adds unique LAN host (192.168.1.50)
        EasyTierDevice dupLan;
        dupLan.hostname = QStringLiteral("dup-should-skip");
        dupLan.ipv4 = QStringLiteral("10.126.126.2");
        dupLan.online = true;
        dupLan.isP2p = true;
        dupLan.routeType = QStringLiteral("LAN");

        EasyTierDevice uniqueLan;
        uniqueLan.hostname = QStringLiteral("lan-workstation");
        uniqueLan.ipv4 = QStringLiteral("192.168.1.50");
        uniqueLan.online = true;
        uniqueLan.isP2p = true;
        uniqueLan.routeType = QStringLiteral("LAN");

        model.updateLanDevices({dupLan, uniqueLan});
        QCOMPARE(model.rowCount(), 4);
        QCOMPARE(model.onlineCount(), 3);
        // Online P2P & LAN stay ahead of Relay & Offline
        QCOMPARE(model.data(model.index(0), EasyTierDeviceModel::HostnameRole).toString(), QStringLiteral("home-fast"));
        QCOMPARE(model.data(model.index(1), EasyTierDeviceModel::HostnameRole).toString(), QStringLiteral("lan-workstation"));
        QCOMPARE(model.data(model.index(2), EasyTierDeviceModel::HostnameRole).toString(), QStringLiteral("office-relay"));

        model.removeDevice(QStringLiteral("10.126.126.9"));
        QCOMPARE(model.rowCount(), 3);
    }
};

QTEST_MAIN(EasyDeskTest)
#include "test_easydesk.moc"
