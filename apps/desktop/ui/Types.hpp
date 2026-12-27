#pragma once
#include "apps/desktop/Studio.hpp"
#include <QQmlEngine>

struct StudioSingleton {
    Q_GADGET
    QML_FOREIGN(aureon::desktop::Studio)
    QML_NAMED_ELEMENT(Studio)
    QML_SINGLETON
  public:
    static inline aureon::desktop::Studio* instance = nullptr;
    static aureon::desktop::Studio* create(QQmlEngine*, QJSEngine*) {
        QJSEngine::setObjectOwnership(instance, QJSEngine::CppOwnership);
        return instance;
    }
};
struct PlayerType {
    Q_GADGET
    QML_FOREIGN(aureon::desktop::Transport)
    QML_NAMED_ELEMENT(Transport)
    QML_UNCREATABLE("Provided by Studio")
};

#include "apps/desktop/Updates.hpp"
struct UpdatesSingleton {
    Q_GADGET
    QML_FOREIGN(aureon::desktop::Updates)
    QML_NAMED_ELEMENT(Updates)
    QML_SINGLETON
  public:
    static aureon::desktop::Updates* create(QQmlEngine* engine, QJSEngine*) {
        return new aureon::desktop::Updates({}, engine);
    }
};

#include "apps/desktop/Dictation.hpp"
struct DictationSingleton {
    Q_GADGET
    QML_FOREIGN(aureon::desktop::Dictation)
    QML_NAMED_ELEMENT(Dictation)
    QML_SINGLETON
  public:
    static inline aureon::desktop::Dictation* instance = nullptr;
    static aureon::desktop::Dictation* create(QQmlEngine*, QJSEngine*) {
        QJSEngine::setObjectOwnership(instance, QJSEngine::CppOwnership);
        return instance;
    }
};

#include "apps/desktop/Film.hpp"
struct FilmSingleton {
    Q_GADGET
    QML_FOREIGN(aureon::desktop::Film)
    QML_NAMED_ELEMENT(Film)
    QML_SINGLETON
  public:
    static aureon::desktop::Film* create(QQmlEngine*, QJSEngine*) {
        auto* instance = StudioSingleton::instance->film();
        QJSEngine::setObjectOwnership(instance, QJSEngine::CppOwnership);
        return instance;
    }
};

#include "apps/desktop/Dialogue.hpp"
struct DialogueSingleton {
    Q_GADGET
    QML_FOREIGN(aureon::desktop::Dialogue)
    QML_NAMED_ELEMENT(Dialogue)
    QML_SINGLETON
  public:
    static aureon::desktop::Dialogue* create(QQmlEngine*, QJSEngine*) {
        auto* instance = StudioSingleton::instance->dialogue();
        QJSEngine::setObjectOwnership(instance, QJSEngine::CppOwnership);
        return instance;
    }
};

#include "apps/desktop/GraphicDesk.hpp"
struct GraphicsSingleton {
    Q_GADGET
    QML_FOREIGN(aureon::desktop::GraphicDesk)
    QML_NAMED_ELEMENT(Graphics)
    QML_SINGLETON
  public:
    static aureon::desktop::GraphicDesk* create(QQmlEngine*, QJSEngine*) {
        auto* instance = StudioSingleton::instance->graphics();
        QJSEngine::setObjectOwnership(instance, QJSEngine::CppOwnership);
        return instance;
    }
};

#include "apps/desktop/YouTube.hpp"
struct YouTubeType {
    Q_GADGET
    QML_FOREIGN(aureon::desktop::YouTube)
    QML_NAMED_ELEMENT(YouTubeUpload)
};
