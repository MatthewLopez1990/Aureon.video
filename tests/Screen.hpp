#pragma once
#include "Checks.hpp"
#include <QGuiApplication>
#include <QPointer>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTest>

namespace ui_test {
// Making video shares the computer with other tests, so it gets more time than a click.
constexpr int making = 60000;
template <class Condition> void waitFor(Condition state, const char* reason, int limit = 10000) {
    check(QTest::qWaitFor(state, limit), reason);
}
struct Screen {
    QQuickWindow* window;
    QString output;
    QQuickItem* visual(QQuickItem* root, const char* name) {
        if (!root->isVisible() || !root->isEnabled())
            return nullptr;
        if (root->objectName() == name)
            return root;
        for (auto* child : root->childItems())
            if (auto* match = visual(child, name))
                return match;
        return nullptr;
    }
    QQuickItem* find(const char* name) {
        const auto list = window->findChildren<QQuickItem*>(name);
        for (auto* item : list)
            if (item->isVisible() && item->isEnabled())
                return item;
        for (auto* w : QGuiApplication::allWindows())
            if (auto* quick = qobject_cast<QQuickWindow*>(w); quick && quick->isVisible())
                if (auto* item = visual(quick->contentItem(), name))
                    return item;
        return nullptr;
    }
    QQuickItem* get(const char* name) {
        waitFor([&] { return find(name) != nullptr; }, name);
        return find(name);
    }
    QPoint point(const char* name) {
        // Loader items can be visible for a frame before their layouts have placed them.
        QList<QPointer<QQuickItem>> ancestors;
        for (auto* item = get(name); item; item = item->parentItem())
            ancestors.prepend(item);
        for (const auto& ancestor : ancestors)
            if (ancestor)
                ancestor->ensurePolished();
        auto* item = get(name);
        return item->mapToScene(item->boundingRect().center()).toPoint();
    }
    void click(const char* name) {
        auto* target = get(name)->window();
        const auto at = point(name);
        check(target && QRect(QPoint(), target->size()).contains(at),
              std::string("Reachable button: ") + name + " at " + std::to_string(at.x()) + "," +
                  std::to_string(at.y()));
        QTest::mouseClick(target, Qt::LeftButton, Qt::NoModifier, at);
        QTest::qWait(30);
    }
    void capture(const QString& name) {
        QTest::qWait(140);
        const auto image = window->grabWindow();
        check(!image.isNull() && image.save(output + "/" + name + ".png"), "Capture native workspace");
    }
};
} // namespace ui_test
