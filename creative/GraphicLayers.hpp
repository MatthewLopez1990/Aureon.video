#pragma once
#include "core/edit/Graphics.hpp"
#include "media/Scene.hpp"

// Between a designed graphic and its place on the graphics track.
namespace aureon::creative {
// Put a scene on the first free track. The layer still needs a name; the edit gives it one.
GraphicLayer placedScene(const media::Scene&, Span, const std::vector<GraphicLayer>& others, int track = 0);
// Any graphic as a scene, so text, shapes and logos from older films can be edited like new ones.
// ratio is the width of the frame over its height.
media::Scene sceneFrom(const GraphicLayer&, double fps, double ratio);
// The same graphic, stored as a scene.
GraphicLayer asScene(GraphicLayer, double fps, double ratio);
// What a graphic is called in lists: its words, or its name.
QString graphicTitle(const GraphicLayer&);
// The part of the frame a graphic covers once it has arrived, from 0 to 1. Naming an element asks for
// that part of the graphic alone.
QRectF graphicBox(const GraphicLayer&, double fps, double ratio, const QString& element = {});
bool hasClipGraphics(const Sequence&);
// Titles and logos that were part of clips move to the graphics track, at the same moments.
Edits liftGraphics(const Sequence&, double ratio);

// ---- Tools for a graphic made by hand. Without a part, they work on the whole graphic.
// Moves by parts of the frame. Everything keyframed moves along.
void shiftGraphic(GraphicLayer&, double fps, double ratio, const QString& part, QPointF by);
// Against an edge or on a center line: left, center, right, top, middle or bottom. The frame keeps a
// title-safe margin. Another part has none.
void alignGraphic(GraphicLayer&, double fps, double ratio, const QString& part, const QString& edge,
                  const QString& beside = {});
// To the other side of the frame. Words and pictures still read forwards.
void mirrorGraphic(GraphicLayer&, double fps, double ratio, const QString& part);
// A way to arrive, stay and leave. Words and shapes each have their own version of it.
struct GraphicMotion {
    QString id, name, hint;
    media::Moves words, shapes;
    double leaving; // Seconds
    media::Loop loop;
};
const QList<GraphicMotion>& graphicMotions();
// Parts keep the moment they arrive.
void applyMotion(media::Scene&, const QString& part, const QString& motion);
// Parts arrive one after another, the one at the back first. What fills the frame is there from the
// start.
void cascadeParts(media::Scene&, double ratio, double gap);
// Everything takes this many times as long.
void retimeParts(media::Scene&, const QString& part, double factor);
// Paint and, between words, type. Never the words, their place or their movement.
void copyLook(const media::Element& from, media::Element& to);

// A logo in the corner, for a stretch of the film.
media::Scene logoScene(const std::string& png, double ratio);
} // namespace aureon::creative
