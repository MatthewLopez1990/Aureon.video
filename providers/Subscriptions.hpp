#pragma once
#include "Remote.hpp"

namespace aureon::providers {
// The provider's installed client owns login, token refresh and sign-out.
enum class SdkAction { Connect, Write, Image, SignOut };
// A numbered piece of footage: what it is called, how it looks and how it sounds.
struct Exhibit {
    QString label;
    QByteArray image = {}, wav = {}; // PNG or JPEG, and 16-bit WAV.
};
struct SdkRequest {
    QString service;
    SdkAction action;
    QString binding = {}, material = {}, instruction = {};
    QJsonObject schema = {};
    QByteArray referencePng = {};
    QString model = {};
    QList<QByteArray> extraSheets = {};
    bool highEffort = false;
    QList<Exhibit> exhibits = {};
    QString effort = {}; // Overrides highEffort.
};
struct SdkReply {
    QString binding, label;
    bool images = false;
    QByteArray output = {};
    bool heard = false; // The model could listen to the exhibits.
};
struct SdkClients {
    QString root, codex, claude;
    std::function<bool(const QUrl&)> browse;
    static SdkClients installed();
    SdkReply run(const SdkRequest&, const Gate&, const media::Work&) const;
};
} // namespace aureon::providers
