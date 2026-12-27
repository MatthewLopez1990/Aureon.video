#include "Connections.hpp"
#include "media/Codec.hpp"
#include <QProcess>
#include <QStandardPaths>

#ifdef Q_OS_MACOS
#include <Security/Security.h>
#elif defined(Q_OS_WIN)
#include <qt_windows.h>
#include <wincred.h>
#endif

namespace aureon::providers {
namespace {
using media::ensure;
#ifdef Q_OS_MACOS
class Query {
  public:
    explicit Query(const QString& identity) {
        fields = CFDictionaryCreateMutable(nullptr, 0, &kCFTypeDictionaryKeyCallBacks,
                                           &kCFTypeDictionaryValueCallBacks);
        auto label = identity.toCFString();
        CFDictionarySetValue(fields, kSecClass, kSecClassGenericPassword);
        CFDictionarySetValue(fields, kSecAttrService, CFSTR("video.aureon.provider"));
        CFDictionarySetValue(fields, kSecAttrAccount, label);
        CFRelease(label);
    }
    Query(const Query&) = delete;
    Query& operator=(const Query&) = delete;
    ~Query() { CFRelease(fields); }
    CFMutableDictionaryRef fields;
};
class Native final : public Vault {
  public:
    void save(const QString& identity, const QByteArray& secret) override {
        Query q(identity);
        auto data = secret.toCFData();
        CFDictionarySetValue(q.fields, kSecValueData, data);
        CFDictionarySetValue(q.fields, kSecAttrLabel, CFSTR("Aureon.video connection"));
        auto status = SecItemAdd(q.fields, nullptr);
        CFRelease(data);
        ensure(status == errSecSuccess, "Keychain could not save this connection.");
    }
    QByteArray read(const QString& identity) override {
        Query q(identity);
        CFDictionarySetValue(q.fields, kSecReturnData, kCFBooleanTrue);
        CFDictionarySetValue(q.fields, kSecMatchLimit, kSecMatchLimitOne);
        CFTypeRef item = nullptr;
        auto status = SecItemCopyMatching(q.fields, &item);
        ensure(status != errSecInteractionNotAllowed,
               "Keychain is locked or needs approval. Unlock this Mac and try again in Aureon.");
        ensure(status != errSecItemNotFound,
               "The saved key is missing on this Mac. Reconnect the account in Connections.");
        ensure(status != errSecAuthFailed,
               "Keychain access was denied. Allow access on this Mac to continue.");
        ensure(status == errSecSuccess && item,
               QString("This connection is unavailable in Keychain (error %1).").arg(status));
        auto value = QByteArray::fromCFData(static_cast<CFDataRef>(item));
        CFRelease(item);
        return value;
    }
    void remove(const QString& identity) override {
        Query q(identity);
        auto status = SecItemDelete(q.fields);
        ensure(status == errSecSuccess || status == errSecItemNotFound,
               "Keychain could not remove this connection.");
    }
};
#elif defined(Q_OS_WIN)
class Native final : public Vault {
    std::wstring key(const QString& id) const { return L"Aureon.video/" + id.toStdWString(); }

  public:
    void save(const QString& identity, const QByteArray& secret) override {
        auto label = key(identity);
        CREDENTIALW credentials{};
        credentials.Type = CRED_TYPE_GENERIC;
        credentials.TargetName = label.data();
        credentials.CredentialBlobSize = DWORD(secret.size());
        credentials.CredentialBlob = reinterpret_cast<LPBYTE>(const_cast<char*>(secret.constData()));
        credentials.Persist = CRED_PERSIST_LOCAL_MACHINE;
        ensure(CredWriteW(&credentials, 0), "Windows Credential Manager could not save the connection.");
    }
    QByteArray read(const QString& identity) override {
        PCREDENTIALW entry = nullptr;
        ensure(CredReadW(key(identity).c_str(), CRED_TYPE_GENERIC, 0, &entry),
               "Re-enter this connection in Credential Manager.");
        QByteArray value(reinterpret_cast<const char*>(entry->CredentialBlob),
                         entry->CredentialBlobSize);
        CredFree(entry);
        return value;
    }
    void remove(const QString& identity) override {
        ensure(CredDeleteW(key(identity).c_str(), CRED_TYPE_GENERIC, 0) ||
                   GetLastError() == ERROR_NOT_FOUND,
               "Windows could not remove the connection.");
    }
};
#else
class Native final : public Vault {
    QByteArray perform(const QString& key, QStringList args, const QByteArray& input = {}) {
        const auto program = QStandardPaths::findExecutable("secret-tool");
        ensure(!program.isEmpty(),
               "Install a Secret Service provider and secret-tool to save credentials.");
        QProcess process;
        process.start(program, args + QStringList{"application", "Aureon.video", "account", key});
        ensure(process.waitForStarted(), "Cannot open Secret Service.");
        if (!input.isEmpty())
            process.write(input);
        process.closeWriteChannel();
        ensure(process.waitForFinished() && !process.exitCode(),
               "Secret Service could not access this connection.");
        return process.readAllStandardOutput().trimmed();
    }

  public:
    void save(const QString& key, const QByteArray& value) override {
        perform(key, {"store", "--label=Aureon.video connection"}, value);
    }
    QByteArray read(const QString& key) override { return perform(key, {"lookup"}); }
    void remove(const QString& key) override { perform(key, {"clear"}); }
};
#endif
} // namespace
std::shared_ptr<Vault> platformVault() {
    return std::make_shared<Native>();
}
} // namespace aureon::providers
