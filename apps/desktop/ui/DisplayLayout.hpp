#pragma once
#include <QObject>
#include <QPointer>
#include <QQmlEngine>
#include <QWindow>

class DisplayLayout : public QObject {
    Q_OBJECT
    QML_ELEMENT
  public:
    explicit DisplayLayout(QObject* parent = nullptr);
    Q_INVOKABLE bool matches(const QVariantMap& record) const;
    Q_INVOKABLE void place(QWindow* panel, QWindow* owner, const QVariantMap& record);
    Q_INVOKABLE QVariantMap capture(QWindow* panel) const;
    Q_INVOKABLE void revalidate(QWindow* panel) const;
    static QRect inside(QRect preferred, QRect available);
  signals:
    void displayLost();
    void displaysChanged();

  private:
    void observe(QScreen* screen);
};
