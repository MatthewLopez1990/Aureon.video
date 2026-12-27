#pragma once
#include "media/Scene.hpp"
#include <QImage>
#include <QJsonObject>

// Graphics designed by a language model that can see the film.
namespace aureon::creative {
enum class GraphicJob {
    One,     // A new graphic at a moment.
    Change,  // Another version of one that exists.
    Polish,  // The designer looks at its own work and corrects it.
    Package, // Everything a whole film needs, in one style.
};
struct FilmMoment {
    double from = 0, to = 0;
    QString shows; // What the clip is called, or what is said.
};
struct GraphicBrief {
    GraphicJob job = GraphicJob::One;
    QString request;
    double film = 0;            // Seconds
    double from = 0, room = 0;  // Where a new graphic goes, and how long it may be. Zero lets it choose.
    double ratio = 16 / 9.;
    QString story;              // What the film is about, if someone wrote it down.
    QList<FilmMoment> clips, words;
    QStringList existing;       // Graphics already on the track.
    QStringList palette;        // Colors to keep, if there are any.
    media::Scene scene = {};    // To change or polish.
    double seconds = 0;         // Its length now.
};
struct DesignedGraphic {
    media::Scene scene;
    double start = 0, seconds = 4;
};
struct GraphicSet {
    QList<DesignedGraphic> graphics;
    QString note;
};
QString graphicMaterial(const GraphicBrief&);
QString graphicInstructions(const GraphicBrief&);
QJsonObject graphicSchema(GraphicJob);
GraphicSet parseGraphics(const QByteArray& reply, const GraphicBrief&);
struct FilmFrame {
    double seconds = 0;
    QImage picture;
};
// Numbered frames of the film, with their time.
QByteArray frameSheet(const QList<FilmFrame>&, int columns);
// The frames with a graphic on top, as the filmmaker would see it.
QList<FilmFrame> shownOver(QList<FilmFrame>, const DesignedGraphic&);
// The moments that show a graphic arriving, resting and leaving.
QList<double> tellingMoments(const DesignedGraphic&);
} // namespace aureon::creative
