// Transcript editing with a stand-in for the speech model, so every run hears the same words.
#include "Voice.hpp"
#include "apps/desktop/Dialogue.hpp"
#include "apps/desktop/Studio.hpp"
#include <QCoreApplication>
#include <QTemporaryDir>
#include <QTest>
using namespace aureon::desktop;
namespace {
void settle(Studio& editor) {
    check(QTest::qWaitFor([&] { return !editor.busy(); }, 15000), "Project operation timed out");
}
void wait(Studio& editor) {
    settle(editor);
    check(editor.error().isEmpty(), editor.error().toStdString());
}
QString line(const Dialogue& words) {
    return words.phrase(0, words.wordCount() - 1);
}
QVariantList rows(std::initializer_list<int> chosen) {
    QVariantList list;
    for (int i : chosen)
        list << i;
    return list;
}
QVariantMap item(const Dialogue& words, int index) {
    return words.review()["items"].toList().value(index).toMap();
}
void subtitles(Studio& editor, const QString& path, const QByteArray& body) {
    write(path, body);
    editor.dialogue()->importCaptions(QUrl::fromLocalFile(path));
    wait(editor);
}
QByteArray contents(const QString& path) {
    QFile file(path);
    check(file.open(QIODevice::ReadOnly), "Read a saved file");
    return file.readAll();
}
// Starts from "Good evening, um, everyone. Let us begin."
void correctText(Studio& editor) {
    auto& words = *editor.dialogue();
    const auto original = line(words);
    const auto revision = editor.revision();
    check(words.find("EVENING um").size() == 1 && words.find("us", true).size() == 1 &&
              words.find("eve").size() == 2 && words.find("eve", true).isEmpty(),
          "Find words in the cut");
    const auto at = words.find("evening um").first().toMap();
    check(at["first"] == 1 && at["last"] == 2 && words.endOf(2) == 36 && words.endOf(99) == 0,
          "A match knows its words");

    words.rewrite(0, 1, "Good early evening,");
    wait(editor);
    check(line(words) == "Good early evening, um, everyone. Let us begin." && words.wordCount() == 7 &&
              words.frameOf(3) == 24 && editor.revision() == revision,
          line(words).toStdString());
    check(words.canUndoText() && !words.canRedoText(), "Text changes can be undone");
    words.undoText();
    wait(editor);
    check(line(words) == original && words.canRedoText(), "Undo the text");
    words.redoText();
    wait(editor);
    check(line(words).startsWith("Good early") && !words.canRedoText(), "Redo the text");
    words.undoText();
    wait(editor);

    words.reviewReplace("e", "x");
    check(words.review().isEmpty(), "Replacing never changes part of a word");
    words.reviewReplace("evening", "night");
    check(words.review()["kind"] == "replace" && item(words, 0)["before"] == "evening," &&
              item(words, 0)["after"] == "night," && item(words, 0)["lead"] == "Good" &&
              item(words, 0)["trail"].toString().startsWith("um,") && line(words) == original,
          "Show every change before making it");
    words.applyReview({});
    words.applyReview(rows({4, -1}));
    wait(editor);
    check(line(words) == original && !words.review().isEmpty(), "Nothing chosen, nothing changed");
    words.applyReview(rows({0, 0}));
    wait(editor);
    check(line(words).startsWith("Good night, um,") && words.review().isEmpty() &&
              editor.revision() == revision,
          "Replace the chosen places");
    words.reviewReplace("night", "day");
    words.correct(0, "Great");
    wait(editor);
    check(words.review().isEmpty(), "A review never outlives the words it was made for");
    words.undoText();
    wait(editor);
    words.undoText();
    wait(editor);
    check(line(words) == original, "Undo one change at a time");
}
void tidyText(Studio& editor, const QString& folder) {
    auto& words = *editor.dialogue();
    const auto original = line(words);
    subtitles(editor, folder + "/tidy.srt",
              "1\n00:00:00,000 --> 00:00:06,000\nWe we saw um the the caf\xC3\xA9 today\n");
    check(words.repeats() == 2 && words.fillers() == 1, "Count false starts apart from fillers");
    check(words.find("CAFE").size() == 1 && words.find("cafe\xCC\x81").size() == 1,
          "Accents do not get in the way of a search");
    words.reviewTidy();
    check(words.review()["kind"] == "tidy" && words.review()["items"].toList().size() == 3 &&
              item(words, 0)["suggested"] == false && item(words, 1)["suggested"] == true &&
              item(words, 1)["before"] == "um",
          "Repeats wait for a decision, fillers are suggested");
    const int length = editor.duration();
    editor.lockLane(true, true);
    wait(editor);
    check(!words.review().isEmpty(), "Locking a track leaves the review open");
    words.applyReview(rows({0, 1}));
    settle(editor);
    check(editor.error().contains("lock", Qt::CaseInsensitive) && editor.duration() == length &&
              !words.review().isEmpty(),
          "A locked track is never cut");
    editor.clearError();
    editor.lockLane(true, false);
    wait(editor);
    words.applyReview(rows({0, 1}));
    wait(editor);
    check(line(words) == "we saw the the caf\u00e9 today" && editor.duration() < length,
          line(words).toStdString());
    editor.undo();
    wait(editor);
    check(editor.duration() == length && words.wordCount() == 8, "One Undo restores what was tidied");

    words.keepOnly(1, 2);
    wait(editor);
    check(line(words) == "we saw" && editor.duration() < length / 4, "Keep one quote from the film");
    editor.undo();
    wait(editor);
    words.reviewTidy();
    words.discardReview();
    check(words.review().isEmpty(), "Leave the words as they are");
    while (line(words) != original && words.canUndoText()) {
        words.undoText();
        wait(editor);
    }
    check(line(words) == original, "An import can be undone");
}
void exportText(Studio& editor, const QString& folder) {
    auto& words = *editor.dialogue();
    subtitles(editor, folder + "/long.srt",
              "1\n00:00:00,000 --> 00:00:02,000\nWe walked along the harbor until the lights came on "
              "again.\n");
    const auto issue = words.captionIssues().value(0).toMap();
    check(words.captionIssues().size() == 1 && issue["first"] == 0 && issue["last"] == 10 &&
              issue["problem"].toString().contains("fast"),
          "Point out a caption that is too fast");
    const auto srt = folder + "/two.srt", vtt = folder + "/one.VTT", text = folder + "/read.txt";
    check(words.breakLines(), "Two even lines are the usual choice");
    words.saveCaptions(QUrl::fromLocalFile(srt));
    check(contents(srt).trimmed().count('\n') == 3, "Long subtitles are saved on two lines");
    words.setBreakLines(false);
    words.saveCaptions(QUrl::fromLocalFile(vtt));
    check(contents(vtt).startsWith("WEBVTT") && contents(vtt).trimmed().count('\n') == 3,
          "One line when asked");
    check(!Dialogue(editor).breakLines(), "The choice is remembered");
    words.setBreakLines(true);
    words.saveCaptions(QUrl::fromLocalFile(text));
    check(contents(text).startsWith("[00:00:00] We walked"), "Save words to read");
    words.undoText();
    wait(editor);
}
} // namespace
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
#ifdef Q_OS_WIN
    return 77;
