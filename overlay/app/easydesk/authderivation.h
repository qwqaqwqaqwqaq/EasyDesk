#pragma once

#include <QString>

namespace EasyDesk {

struct DerivedCredentials {
    QString networkName;
    QString networkSecret;
    QString hostApiUser;
    QString hostApiPass;
    bool valid = false;

    bool operator==(const DerivedCredentials &other) const {
        return valid == other.valid &&
               networkName == other.networkName &&
               networkSecret == other.networkSecret &&
               hostApiUser == other.hostApiUser &&
               hostApiPass == other.hostApiPass;
    }
};

class AuthDerivation {
public:
    static constexpr int kPbkdf2Iterations = 100000;
    static constexpr const char *kHostApiUser = "easydesk";

    // Deterministic PBKDF2-HMAC-SHA256 derivation matching scripts/derive_credentials.py
    static DerivedCredentials derive(const QString &username, const QString &password);

    // Normalizes user input such as "1.2.3.4", "1.2.3.4:11010", "udp://vps.example.com"
    // into a valid EasyTier peer URI ("tcp://1.2.3.4:11010").
    static QString normalizeVpsUrl(const QString &rawInput, int defaultPort = 11010);

    // Validates whether an IPv4 string belongs to RFC1918 / CGNAT / loopback private ranges
    // (used to restrict self-signed TLS bypass strictly to EasyTier virtual/local hosts).
    static bool isPrivateOrLoopbackIpv4(const QString &ip);
};

} // namespace EasyDesk
