#include "Narrators.hpp"
#include "apps/desktop/Dialogue.hpp"
#include "apps/desktop/Film.hpp"
#include "apps/desktop/Studio.hpp"
#include "media/Voice.hpp"
#include <QCoreApplication>
#include <QTemporaryDir>
#include <QTest>

using namespace aureon;
using namespace aureon::desktop;
using namespace aureon::providers;
namespace {
void wait(Studio& editor) {
    check(QTest::qWaitFor([&] { return !editor.busy(); }, 30000), "Project task");
    check(editor.error().isEmpty(), editor.error().toStdString());
}
void recorded(Studio& editor) {
    auto& film = *editor.film();
    check(QTest::qWaitFor([&] { return !editor.busy() && !film.working() && !film.narration()["underway"].toInt(); }, 30000), "Recording finished");
    QTest::qWait(60);
    wait(editor);
}
QVariantList rows(const Film& film) { return film.narration()["lines"].toList(); }
void change(QVariantList& list, int index, const QString& key, const QVariant& value) {
    auto row = list[index].toMap();
    row[key] = value;
    list[index] = row;
}
void needsMac(const QString& movie, const QTemporaryDir& dir) {
    Studio studio({movie, dir.filePath("movies"), dir.filePath("cache"), dir.filePath("prefs.ini"), {}});
    studio.trySample();
    wait(studio);
    studio.film()->readNarration();
    check(studio.error().contains("Mac") && !studio.film()->narration()["supported"].toBool(), "Other computers say what is missing");
}
void oneVoiceForTheFilm(const QString& movie) {
    QTemporaryDir dir;
    if (!media::canLiftVoices())
        return needsMac(movie, dir);
    const Recordings heard(dir.path());
    Studios service;
    service.line = heard.line;
    auto runtime = std::make_shared<Runtime>();
    runtime->vault = std::make_shared<Memory>();
    runtime->wire = [&](const Packet& packet, const media::Work&) { return service.answer(packet); };
    Studio studio({movie, dir.filePath("movies"), dir.filePath("cache"), dir.filePath("prefs.ini"), runtime, heard.ears});
    auto& film = *studio.film();
    studio.trySample();
    wait(studio);
    // Tracks that have nothing to do with the lines may be locked.
    studio.lockLane(true, true);
    wait(studio);
    studio.lockLane(false, true);
    wait(studio);
    QStringList shots;
    for (const auto& [file, at] : {std::pair{heard.harbor, 0}, {heard.dawn, 310}}) {
        studio.reviewImport(QUrl::fromLocalFile(file), false, at);
        wait(studio);
        studio.acceptImport(true);
        wait(studio);
        shots << studio.selectedId();
    }
    film.readNarration();
    wait(studio);
    auto lines = rows(film);
    check(lines.size() == 3 && lines[0].toMap()["text"] == "The harbor sleeps." && lines[2].toMap()["text"] == "Morning will come.", "Every line is found");
    check(lines[0].toMap()["voice"] == 0 && lines[1].toMap()["voice"] == 0 && lines[2].toMap()["voice"] == 1 && lines[2].toMap()["height"] == 1 &&
              film.narration()["voices"] == 2,
          "The narrator and a higher voice are told apart");
    check(film.narration()["ready"].toBool() && !film.narration()["narrated"].toBool(), "Nothing changed yet");

    // Not connected, then over the limit, then ready to go. Nothing is sent before the order.
    const QVariantMap own{{"route", "fal.narrator"}, {"line", 0}};
    check(film.estimateNarration(lines, own)["issue"].toString().contains("Connect fal"), "A voice needs its account");
    film.saveConnection("fal", "Studio", "", "test-key");
    wait(studio);
    film.setOnline(true);
    film.setBudget(.001);
    auto price = film.estimateNarration(lines, own);
    check(price["missing"] == 3 && price["cost"] == (18 + 11 + 18) * 40 && price["issue"].toString().contains("limit") && price["suggestedLimit"].toDouble() > 0,
          "The whole film is priced before anything is sent");
    film.setBudget(1);
    price = film.estimateNarration(lines, own);
    check(price["issue"].toString().isEmpty() && price["account"] == "Studio" && service.asked.isEmpty(), "Ready to record");
    change(lines, 1, "text", "");
    check(film.estimateNarration(lines, own)["issue"].toString().contains("Line 2"), "An empty line is named");

    // The edit turns the first shot down over a noise behind its line.
    const auto volume = [&] {
        studio.selectClip(shots[0]);
        return studio.selectedPart()["volumeKeys"].toList();
    };
    check(volume().isEmpty(), "Even at first");
    for (const auto& [frame, gain] : {std::pair{0, 1.}, {30, 1.}, {33, .05}, {36, .05}, {39, 1.}}) {
        studio.volumeKey(frame, gain);
        wait(studio);
    }
    const auto mixed = volume();
    check(mixed.size() == 5, "A dip hides a noise");

    change(lines, 1, "text", "Boats wait for the tide.");

    // Tracks with lines have to be open before anything is paid for.
    const auto lane = studio.selectedPart()["audioLane"].toInt();
    studio.toggleTrack(true, lane, "lock");
    wait(studio);
    film.recordNarration(lines, own);
    check(studio.error().contains("Unlock") && service.asked.isEmpty(), "A locked line is named before it costs anything");
    studio.clearError();
    studio.toggleTrack(true, lane, "lock");
    wait(studio);

    // One line is refused, so the other two go in and the third keeps its own voice.
    service.refuse = "Morning";
    const auto before = studio.duration();
    film.recordNarration(lines, own);
    recorded(studio);
    check(service.samples.size() == 3 && service.samples[0] == service.samples[1] && service.samples[0].startsWith("RIFF") && service.samples[0].size() < 800000,
          "A small sample of the narrator goes with every line");
    QByteArray sample;
    for (qsizetype i = 44; i + 1 < service.samples[0].size(); i += 2)
        sample += service.samples[0].mid(i, 2).repeated(4);
    check(std::abs(media::pitchOf(sample) - media::pitchOf(heard.low)) < 12, "The sample holds the chosen voice");
    check(service.asked.size() == 2 && service.asked[0]["seed"] == service.asked[1]["seed"], "Every line is read in one session");
    check(film.narration()["narrated"].toBool() && studio.duration() == before && film.takes().isEmpty(), "The new lines are in the film, at their old length");
    check(volume() != mixed && std::ranges::all_of(volume(), [](const QVariant& key) { return key.toMap()["gain"] == 1.; }), "The dip does not swallow the new words");
    film.readNarration();
    wait(studio);
    lines = rows(film);
    check(lines.size() == 3 && !lines[0].toMap()["take"].toString().isEmpty() && lines[2].toMap()["take"].toString().isEmpty() &&
              lines[1].toMap()["text"] == "Boats wait for the tide." && lines[1].toMap()["said"] == "Boats wait.",
          "The list still starts from the original recordings, with the changed text");
    check(lines[0].toMap()["note"].toString().isEmpty() && lines[1].toMap()["note"].toString().contains("something else"), "A line that came out wrong is marked");

    // The rest is recorded on its own, and nothing is paid for twice.
    service.refuse.clear();
    check(film.estimateNarration(lines, own)["missing"] == 1 && film.estimateNarration(lines, own)["ready"] == 2, "Only the missing line costs anything");
    film.recordNarration(lines, own);
    recorded(studio);
    check(service.asked.size() == 3 && service.asked[2]["text"] == "Morning will come." && service.samples.size() == 4 && service.samples[3] == service.samples[0],
          "The missing line follows in the same voice");
    const auto captions = [&] { return studio.dialogue()->phrase(0, studio.dialogue()->wordCount() - 1); };
    check(captions() == "The harbor sleeps. Boats wait for the tide. Morning will come.", "Captions say what the narrator says: " + captions().toStdString());

    const auto folder = studio.folder();
    studio.closeProject();
    wait(studio);
    studio.openProject(folder);
    wait(studio);
    check(film.narration()["narrated"].toBool() && film.narration()["route"] == "fal.narrator", "The new voice survives a restart");
    film.readNarration();
    wait(studio);
    lines = rows(film);
    check(film.estimateNarration(lines, own)["missing"] == 0, "So do the readings");
    change(lines, 0, "again", true);
    check(film.estimateNarration(lines, own)["missing"] == 1, "One line can be read again");
    // The editor goes on editing while a line is being recorded.
    const auto shift = [&](int frames) {
        studio.selectClip(shots[0]);
        studio.nudgeSelected(frames);
        wait(studio);
    };
    shift(600);
    film.recordNarration(lines, own);
    recorded(studio);
    check(service.asked.size() == 4 && service.asked[3]["seed"] != service.asked[0]["seed"], "A new reading is a different one");
    film.readNarration();
    wait(studio);
    const auto moved = rows(film)[1].toMap();
    check(moved["text"] == "The harbor sleeps." && moved["note"].toString().isEmpty() && std::abs(studio.dialogue()->frameOf(3) - moved["first"].toInt()) < 12,
          "The new voice goes where its shot is now");
    shift(-600);

    film.originalVoices();
    wait(studio);
    check(!film.narration()["narrated"].toBool() && studio.duration() == before, "The original voices come back");
    check(volume() == mixed, "With the dips the edit had made");
    check(captions() == "The harbor sleeps. Boats wait. Morning will come.", "And so do their captions");
    studio.undo();
    wait(studio);
    check(film.narration()["narrated"].toBool(), "Undo works on the voice as on any edit");
    // A ready-made voice needs no sample.
    film.readNarration();
    wait(studio);
    lines = rows(film);
    change(lines, 2, "wanted", false);
    film.recordNarration(lines, {{"route", "fal.voices"}, {"name", "George"}});
    recorded(studio);
    check(service.asked.size() == 6 && service.asked[5]["voice"] == "George" && service.samples.size() == 5, "A ready-made voice reads the chosen lines");
    // This Mac reads for nothing, with every connection off.
    film.setOnline(false);
    film.setBudget(0);
    const QVariantMap mac{{"route", "local.voice"}};
    price = film.estimateNarration(lines, mac);
    check(price["issue"].toString().isEmpty() && price["cost"] == 0 && price["missing"] == 2, "The free voice needs no account");
    film.recordNarration(lines, mac);
    recorded(studio);
    check(service.asked.size() == 6 && film.narration()["narrated"].toBool() && film.narration()["route"] == "local.voice", "Nothing leaves the computer");
}
} // namespace
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    return runTests([&] { oneVoiceForTheFilm(app.arguments()[1]); });
}
