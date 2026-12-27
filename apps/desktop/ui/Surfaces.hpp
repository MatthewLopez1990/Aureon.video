#pragma once
#include "apps/desktop/Studio.hpp"
#include <QQuickPaintedItem>

// Paint the built-in 24-unit paths as ordinary clipped items. A layer-backed shape keeps
// a window reference when a popup moves from the docked viewer to a detached viewer.
class GlyphStroke : public QQuickPaintedItem {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString pathData MEMBER pathData NOTIFY styleChanged)
    Q_PROPERTY(QColor stroke MEMBER stroke NOTIFY styleChanged)
    Q_PROPERTY(bool filled MEMBER filled NOTIFY styleChanged)
  public:
    GlyphStroke();
    void paint(QPainter*) override;
  signals:
    void styleChanged();

  private:
    QString pathData;
    QColor stroke;
    bool filled = false;
};

class Picture : public QQuickPaintedItem {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QImage frame READ frame WRITE setFrame NOTIFY frameChanged)
    Q_PROPERTY(bool crop MEMBER crop NOTIFY styleChanged)
    Q_PROPERTY(int radius MEMBER radius NOTIFY styleChanged)
  public:
    Picture();
    void paint(QPainter*) override;
    void setFrame(const QImage&);
    QImage frame() const { return still; }
  signals:
    void frameChanged();
    void styleChanged();

  private:
    QImage still;
    bool crop = false;
    int radius = 0;
};

// An animated graphic by itself, for galleries.
class SceneView : public QQuickPaintedItem {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString scene MEMBER scene NOTIFY sceneChanged)
    Q_PROPERTY(QStringList palette MEMBER palette NOTIFY sceneChanged) // Replaces the graphic's colors.
    Q_PROPERTY(qreal seconds MEMBER seconds NOTIFY sceneChanged)
    Q_PROPERTY(qreal length MEMBER length NOTIFY sceneChanged)
  public:
    SceneView();
    void paint(QPainter*) override;
  signals:
    void sceneChanged();

  private:
    QString scene;
    QStringList palette;
    qreal seconds = 0, length = 4;
};

class Strip : public QQuickPaintedItem {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(aureon::desktop::Studio* studio READ studio WRITE setStudio NOTIFY stripChanged)
    Q_PROPERTY(QString source READ source WRITE setSource NOTIFY stripChanged)
    Q_PROPERTY(int available MEMBER available NOTIFY stripChanged)
    Q_PROPERTY(bool waveform MEMBER waveform NOTIFY stripChanged)
    Q_PROPERTY(QColor waveColor MEMBER waveColor NOTIFY stripChanged)
    Q_PROPERTY(qreal fullWidth MEMBER fullWidth NOTIFY stripChanged)
    Q_PROPERTY(qreal scroll MEMBER scroll NOTIFY stripChanged)
    Q_PROPERTY(int first MEMBER first NOTIFY stripChanged)
    Q_PROPERTY(int end MEMBER end NOTIFY stripChanged)
    Q_PROPERTY(qreal gain MEMBER gain NOTIFY stripChanged)
    Q_PROPERTY(QVariantList volumeKeys READ volumeKeys WRITE setVolumeKeys NOTIFY stripChanged)
    Q_PROPERTY(int fadeIn MEMBER fadeIn NOTIFY stripChanged)
    Q_PROPERTY(int fadeOut MEMBER fadeOut NOTIFY stripChanged)
    Q_PROPERTY(int crossfadeIn MEMBER crossfadeIn NOTIFY stripChanged)
    Q_PROPERTY(int crossfadeOut MEMBER crossfadeOut NOTIFY stripChanged)
  public:
    Strip();
    static double effectiveGain(double localFrame, double clipFrames, double baseGain,
                                const std::vector<std::pair<double, double>>& keys, int fadeIn,
                                int fadeOut, int crossfadeIn, int crossfadeOut);
    QString source() const { return sourceId; }
    void setSource(const QString& id) {
        sourceId = id;
        refresh();
    }
    QVariantList volumeKeys() const { return rawVolumeKeys; }
    void setVolumeKeys(const QVariantList& keys);
    void paint(QPainter*) override;
    void setStudio(aureon::desktop::Studio*);
    aureon::desktop::Studio* studio() const { return editor; }
  signals:
    void stripChanged();

  private:
    void refresh();
    void drawFilm(QPainter*);
    void drawWave(QPainter*);
    double proportion(double x) const;
    aureon::desktop::Studio* editor = nullptr;
    aureon::media::PreviewPtr media;
    bool waveform = false;
    QColor waveColor{"#9AE6D6"};
    qreal fullWidth = 0, scroll = 0, gain = 1.0;
    QString sourceId;
    QVariantList rawVolumeKeys;
    std::vector<std::pair<double, double>> parsedKeys;
    int first = 0, end = 0, available = 0;
    int fadeIn = 0, fadeOut = 0, crossfadeIn = 0, crossfadeOut = 0;
};

// At overview scale a whole shot can occupy a few pixels. Draw the visible range as one surface,
// keeping individual edit controls for the zoom levels where those handles can be used.
class CutOverview : public QQuickPaintedItem {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QVariantList parts MEMBER parts NOTIFY rangesChanged)
    Q_PROPERTY(QString selectedClip MEMBER selectedClip NOTIFY geometryUpdated)
    Q_PROPERTY(QStringList selectedClips MEMBER selectedClips NOTIFY geometryUpdated)
    Q_PROPERTY(qreal frameWidth MEMBER frameWidth NOTIFY geometryUpdated)
    Q_PROPERTY(qreal offset MEMBER offset NOTIFY geometryUpdated)
    Q_PROPERTY(QColor highlight MEMBER highlight NOTIFY geometryUpdated)
    // Geometry and inks of each track, keyed "V0" or "A0". This item starts at rowsTop.
    Q_PROPERTY(QVariantMap rows MEMBER rows NOTIFY geometryUpdated)
    Q_PROPERTY(qreal rowsTop MEMBER rowsTop NOTIFY geometryUpdated)
  public:
    CutOverview();
    void paint(QPainter*) override;
    Q_INVOKABLE QString clipAt(qreal x, qreal y) const;
  signals:
    void rangesChanged();
    void geometryUpdated();

  private:
    struct Range {
        QString id, row;
        int at, frames;
    };
    QRectF bounds(const Range&, const QVariantMap& row) const;
    QColor highlight{"#F4C574"};
    QVariantList parts;
    std::vector<Range> ranges;
    QString selectedClip;
    QStringList selectedClips;
    qreal frameWidth = 1, offset = 0, rowsTop = 0;
    QVariantMap rows;
};