#endif
    return runTests([&] {
        QTemporaryDir temp;
        const auto voice = temp.filePath("voice.wav"), helper = temp.filePath("listener");
        writeVoice(voice);
        writeListener(helper);
        Paths paths{app.arguments().at(1), temp.path() + "/Films", temp.path() + "/cache",
                    temp.path() + "/local.ini"};
        paths.listener = helper;
        Studio editor(paths);
        auto& words = *editor.dialogue();
        editor.trySample();
        wait(editor);
        const auto base = editor.revision();
        subtitles(editor, temp.filePath("first.vtt"),
                  "WEBVTT\n\n00:00:00.000 --> 00:00:01.000\nFirst import\n");
        check(words.canUndoText() && line(words) == "First import", "The first import can be undone");
        words.undoText();
        wait(editor);
        check(words.canRedoText() && words.wordCount() == 0 && words.unheard() == 1 &&
                  editor.revision() == base,
              "Undo restores a source with no transcript");
        words.redoText();
        wait(editor);
        check(line(words) == "First import" && words.unheard() == 0,
              "Redo restores the new source transcript");
        words.undoText();
        wait(editor);
        editor.reviewImport(QUrl::fromLocalFile(voice), false, 0);
        wait(editor);
        editor.acceptImport(true);
        wait(editor);
        check(words.unheard() == 2 && words.wordCount() == 0, "Two sounds to hear");

        words.transcribe();
        wait(editor);
        check(words.needsLanguage() && words.unheard() == 2,
              "Offer the download instead of starting it");
        words.transcribe(true);
        wait(editor);
        check(!words.needsLanguage() && words.unheard() == 0 &&
                  line(words) == "Good morning, um, everyone. Let us begin.",
              line(words).toStdString());
        check(words.lines().size() == 2 && words.fillers() == 1 && words.wordAt(13) == 1 &&
                  words.wordAt(60) == -1,
              "Lines, fillers and the word at the playhead");

        const auto revision = editor.revision();
        words.correct(1, "evening,");
        wait(editor);
        check(editor.revision() == revision && line(words).startsWith("Good evening,"),
              "Correct a misheard word");

        words.findPauses(.5);
        wait(editor);
        check(words.pauses()["count"] == 1 && std::abs(words.pauses()["seconds"].toDouble() - 1.75) < .1,
              std::to_string(words.pauses()["seconds"].toDouble()));
        const int before = editor.duration();
        words.removePauses();
        wait(editor);
        check(before - editor.duration() == 42 && words.pauses().isEmpty() &&
                  line(words) == "Good evening, um, everyone. Let us begin.",
              std::to_string(before - editor.duration()));

        words.removeFillers();
        wait(editor);
        check(words.fillers() == 0 && line(words) == "Good evening, everyone. Let us begin.",
              "One tap removes the hesitation from picture and sound");
        words.cut(0, 1);
        wait(editor);
        check(line(words) == "everyone. Let us begin.", "Deleting words cuts the film");
        editor.undo();
        wait(editor);
        editor.undo();
        wait(editor);
        editor.undo();
        wait(editor);
        check(editor.duration() == before && line(words).contains("um,"), "Undo restores every word");
        correctText(editor);
        tidyText(editor, temp.path());
        exportText(editor, temp.path());

        const auto srt = temp.filePath("film.srt");
        words.saveCaptions(QUrl::fromLocalFile(srt));
        QFile saved(srt);
        check(saved.open(QIODevice::ReadOnly) && saved.readAll().startsWith("1\n00:00:00,000 --> "),
              "Subtitle file");
        const auto edited = temp.filePath("edited.srt");
        write(edited, "1\n00:00:00,000 --> 00:00:02,000\nBuenos dias\n\n2\n00:10:00,000 --> "
                      "00:10:02,000\nnunca\n");
        words.importCaptions(QUrl::fromLocalFile(edited));
        wait(editor);
        check(line(words) == "Buenos dias", line(words).toStdString());

        words.listenAgain();
        wait(editor);
        check(line(words).startsWith("Good morning, um,"),
              "Hearing it again replaces the imported words");
        words.undoText();
        wait(editor);
        check(line(words) == "Buenos dias", "Hearing it again can be undone");
        words.importCaptions(QUrl::fromLocalFile(edited));
        wait(editor);

        const auto folder = editor.folder();
        editor.closeProject();
        wait(editor);
        check(words.wordCount() == 0 && words.lines().isEmpty(), "A closed film has no words");
        check(!words.canUndoText() && !words.canRedoText(), "A closed film has no text to undo");
        editor.openProject(folder);
        wait(editor);
        check(line(words) == "Buenos dias" && words.unheard() == 0,
              "Transcripts are saved with the film");

        write(helper, "#!/bin/sh\nexit 77\n", true);
        words.importCaptions(QUrl::fromLocalFile(voice));
        check(editor.error().contains("SRT"), editor.error().toStdString());
        editor.clearError();
    });
}
