#pragma once
#include "apps/desktop/Studio.hpp"
class QQuickWindow;

namespace aureon::test {
void verifyInstaller(QQuickWindow& window);
void verifyConnections(QQuickWindow& window, desktop::Studio& studio);
void measureStartup(QQuickWindow& window);
void measureIdle(QQuickWindow& window);
void verifyExample(desktop::Studio& studio);
void verifySample(desktop::Studio& studio);
} // namespace aureon::test
