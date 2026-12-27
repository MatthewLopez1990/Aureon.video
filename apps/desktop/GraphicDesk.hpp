#pragma once
#include "core/edit/Sequence.hpp"
#include "creative/GraphicDesign.hpp"
#include "media/Engine.hpp"
#include <QObject>
#include <QThreadPool>
#include <QUrl>
#include <QVariantMap>
#include <functional>
#include <optional>

namespace aureon::desktop {
class Studio;
// The graphics above the picture: placing them, changing them, and having them designed.
class GraphicDesk final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList items READ items NOTIFY itemsChanged)
    Q_PROPERTY(int trackCount READ trackCount NOTIFY itemsChanged)
    Q_PROPERTY(int mostTracks READ mostTracks CONSTANT)
    Q_PROPERTY(QString selectedId READ selectedId NOTIFY selectionChanged)
    // The selected graphic with all its parts.
    Q_PROPERTY(QVariantMap selected READ selected NOTIFY selectionChanged)
    // The part being worked on inside the selected graphic, or empty for all of it.
    Q_PROPERTY(QString part READ part WRITE setPart NOTIFY selectionChanged)
    // Titles that older films kept inside clips.
    Q_PROPERTY(bool clipTitles READ clipTitles NOTIFY itemsChanged)
    Q_PROPERTY(QVariantList templates READ templates CONSTANT)
    Q_PROPERTY(QVariantList palettes READ palettes CONSTANT)
    Q_PROPERTY(QVariantMap choices READ choices CONSTANT)
    // Ways to arrive, stay and leave.
    Q_PROPERTY(QVariantList motions READ motions CONSTANT)
    Q_PROPERTY(QStringList favorites READ favorites NOTIFY libraryChanged)
    // The name of the part whose look and movement were copied.
    Q_PROPERTY(QString held READ held NOTIFY heldChanged)
    // What is being designed and where it will appear. Empty when nothing is.
    Q_PROPERTY(QVariantMap designing READ designing NOTIFY designingChanged)
    Q_PROPERTY(QString note READ note NOTIFY designingChanged)
    Q_PROPERTY(bool canDesign READ canDesign NOTIFY designingChanged)
  public:
    explicit GraphicDesk(Studio& studio);
    ~GraphicDesk() override;
    QVariantList items() const;
    int trackCount() const;
    int mostTracks() const { return graphicTracks; }
    QString selectedId() const { return QString::fromStdString(chosen); }
    QVariantMap selected() const;
    QString part() const { return piece; }
    void setPart(const QString& id);
    bool clipTitles() const;
    QVariantList templates() const;
    QVariantList palettes() const;
    QVariantMap choices() const;
    QVariantList motions() const;
    QStringList favorites() const;
    QString held() const { return sample ? sample->name : QString(); }
    QVariantMap designing() const { return work; }
    // What the designer said about its last work, while that work or nothing is selected.
    QString note() const { return chosen.empty() || noted.empty() || chosen == noted ? remark : QString(); }
    bool canDesign() const;

    Q_INVOKABLE void select(const QString& id);
    // Bring the playhead to where a graphic can be seen.
    Q_INVOKABLE void reveal(const QString& id) { show(id.toStdString()); }
    // At the playhead. Words fill the lines of the graphic.
    Q_INVOKABLE void add(const QString& templateId, const QStringList& words = {}, const QString& palette = {});
    Q_INVOKABLE void addPicture(const QUrl& file);
    Q_INVOKABLE void place(const QString& id, int start, int end, int track);
    Q_INVOKABLE void position(const QString& id, double x, double y, double scale);
    Q_INVOKABLE void split(const QString& id, int frame);
    Q_INVOKABLE void duplicate(const QString& id);
    Q_INVOKABLE void remove(const QString& id);
    Q_INVOKABLE void recolor(const QString& id, const QStringList& palette);
    Q_INVOKABLE void moveTitles();

    Q_INVOKABLE void editPart(const QString& id, const QString& part, const QVariantMap& changes);
    Q_INVOKABLE void addPart(const QString& id, const QString& shape);
    Q_INVOKABLE void removePart(const QString& id, const QString& part);
    Q_INVOKABLE void copyPart(const QString& id, const QString& part);
    Q_INVOKABLE void raisePart(const QString& id, const QString& part, int by);
    // Keeps a value at the playhead. Values in between are animated.
    Q_INVOKABLE void addKey(const QString& id, const QString& part, const QString& prop, double value);
    Q_INVOKABLE void removeKeys(const QString& id, const QString& part, const QString& prop);
    // Changes a setting that can be animated: a new keyframe when it has some, a plain value otherwise.
    Q_INVOKABLE void adjust(const QString& id, const QString& part, const QString& prop, double value);

    // Tools. Without a part, they work on the whole graphic.
    Q_INVOKABLE void align(const QString& id, const QString& part, const QString& edge,
                           const QString& beside = {});
    // The left and top edges of what can be seen, in parts of the frame.
    Q_INVOKABLE void placeAt(const QString& id, const QString& part, double left, double top);
    Q_INVOKABLE void mirror(const QString& id, const QString& part);
    Q_INVOKABLE void animate(const QString& id, const QString& part, const QString& motion);
    Q_INVOKABLE void cascade(const QString& id, double gap);
    Q_INVOKABLE void retime(const QString& id, const QString& part, double factor);
    Q_INVOKABLE void hold(const QString& id, const QString& part);
    // What: look or motion.
    Q_INVOKABLE void wear(const QString& id, const QString& part, const QString& what);
    // As long as the clip below it, or the film.
    Q_INVOKABLE void fit(const QString& id, const QString& to);

    // Templates by name or purpose, best first. Groups also include Favorites and Recent.
    Q_INVOKABLE QStringList findTemplates(const QString& wish, const QString& group) const;
    Q_INVOKABLE void favorite(const QString& templateId, bool on);
    Q_INVOKABLE QVariantMap box(const QString& id, const QString& part = {}) const;
    Q_INVOKABLE int snap(int frame, int tolerance, const QString& omit) const;

    // One new graphic at the playhead.
    Q_INVOKABLE void design(const QString& request, bool polish = true);
    // Another version of the selected one.
    Q_INVOKABLE void redesign(const QString& id, const QString& request);
    // Everything the film needs.
    Q_INVOKABLE void designFilm(const QString& request);
    Q_INVOKABLE void stopDesign();
  signals:
    void itemsChanged();
    void selectionChanged();
    void designingChanged();
    void libraryChanged();
    void heldChanged();
    void designed(QStringList ids);

  private:
    static QString text(const Id& id) { return QString::fromStdString(id); }
    using Layers = std::vector<GraphicLayer>;
    // Changes made while the last one is being saved wait for their turn, in order.
    // A new graphic is selected afterwards, and shown when the playhead is somewhere else.
    void change(std::function<void(Layers&)> edit, const Id& focus = {}, bool show = false);
    void changeOne(const QString& id, std::function<void(GraphicLayer&)> edit);
    void changeScene(const QString& id, std::function<void(media::Scene&)> edit);
    void keep(const QString& id, const QString& part, const QString& prop, double value, bool animated);
    void flush();
    void refresh();
    const Layers& layers() const;
    const GraphicLayer* find(const QString& id) const;
    Id insert(Layers&, const media::Scene&, Span, int track = 0) const;
    Span freshSpan(double seconds) const;
    creative::GraphicBrief brief(creative::GraphicJob, const QString& request) const;
    bool mayDesign(const QString& request);
    void order(creative::GraphicBrief, const Id& replaced, bool polish);
    void deliver(const creative::GraphicSet&, const Id& replaced);
    void show(const Id& id);
    void report(const QString& phase);
    Studio& editor;
    Id chosen;
    QString piece;
    std::optional<media::Element> sample;
    struct Pending {
        std::function<void(Layers&)> edit;
        Id focus;
        bool show;
    };
    std::vector<Pending> waiting;
    QVariantMap work;
    QString remark;
    Id noted;
    media::Work task;
    QThreadPool studio; // Designing never holds up the edit.
};
} // namespace aureon::desktop
