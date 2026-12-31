#pragma once
#include "apps/desktop/Studio.hpp"
class QQuickWindow;

namespace aureon::test {
void verifyInstaller(QQuickWindow& window);
void verifyConnections(QQuickWindow& window, desktop::Studio& studio);
void measureStartup(QQuickWindow& window);
void measureIdle(QQuickWindow& window);
void verifyExample(desktop::Studio& studio);
// Plays one note of every instrument packed into this copy of the app.
int verifyScore();
// Says one line, then takes it out of the wind again.
int verifyVoice();
int verifyMusic();
void verifySample(desktop::Studio& studio);
} // namespace aureon::test
