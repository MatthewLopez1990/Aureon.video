#pragma once
#include "providers/Jobs.hpp"
#include <QSet>

namespace aureon::creative {
struct FilmPlan {
    int seconds = 0;
    QList<int> clips;
    providers::Money images = 0, video = 0;
    QString issue;
    providers::Money total() const { return images < 0 || video < 0 ? -1 : images + video; }
};
FilmPlan planFilm(int seconds, const QString& video, const QString& image, int count,
                  providers::Money limit, providers::Exposure held);
QStringList constraintsFor(const QString& story);
QString continueAction(const QString& action, int part, int parts, bool keepFraming = false);
QString shotCue(const Asset& asset, const providers::Route& model, const QString& direction);
int fitDurationToRoute(int seconds, const providers::Route& video);
QString withoutPictures(const Book&, const QString&, const QString& alias = {});
QList<ShotVersion> bindShots(const QList<ShotVersion>& beats, const Book& book,
                             const providers::Route& video, const QString& story = {},
                             const QSet<int>& directed = {}, bool textOnly = false);
QList<ShotVersion> fitShots(const QList<ShotVersion>& beats, const QList<int>& clips, const Book& book,
                            const providers::Route& video, const QString& story = {});
} // namespace aureon::creative
