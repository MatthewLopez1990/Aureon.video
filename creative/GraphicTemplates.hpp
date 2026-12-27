#pragma once
#include "media/Scene.hpp"

// Finished animated graphics that need only words. They work without an online service.
namespace aureon::creative {
struct GraphicTemplate {
    QString id, name, group; // Group: Titles, Names, Data or Mood.
    double seconds;
    media::Scene scene; // Elements named t1, t2, … hold the words.
    int wordCount() const;
};
struct GraphicPalette {
    QString id, name;
    QStringList colors; // Dark, text, accent, second accent, soft.
};
const QList<GraphicTemplate>& graphicTemplates();
const QList<GraphicPalette>& graphicPalettes();
// Words go into the slots in order. Slots without words are taken out.
// Without any words the example words stay.
media::Scene filledTemplate(const QString& id, const QStringList& words = {}, const QString& palette = {},
                            bool tall = false);
double templateSeconds(const QString& id);
// The template that fits a wish in plain words.
QString templateFor(const QString& wish);
} // namespace aureon::creative
