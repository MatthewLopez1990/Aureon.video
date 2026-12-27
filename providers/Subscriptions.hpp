#pragma once
#include "Remote.hpp"

namespace aureon::providers {
// The provider's installed client owns login, token refresh and sign-out.
enum class SdkAction { Connect, Write, Image, SignOut };
struct SdkRequest {
    QString service;
    SdkAction action;
    QString binding = {}, material = {}, instruction = {};
    QJsonObject schema = {};
    QByteArray referencePng = {};
    QString model = {};
    QList<QByteArray> extraSheets = {};
    bool highEffort = false;
};
struct SdkReply {
    QString binding, label;
    bool images = false;
    QByteArray output = {};
};
struct SdkClients {
    QString root, codex, claude;
    std::function<bool(const QUrl&)> browse;
    static SdkClients installed();
    SdkReply run(const SdkRequest&, const Gate&, const media::Work&) const;
};
} // namespace aureon::providers
