#include "DisplayLayout.hpp"
#include <QCryptographicHash>
#include <QGuiApplication>
#include <QScreen>
namespace {
QString key(const QScreen* s) {
    auto value = s->name() + "|" + s->manufacturer() + "|" + s->model() + "|" + s->serialNumber();
    return QCryptographicHash::hash(value.toUtf8(), QCryptographicHash::Sha256).toHex();
}
QScreen* match(const QVariantMap& record) {
    for (auto* screen : QGuiApplication::screens())
        if (key(screen) == record.value("screen").toString())
            return screen;
    return nullptr;
}
} // namespace
DisplayLayout::DisplayLayout(QObject* parent) : QObject(parent) {
    for (auto* s : QGuiApplication::screens())
        observe(s);
    connect(qGuiApp, &QGuiApplication::screenAdded, this, [this](QScreen* screen) {
        observe(screen);
        emit displaysChanged();
    });
    connect(qGuiApp, &QGuiApplication::screenRemoved, this, [this] { emit displayLost(); });
}
void DisplayLayout::observe(QScreen* s) {
    connect(s, &QScreen::availableGeometryChanged, this, &DisplayLayout::displaysChanged);
    connect(s, &QScreen::logicalDotsPerInchChanged, this, &DisplayLayout::displaysChanged);
}
bool DisplayLayout::matches(const QVariantMap& record) const {
    return match(record) != nullptr;
}
QRect DisplayLayout::inside(QRect desired, QRect available) {
    const auto bounds = available.adjusted(8, 36, -8, -8);
    desired.setSize(desired.size().boundedTo(bounds.size()));
    desired.moveLeft(qBound(bounds.left(), desired.x(), bounds.right() - desired.width() + 1));
    desired.moveTop(qBound(bounds.top(), desired.y(), bounds.bottom() - desired.height() + 1));
    return desired;
}
void DisplayLayout::place(QWindow* panel, QWindow* owner, const QVariantMap& record) {
    if (!panel || !owner || !owner->screen())
        return;
    auto* screen = match(record);
    const auto restore = screen != nullptr;
    if (!screen) {
        screen = owner->screen();
        for (auto* other : QGuiApplication::screens())
            if (other != screen) {
                screen = other;
                break;
            }
    }
    const auto space = screen->availableGeometry();
    QRect area = panel->geometry();
    area.moveCenter(space.center());
    if (restore) {
        auto relative = [&](const char* name, int size) {
            return qRound(size * qBound(0., record.value(name).toDouble(), 1.));
        };
        area = QRect(space.x() + relative("x", space.width()), space.y() + relative("y", space.height()),
                     relative("w", space.width()), relative("h", space.height()));
    }
    area.setSize(area.size().expandedTo(panel->minimumSize()));
    panel->setScreen(screen);
    panel->setGeometry(inside(area, space));
}
QVariantMap DisplayLayout::capture(QWindow* panel) const {
    if (!panel || !panel->screen())
        return {};
    const auto space = panel->screen()->availableGeometry();
    const auto area = panel->geometry();
    return {{"screen", key(panel->screen())},
            {"x", double(area.x() - space.x()) / space.width()},
            {"y", double(area.y() - space.y()) / space.height()},
            {"w", double(area.width()) / space.width()},
            {"h", double(area.height()) / space.height()}};
}
void DisplayLayout::revalidate(QWindow* panel) const {
    if (panel && panel->screen() && panel->visibility() == QWindow::Windowed)
        panel->setGeometry(inside(panel->geometry(), panel->screen()->availableGeometry()));
}
