#include "authderivation.h"

#include <QByteArray>
#include <QHostAddress>
#include <QRegularExpression>
#include <QUrl>

#include <openssl/evp.h>

namespace EasyDesk {

namespace {

constexpr const char *kSaltNetName = "easydesk-net-name-v1";
constexpr const char *kSaltNetSecret = "easydesk-net-secret-v1";
constexpr const char *kSaltHostApi = "easydesk-host-api-v1";

QString pbkdf2Hex(const QByteArray &material, const char *salt, int dkLen) {
    QByteArray out(dkLen, '\0');
    const int ok = PKCS5_PBKDF2_HMAC(
        material.constData(),
        material.size(),
        reinterpret_cast<const unsigned char *>(salt),
        static_cast<int>(qstrlen(salt)),
        AuthDerivation::kPbkdf2Iterations,
        EVP_sha256(),
        dkLen,
        reinterpret_cast<unsigned char *>(out.data())
    );
    if (ok != 1) {
        return QString();
    }
    return QString::fromLatin1(out.toHex());
}

} // namespace

DerivedCredentials AuthDerivation::derive(const QString &username, const QString &password) {
    DerivedCredentials result;
    const QString user = username.trimmed();
    if (user.isEmpty() || password.isEmpty()) {
        return result;
    }

    const QByteArray material = (user + QLatin1Char(':') + password).toUtf8();
    const QString netNameHex = pbkdf2Hex(material, kSaltNetName, 12);
    const QString netSecretHex = pbkdf2Hex(material, kSaltNetSecret, 16);
    const QString hostPassHex = pbkdf2Hex(material, kSaltHostApi, 16);

    if (netNameHex.isEmpty() || netSecretHex.isEmpty() || hostPassHex.isEmpty()) {
        return result;
    }

    result.networkName = QStringLiteral("ed-") + netNameHex;
    result.networkSecret = netSecretHex;
    result.hostApiUser = QString::fromLatin1(kHostApiUser);
    result.hostApiPass = hostPassHex;
    result.valid = true;
    return result;
}

QString AuthDerivation::normalizeVpsUrl(const QString &rawInput, int defaultPort) {
    QString trimmed = rawInput.trimmed();
    if (trimmed.isEmpty()) {
        return QString();
    }

    static const QRegularExpression schemeRe(QStringLiteral("^[a-zA-Z][a-zA-Z0-9+.-]*://"));
    if (!schemeRe.match(trimmed).hasMatch()) {
        trimmed.prepend(QStringLiteral("tcp://"));
    }

    QUrl url(trimmed);
    if (!url.isValid() || url.host().isEmpty()) {
        return trimmed;
    }

    if (url.port() <= 0) {
        url.setPort(defaultPort);
    }

    return url.toString(QUrl::RemoveFragment);
}

bool AuthDerivation::isPrivateOrLoopbackIpv4(const QString &ip) {
    QHostAddress addr;
    if (!addr.setAddress(ip.trimmed())) {
        return false;
    }
    bool ok = false;
    const quint32 v4 = addr.toIPv4Address(&ok);
    if (!ok) {
        return false;
    }

    const quint8 a = static_cast<quint8>((v4 >> 24) & 0xFF);
    const quint8 b = static_cast<quint8>((v4 >> 16) & 0xFF);

    if (a == 10) return true;                          // 10.0.0.0/8 (EasyTier default)
    if (a == 127) return true;                         // 127.0.0.0/8 (loopback)
    if (a == 172 && b >= 16 && b <= 31) return true;   // 172.16.0.0/12
    if (a == 192 && b == 168) return true;             // 192.168.0.0/16
    if (a == 100 && b >= 64 && b <= 127) return true;  // 100.64.0.0/10 (CGNAT / VPN)
    return false;
}

} // namespace EasyDesk
