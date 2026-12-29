#pragma once
#include "providers/Routes.hpp"
#include <QRegularExpression>

namespace aureon::creative {
// How a shot's words can refer to one asset.
struct NamedAsset {
    const Asset* asset;
    QRegularExpression mention;
    bool approved; // It has a picture that can be sent.
};
QList<NamedAsset> assetNames(const Book& book);
// "Without Alice" and "Alice is offscreen" name someone who must not appear.
bool ruledOut(const QString& text, const QRegularExpressionMatch& mention);
int importance(const Asset& asset); // Characters come first, then places, objects and styles.
QList<const Asset*> byImportance(QList<const Asset*> assets);
QList<const Asset*> namedIn(const QString& text, const Book& book);
// Adds what each asset looks like, shortening the descriptions until they fit in `limit` characters.
QString described(QString text, const QList<const Asset*>& assets, int limit);
bool narrated(const QString& prompt);
bool spoken(const QString& prompt);
bool makesSound(const providers::Request& request);
// The loudness, in LUFS, a new take is set to: a shot without a voice stays under the ones that have one.
double takeLoudness(const providers::Request& request);
// The words a video model receives: the shot, whoever is in it, and what the whole film shares.
QString wordsFor(const providers::Request& request, const Book& book);
} // namespace aureon::creative
