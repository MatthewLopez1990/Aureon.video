#include "Book.hpp"
#include <QRegularExpression>
#include <QSet>
#include <QUuid>
#include <algorithm>
#include <stdexcept>

namespace aureon::creative {
namespace {
void check(bool good, const QString& message) {
    if (!good)
        throw std::invalid_argument(message.toStdString());
}
void length(const QString& text, int limit, const QString& field) {
    check(!text.trimmed().isEmpty() && text.size() <= limit && !text.contains(QChar::Null),
          "Enter " + field + " using up to " + QString::number(limit) + " characters.");
}
template <class List> auto& find(List& list, const QString& id, const char* type) {
    auto found = std::ranges::find_if(list, [&](const auto& obj) { return obj.id == id; });
    if (found == list.end())
        throw std::invalid_argument(std::string("Unknown ") + type + ". Refresh this project.");
    return *found;
}
void validateRevision(const ShotVersion& item) {
    length(item.title, 100, "a shot name");
    length(item.prompt, 3500, "a shot description");
    check(item.seconds > 0 && item.seconds <= 30, "A shot can be 1–30 seconds.");
    check(item.references.size() <= 16, "Use up to 16 references for a single shot.");
    check(item.scene.size() <= 100 && !item.scene.contains(QChar::Null),
          "Keep scene labels under 100 characters.");
}
QString tagFor(QString title) {
    title.remove(QRegularExpression("[^A-Za-z0-9_]"));
    if (title.isEmpty())
        title = "Asset";
    if (title[0].isDigit())
        title.prepend("Asset");
    return title.left(44);
}
// Mentions use plain letters, so names in other alphabets can shorten to the same word.
QString freeTag(const QList<Asset>& assets, const QString& title) {
    const auto base = tagFor(title);
    auto tag = base;
    const auto taken = [&](const Asset& a) { return a.alias.compare(tag, Qt::CaseInsensitive) == 0; };
    for (int n = 2; std::ranges::any_of(assets, taken); ++n) {
        const auto number = QString::number(n);
        tag = base.left(44 - number.size()) + number;
    }
    return tag;
}
// The number of characters in `before` that `after` no longer has around one change.
qsizetype lostText(const QString& before, const QString& after) {
    const auto shorter = std::min(before.size(), after.size());
    qsizetype head = 0, tail = 0;
    while (head < shorter && before[head] == after[head])
        ++head;
    while (tail < shorter - head && before[before.size() - 1 - tail] == after[after.size() - 1 - tail])
        ++tail;
    return before.size() - head - tail;
}
// A project document holds 4 MB. Shots, takes and pictures need most of it.
constexpr qsizetype maxHistoryBytes = 2 * 1024 * 1024, maxVersions = 500;
void validateReferences(const Book& book, const References& refs) {
    for (const auto& ref : refs) {
        const auto& asset = book.asset(ref.asset);
        const auto& version = find(asset.versions, ref.version, "reference version");
        check(version.approved && version.digest == ref.digest && version.view == ref.view,
              "An approved reference could not be verified.");
    }
}
void validateTake(const Book& book, const Take& take) {
    check(!take.operation.isEmpty() && take.index >= 0 && take.index < 10 && take.revision >= 0 &&
              validDigest(take.digest) && (take.poster.isEmpty() || validDigest(take.poster)) &&
              QStringList{"mp4", "mov", "3gp", "3g2", "mts", "m2ts", "ts", "avi", "mxf", "m4v", "webm",
                          "wav", "mp3", "m4a", "flac", "mkv", "ogg", "aac"}
                  .contains(take.suffix),
          "Invalid take record.");
    if (!take.shot.isEmpty()) {
        const auto& card = book.shot(take.shot);
        check(take.revision >= 1 && take.revision <= card.number() && take.base != take.id &&
                  // A model that works from words makes a take without the shot's pictures.
                  (!take.base.isEmpty() || take.references.isEmpty() ||
                   card.history[take.revision - 1].references == take.references),
              "This result does not match its shot revision.");
    }
    validateReferences(book, take.references);
    if (take.shape != Shape{})
        validateShape(take.shape, {take.id.toStdString(), Rate(), take.frames, true, take.sound});
}
} // namespace
const QList<AspectSpec>& aspectRatios() {
    static const QList<AspectSpec> list{
        {"16:9", "Widescreen (16:9)", {1280, 720}, "landscape_16_9", "1280:720", "1280*720"},
        {"21:9", "Cinema (21:9)", {1280, 548}, "custom_21_9", "1584:672", ""},
        {"4:3", "Classic (4:3)", {960, 720}, "landscape_4_3", "1104:832", ""},
        {"1:1", "Square (1:1)", {720, 720}, "square_hd", "960:960", ""},
        {"9:16", "Vertical (9:16)", {720, 1280}, "portrait_16_9", "720:1280", "720*1280"}};
    return list;
}
bool validAspectRatio(const QString& ratio) {
    return std::ranges::any_of(aspectRatios(), [&](const AspectSpec& s) { return s.id == ratio; });
}
QString normalizeAspectRatio(const QString& ratio) {
    if (ratio.isEmpty())
        return "16:9";
    check(validAspectRatio(ratio), "Choose a supported aspect ratio.");
    return ratio;
}
const AspectSpec& aspectSpec(const QString& ratio) {
    const auto normalized = normalizeAspectRatio(ratio);
    auto it = std::ranges::find(aspectRatios(), normalized, &AspectSpec::id);
    return *it;
}
QString fresh() {
    return QString::fromStdString(newId());
}
QStringList viewsFor(const QString& kind) {
    if (kind == "Character")
        return {"Front", "Profile", "Back"};
    if (kind == "Set")
        return {"Wide", "Detail", "Lighting"};
    if (kind == "Prop")
        return {"Main", "Detail"};
    if (kind == "Style")
        return {"Look"};
    throw std::invalid_argument("Choose a supported asset type.");
}
const View* Asset::latest(const QString& name, bool approvedOnly) const {
    for (auto it = versions.crbegin(); it != versions.crend(); ++it)
        if (!it->removed && it->view == name && (it->approved || !approvedOnly))
            return &*it;
    return nullptr;
}
bool Asset::omitted(const QString& view) const {
    return !latest(view, false) &&
           std::ranges::any_of(versions, [&](const View& v) { return v.view == view && v.removed; });
}
bool Book::hasPictures() const {
    return std::ranges::any_of(assets, [](const Asset& asset) {
        return std::ranges::any_of(asset.versions,
                                   [](const View& v) { return v.approved && !v.removed; });
    });
}
void Book::share(SharedDirection direction) {
    direction.look = direction.look.simplified();
    direction.narrator = direction.narrator.simplified();
    auto next = *this;
    next.shared = std::move(direction);
    next.validate();
    *this = std::move(next);
}
void Book::setAspectRatio(const QString& ratio) {
    aspectRatio = normalizeAspectRatio(ratio);
}
void Book::script(const QString& text) {
    check(text.size() <= 30000, "Shorten the script to 30,000 characters or less.");
    drafting = false;
    if (scriptText() != text)
        scripts.append(text);
    trimHistory();
}
void Book::draft(const QString& text) {
    const bool more = drafting && scripts.size() > 1 && lostText(scripts.last(), text) <= 40 &&
                      lostText(scripts.last(), scripts[scripts.size() - 2]) <= 500;
    if (more && text.size() <= 30000)
        scripts.removeLast();
    script(text);
    drafting = true;
}
void Book::trimHistory() {
    qsizetype bytes = 0, kept = 0;
    for (auto it = scripts.crbegin(); it != scripts.crend(); ++it, ++kept)
        if (bytes += it->toUtf8().size(); kept && (bytes > maxHistoryBytes || kept >= maxVersions))
            break;
    scripts.remove(0, scripts.size() - kept);
}
QString Book::addAsset(const QString& kind, const QString& title, const QString& notes) {
    viewsFor(kind);
    length(title, 80, "a reference name");
    check(notes.size() <= 2000, "Keep reference notes under 2,000 characters.");
    for (const auto& a : assets)
        check(a.name.compare(title.trimmed(), Qt::CaseInsensitive) != 0,
              "This reference name is already used. Choose a different name.");
    assets.append(Asset{fresh(), kind, title.trimmed(), freeTag(assets, title), notes, {}});
    return assets.last().id;
}
void Book::describeAsset(const QString& id, const QString& title, const QString& notes) {
    length(title, 80, "a reference name");
    check(notes.size() <= 2000, "Keep reference notes under 2,000 characters.");
    auto& a = find(assets, id, "asset");
    for (const auto& item : assets)
        if (item.id != id)
            check(item.name.compare(title.trimmed(), Qt::CaseInsensitive) != 0,
                  "This reference name is already used. Choose a different name.");
    a.name = title.trimmed();
    a.notes = notes;
    // Mention aliases are stable. No existing shot has to be reparsed after a display-name edit.
}
const Asset& Book::asset(const QString& id) const {
    return find(assets, id, "asset");
}
const View& Book::version(const QString& id) const {
    for (const auto& a : assets)
        for (const auto& v : a.versions)
            if (v.id == id)
                return v;
    throw std::invalid_argument("Unknown view version.");
}
QString Book::offer(const QString& id, const QString& view, const QString& digest,
                    const QString& origin) {
    auto& item = find(assets, id, "asset");
    check(item.views().contains(view) && validDigest(digest), "Invalid reference view or file.");
    const int number = 1 + int(std::ranges::count(item.versions, view, &View::view));
    item.versions.append(View{fresh(), view, digest, origin, number, false});
    return item.versions.last().id;
}
void Book::directView(const QString& id, const QString& view, const QString& details) {
    auto& subject = find(assets, id, "asset");
    check(subject.views().contains(view), "Choose an existing view.");
    const auto text = details.trimmed();
    check(text.size() <= 1000 && !text.contains(QChar::Null),
          "Use up to 1,000 characters for one view.");
    if (text.isEmpty())
        subject.directions.remove(view);
    else
        subject.directions.insert(view, text);
}
void Book::approve(const QString& id) {
    for (auto& a : assets)
        for (auto& v : a.versions)
            if (v.id == id && !v.removed) {
                v.approved = true;
                return;
            }
    throw std::invalid_argument("Choose an existing view before approving it.");
}
void Book::removeView(const QString& id) {
    for (auto& a : assets)
        for (auto& v : a.versions)
            if (v.id == id && !v.removed) {
                // Existing shot revisions, takes and shared files still own their exact pins.
                v.removed = true;
                return;
            }
    throw std::invalid_argument("Choose an existing view to remove.");
}
References Book::resolve(const QString& text) const {
    static const QRegularExpression mention(mentionPattern);
    References result;
    QSet<QString> ids;
    auto matches = mention.globalMatch(text);
    while (matches.hasNext()) {
        auto match = matches.next();
        const auto alias = match.captured(1), wanted = match.captured(2);
        auto found = std::ranges::find_if(
            assets, [&](const Asset& a) { return a.alias.compare(alias, Qt::CaseInsensitive) == 0; });
        check(found != assets.cend(), "Unknown @" + alias + ". Add it in Assets or remove the mention.");
        bool resolved = false;
        for (const auto& view : found->views()) {
            if (!wanted.isEmpty() && wanted.compare(view, Qt::CaseInsensitive) != 0)
                continue;
            const auto* v = found->latest(view);
            if (!v && wanted.isEmpty() &&
                (found->kind != "Character" || found->omitted(view) ||
                 !viewsFor(found->kind).contains(view)))
                continue;
            check(v != nullptr,
                  "Please approve the " + view.toLower() + " view for @" + alias + " in Assets first.");
            resolved = true;
            if (ids.contains(v->id))
                continue;
            result.append(Reference{found->id, v->id, view, v->digest});
            ids.insert(v->id);
        }
        check(resolved, "Choose and approve a matching view for @" + alias + " in Assets.");
    }
    return result;
}
QString Book::saveShot(QString id, const QString& name, const QString& prompt, int seconds,
                       const QString& scene) {
    ShotVersion revision{name.trimmed(), prompt.trimmed(), seconds, resolve(prompt), scene.trimmed()};
    validateRevision(revision);
    if (id.isEmpty()) {
        id = fresh();
        shots.append(Shot{id, {revision}, {}, false});
    } else {
        auto& card = find(shots, id, "shot");
        check(!card.archived, "This shot has been archived.");
        if (card.current() != revision)
            card.history.append(revision);
    }
    return id;
}
const Shot& Book::shot(const QString& id) const {
    return find(shots, id, "shot");
}
const Take& Book::take(const QString& id) const {
    return find(takes, id, "take");
}
void Book::reorder(const QString& id, int delta) {
    auto current = std::ranges::find(shots, id, &Shot::id);
    check(current != shots.end() && (delta == 1 || delta == -1), "Choose a shot to move.");
    auto at = std::distance(shots.begin(), current);
    for (auto next = at + delta; next >= 0 && next < shots.size(); next += delta) {
        if (!shots[next].archived) {
            shots.move(at, next);
            break;
        }
    }
}
void Book::restoreShot(const QString& id, int version) {
    auto& card = find(shots, id, "shot");
    check(!card.archived && version >= 1 && version <= card.history.size(),
          "Choose an earlier shot version.");
    const auto snapshot = card.history.at(version - 1);
    if (snapshot != card.current())
        card.history.append(snapshot);
}
void Book::archive(const QString& id) {
    find(shots, id, "shot").archived = true;
}
bool Book::outdated(const Shot& card) const {
    try {
        return card.current().references != resolve(card.current().prompt);
    } catch (const std::invalid_argument&) {
        return true;
    }
}
bool Book::attach(Take value) {
    for (const auto& old : takes)
        if (old.id == value.id || (old.operation == value.operation && old.index == value.index))
            return false;
    validateTake(*this, value);
    if (!value.shot.isEmpty()) {
        const auto& card = shot(value.shot);
        value.late = card.archived || card.number() != value.revision || outdated(card);
    }
    takes.push_back(std::move(value));
    return true;
}
void Book::choose(const QString& card, const QString& takeId) {
    const auto& candidate = take(takeId);
    check(!candidate.sound && !candidate.removed, "Choose a picture take.");
    auto& target = find(shots, card, "shot");
    check(!target.archived, "Choose an active shot.");
    target.choice = takeId;
}
void Book::shape(const QString& id, const Shape& shape) {
    auto& item = find(takes, id, "take");
    check(!item.sound && !item.removed, "Choose a picture take.");
    item.shape = shape;
    validateTake(*this, item);
}
void Book::removeTake(const QString& id) {
    auto& item = find(takes, id, "take");
    item.removed = true;
    for (auto& card : shots)
        if (card.choice == id)
            card.choice.clear();
}
void Book::addCover(Cover cover) {
    // Older thumbnails leave the list. Their pictures stay in the project folder.
    constexpr qsizetype most = 60;
    covers.append(std::move(cover));
    if (covers.size() > most)
        covers.remove(0, covers.size() - most);
}
void Book::removeCover(const QString& id) {
    covers.removeIf([&](const Cover& cover) { return cover.id == id; });
}
void Book::validate() const {
    check(validAspectRatio(aspectRatio), "Choose a supported aspect ratio.");
    check(shared.look.size() <= 320 && shared.narrator.size() <= 160 && !shared.look.contains('@') &&
              !shared.narrator.contains('@'),
          "Describe the film’s look in up to 320 characters and its narrator in up to 160. Attach "
          "images on the shots themselves.");
    check(assets.size() <= 500 && shots.size() <= 1000 && takes.size() <= 2000 && scripts.size() <= 1000,
          "This project has too many creative records.");
    for (const auto& text : scripts)
        check(text.size() <= 30000, "Invalid script length.");
    QSet<QString> ids, aliases, outputs;
    auto unique = [&](const QString& id) {
        check(!QUuid(id).isNull() && !ids.contains(id), "Invalid or duplicate creative ID.");
        ids.insert(id);
    };
    for (const auto& a : assets) {
        unique(a.id);
        length(a.name, 80, "a reference name");
        check(a.alias == tagFor(a.alias) && !aliases.contains(a.alias.toLower()) &&
                  a.notes.size() <= 2000,
              "Invalid asset alias or notes.");
        aliases.insert(a.alias.toLower());
        auto views = viewsFor(a.kind);
        if (a.kind == "Character")
            views << "Closeup" << "Wide";
        for (auto it = a.directions.cbegin(); it != a.directions.cend(); ++it) {
            check(views.contains(it.key()), "Invalid camera direction.");
            length(it.value(), 1000, "one view's direction");
        }
        QMap<QString, int> numbers;
        for (const auto& v : a.versions) {
            unique(v.id);
            check(views.contains(v.view) && validDigest(v.digest) && v.number == ++numbers[v.view],
                  "Invalid reference version.");
        }
    }
    for (const auto& card : shots) {
        unique(card.id);
        check(!card.history.isEmpty(), "Shot has no revisions.");
        for (const auto& revision : card.history) {
            validateRevision(revision);
            validateReferences(*this, revision.references);
        }
        if (!card.choice.isEmpty())
            take(card.choice);
    }
    for (const auto& cover : covers)
        check(!QUuid(cover.id).isNull() && validDigest(cover.digest) && cover.prompt.size() <= 30000 &&
                  cover.origin.size() <= 200,
              "Invalid thumbnail record.");
    for (const auto& take : takes) {
        unique(take.id);
        validateTake(*this, take);
        const auto key = take.operation + "." + QString::number(take.index);
        check(!outputs.contains(key), "Duplicate job result.");
        outputs.insert(key);
    }
}
} // namespace aureon::creative
