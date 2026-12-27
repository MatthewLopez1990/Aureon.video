// The transcript panel, used with the pointer and keyboard on a film that exists only for this test.
#include "Screen.hpp"
#include "Voice.hpp"
#include "apps/desktop/Dialogue.hpp"
#include "apps/desktop/Studio.hpp"
#include "apps/desktop/Window.hpp"
#include <QClipboard>
#include <QQmlApplicationEngine>
#include <QTemporaryDir>
using namespace aureon::desktop;
using namespace ui_test;
namespace {
struct Desk {
    Studio& studio;
    Dialogue& words;
    Screen ui;
    QString folder;
    void idle(const char* reason) {
        waitFor([&] { return !studio.busy(); }, reason);
        check(studio.error().isEmpty(), studio.error().toStdString());
        QTest::qWait(40);
    }
    void press(const char* name) {
        ui.click(name);
        idle(name);
    }
    QString said() const { return words.phrase(0, words.wordCount() - 1); }
    QString text(const char* name) { return ui.get(name)->property("text").toString(); }
    void type(const char* field, const QString& value) {
        ui.click(field);
        QTest::keySequence(ui.window, QKeySequence::SelectAll);
        QTest::keyClick(ui.window, Qt::Key_Backspace);
        for (const auto c : value)
            QTest::keyClick(ui.window, c.toLatin1());
    }
    void openWords() {
        QMetaObject::invokeMethod(ui.window, "openInspector", Q_ARG(QVariant, "Words"));
        QTest::qWait(150);
    }
    void hold(const char* name) {
        QTest::mouseClick(ui.window, Qt::LeftButton, Qt::ShiftModifier, ui.point(name));
        QTest::qWait(30);
    }
    void subtitles(const QByteArray& body) {
        const auto path = folder + "/words.srt";
        write(path, body);
        words.importCaptions(QUrl::fromLocalFile(path));
        idle("Import subtitles");
    }
    // Every visible control must stay inside the window.
    void fits(const std::string& where) {
        const QRectF window(QPointF(), ui.window->size());
        for (auto name :
             {"findWords", "nextMatch", "replaceWords", "reviewReplace", "cutWords", "fixWord",
              "playWords", "keepWords", "copyWords", "undoText", "redoText", "reviewTidy", "applyReview",
              "pickAll", "cancelReview", "findPauses", "pauseLength"})
            if (auto* item = ui.find(name)) {
                const auto box = item->mapRectToScene(item->boundingRect());
                check(window.contains(box) && item->width() + 1 >= item->implicitWidth() * .5,
                      where + ": " + name + " is out of reach");
            }
    }
};

void searching(Desk desk) {
    auto& [studio, words, ui, folder] = desk;
    QTest::keyClick(ui.window, Qt::Key_F, Qt::ControlModifier | Qt::ShiftModifier);
    waitFor([&] { return ui.get("findWords")->hasActiveFocus(); }, "The shortcut opens search");
    desk.type("findWords", "the");
    check(desk.text("matchCount") == "5", desk.text("matchCount").toStdString());
    QTest::keyClick(ui.window, Qt::Key_Return);
    check(desk.text("matchCount") == "1/5" && ui.find("cutWords"), "Return goes to the first match");
    const int first = studio.player()->position();
    ui.click("nextMatch");
    check(desk.text("matchCount") == "2/5" && studio.player()->position() > first,
          "The next match moves the playhead");
    ui.capture("search");
    desk.fits("Search");
    ui.click("previousMatch");
    ui.click("previousMatch");
    check(desk.text("matchCount") == "5/5", "Search goes around");
    ui.get("findWords")->forceActiveFocus();
    QTest::keyClick(ui.window, Qt::Key_Return, Qt::ShiftModifier);
    check(desk.text("matchCount") == "4/5", "Shift and Return go back");
    desk.type("findWords", "zebra");
    check(desk.text("matchCount") == "None" && !ui.find("nextMatch"), "Say when nothing is found");
}
void replacing(Desk desk) {
    auto& [studio, words, ui, folder] = desk;
    const auto before = desk.said();
    const auto length = studio.duration();
    ui.click("replaceWords");
    desk.type("findWords", "harbor");
    desk.type("replaceWith", "port");
    ui.click("reviewReplace");
    check(desk.said() == before && ui.find("reviewList"), "Review before anything changes");
    check(desk.text("applyReview") == "Change 2", desk.text("applyReview").toStdString());
    ui.capture("review-replace");
    desk.fits("Review");
    ui.click("pick0");
    check(desk.text("applyReview") == "Change 1", "Skip one place");
    desk.press("applyReview");
    check(desk.said().contains("harbor") && desk.said().contains("port.") && !ui.find("reviewList") &&
              studio.duration() == length,
          desk.said().toStdString());
    desk.press("undoText");
    check(desk.said() == before, "Undo text restores the words");
    desk.press("redoText");
    check(desk.said().contains("port."), "Redo text");
    desk.press("undoText");
    ui.click("replaceWords");
}
void phrases(Desk desk) {
    auto& [studio, words, ui, folder] = desk;
    desk.type("findWords", "");
    const auto before = desk.said();
    ui.click("word0");
    desk.hold("word2");
    ui.click("fixWord");
    check(desk.text("correctedWord") == words.phrase(0, 2), "Correct a whole phrase");
    ui.get("correctedWord")->setProperty("text", "So then we");
    desk.press("saveWords");
    check(words.phrase(0, 2) == "So then we", desk.said().toStdString());
    desk.press("undoText");
    check(desk.said() == before, "Restore the phrase");

    // Two clicks choose the sentence, and the arrow keys then move between captions.
    QTest::mouseDClick(ui.window, Qt::LeftButton, Qt::NoModifier, ui.point("word3"));
    QTest::qWait(60);
    ui.click("copyWords");
    const auto sentence = words.sentence(3);
    check(QGuiApplication::clipboard()->text() ==
              words.phrase(sentence["first"].toInt(), sentence["last"].toInt()),
          "Copy the chosen sentence");
    ui.capture("phrase");
    studio.selectAllClips();
    ui.click("word1");
    QTest::keySequence(ui.window, QKeySequence::Copy);
    check(QGuiApplication::clipboard()->text() == words.phrase(1, 1) && !studio.canPaste(),
          "The copy key takes the chosen words, not the selected clip");
    desk.fits("Phrase");
    ui.click("word0");
    QTest::keyClick(ui.window, Qt::Key_Down);
    const auto next = words.lines().at(1).toMap()["first"].toInt();
    check(studio.player()->position() == next, "Down goes to the next line");
    QTest::keyClick(ui.window, Qt::Key_Up);
    check(studio.player()->position() == words.frameOf(0), "Up goes back");
    QTest::keyClick(ui.window, Qt::Key_Escape);
    check(!ui.find("cutWords"), "Escape lets go of the words");

    ui.click("word1");
    desk.hold("word2");
    studio.player()->setMuted(true); // Tests must not use the computer's speakers.
    ui.click("playWords");
    check(QTest::qWaitFor([&] { return !studio.player()->playing(); }, 10000),
          "Playing stops by itself, not at " + std::to_string(studio.player()->position()));
    check(studio.player()->position() == words.endOf(2) - 1,
          "Hear only the chosen words: " + std::to_string(studio.player()->position()));

    const auto length = studio.duration();
    ui.click("word1");
    desk.hold("word2");
    desk.press("keepWords");
    check(words.wordCount() == 2 && studio.duration() < length, "Keep only these words");
    studio.undo();
    desk.idle("Undo");
    check(desk.said() == before && studio.duration() == length, "Undo restores the film");
}
void tidying(Desk desk) {
    auto& [studio, words, ui, folder] = desk;
    const auto length = studio.duration();
    ui.click("reviewTidy");
    check(desk.text("applyReview") == "Cut 1", desk.text("applyReview").toStdString());
    ui.capture("review-tidy");
    ui.click("pickAll");
    check(desk.text("applyReview") == "Cut 2", "Choose every stumble");
    desk.press("applyReview");
    check(words.fillers() == 0 && words.repeats() == 0 && studio.duration() < length, "Tidy the film");
    studio.undo();
    desk.idle("Undo the tidy");
    ui.click("reviewTidy");
    ui.click("cancelReview");
    check(studio.duration() == length && ui.find("transcript"), "Cancel returns to the words");
}
void captions(Desk desk) {
    auto& [studio, words, ui, folder] = desk;
    ui.window->resize(1440, 1200); // Tall enough to reach every setting without scrolling.
    ui.click("captionsView");
    QTest::qWait(150);
    check(desk.text("captionIssue").contains("fast"), desk.text("captionIssue").toStdString());
    ui.capture("captions");
    ui.click("breakLines");
    check(!words.breakLines(), "Keep long captions on one line");
    ui.click("breakLines");
    ui.click("showIssue");
    const auto issue = words.captionIssues().first().toMap();
    check(studio.player()->position() == words.frameOf(issue["first"].toInt()) && ui.find("fixWord"),
          "Go from a warning to its words");
}
void small(Desk desk) {
    auto& [studio, words, ui, folder] = desk;
    ui.window->resize(900, 610);
    desk.openWords();
    desk.type("findWords", "harbor");
    ui.click("nextMatch");
    desk.fits("Small window");
    ui.capture("small-search");
    words.reviewReplace("harbor", "port");
    QTest::qWait(80);
    desk.fits("Small review");
    ui.capture("small-review");
    words.discardReview();
}
void exercise(Desk desk) {
    auto& [studio, words, ui, folder] = desk;
    ui.window->resize(1440, 900);
    waitFor([&] { return ui.window->isExposed(); }, "Expose the editor");
    ui.window->requestActivate();
    ui.click("trySample");
    waitFor([&] { return studio.ready() && !studio.busy(); }, "Open the sample", making);
    desk.openWords();
    desk.subtitles("1\n00:00:00,000 --> 00:00:03,000\nWe walked to the harbor.\n\n"
                   "2\n00:00:03,000 --> 00:00:05,000\nUm, the the boats left the harbor.\n\n"
                   "3\n00:00:05,000 --> 00:00:06,000\n"
                   "Everybody remembered the lights along that quiet evening shore.\n");
    ui.capture("transcript");
    desk.fits("Transcript");
    searching(desk);
    replacing(desk);
    phrases(desk);
    tidying(desk);
    captions(desk);
    small(desk);
}
} // namespace
int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    QStandardPaths::setTestModeEnabled(true);
    app.setOrganizationName("AureonTest");
    app.setApplicationName("WordsWindow");
    return runTests([&] {
        QTemporaryDir temp;
        const auto args = app.arguments();
        check(temp.isValid() && QDir().mkpath(args.at(2)), "Test area");
        Studio studio({args.at(1), temp.path() + "/Projects", temp.path() + "/Cache",
                       temp.path() + "/preferences.ini"});
        QQmlApplicationEngine engine;
        auto* window = openWindow(engine, studio);
        check(window, "Load the editor");
        exercise({studio, *studio.dialogue(), {window, args.at(2)}, temp.path()});
    });
}
