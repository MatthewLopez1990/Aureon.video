#pragma once
#include "Studio.hpp"
#include <QStandardPaths>

class QQmlApplicationEngine;
class QQuickWindow;
namespace aureon::desktop {
class Dictation;
QQuickWindow* openWindow(QQmlApplicationEngine& engine, Studio& studio, Dictation* speech = nullptr);
} // namespace aureon::desktop
