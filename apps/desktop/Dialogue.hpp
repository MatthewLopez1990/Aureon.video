#pragma once
#include "core/edit/Speech.hpp"
#include "media/Composition.hpp"
#include <QObject>
#include <QUrl>
#include <QVariantList>

namespace aureon::desktop {
class Studio;
// Quiet stretches between the voices of a cut, ignoring any music under them.
std::vector<Span> pausesIn(const Sequence&, const Speech&, const media::PreviewMap&, double longerThan,
                           double keep, const media::Work&);
// What is said in the current cut. Editing the words edits the film.
class Dialogue final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool supported READ supported CONSTANT)
    Q_PROPERTY(QString language READ language WRITE setLanguage NOTIFY languageChanged)
    Q_PROPERTY(bool needsLanguage READ needsLanguage NOTIFY languageChanged)
    Q_PROPERTY(int unheard READ unheard NOTIFY changed)
    Q_PROPERTY(int wordCount READ wordCount NOTIFY changed)
    Q_PROPERTY(QVariantList lines READ lines NOTIFY changed)
    Q_PROPERTY(int fillers READ fillers NOTIFY changed)
    Q_PROPERTY(int repeats READ repeats NOTIFY changed)
    Q_PROPERTY(QVariantList captionIssues READ captionIssues NOTIFY changed)
    Q_PROPERTY(bool canUndoText READ canUndoText NOTIFY changed)
    Q_PROPERTY(bool canRedoText READ canRedoText NOTIFY changed)
    Q_PROPERTY(bool breakLines READ breakLines WRITE setBreakLines NOTIFY breakLinesChanged)
    Q_PROPERTY(QVariantMap review READ review NOTIFY reviewChanged)
    Q_PROPERTY(QVariantMap pauses READ pauses NOTIFY pausesChanged)
  public:
    explicit Dialogue(Studio& studio);
    bool supported() const;
    QString language() const { return tongue; }
    void setLanguage(const QString& language);
    bool needsLanguage() const { return offerDownload; }
    int unheard() const { return int(waiting); }
    int wordCount() const { return int(words.size()); }
    QVariantList lines() const { return rows; }
    int fillers() const { return int(hesitations.size()); }
    int repeats() const { return int(stumbles.size()); }
    QVariantList captionIssues() const { return hardToRead; }
    bool canUndoText() const { return undoable; }
    bool canRedoText() const { return redoable; }
    bool breakLines() const { return twoLineFiles; }
    void setBreakLines(bool on);
    // Changes waiting for a decision. Nothing in the film or its text changes before applyReview.
    QVariantMap review() const;
    QVariantMap pauses() const;
    const std::vector<Spoken>& spoken() const { return words; }
    // Downloads a missing language model only when the filmmaker asked for that.
    Q_INVOKABLE void transcribe(bool download = false);
    // Replaces corrections and imported subtitles once each sound has been heard again.
    Q_INVOKABLE void listenAgain();
    Q_INVOKABLE void dismissDownload();
    Q_INVOKABLE int wordAt(int frame) const;
    Q_INVOKABLE int frameOf(int index) const;
    Q_INVOKABLE QString phrase(int first, int last) const;
    Q_INVOKABLE void cut(int first, int last);
    Q_INVOKABLE void correct(int index, const QString& text);
    Q_INVOKABLE int endOf(int index) const;
    // Every place these words are said, as the first and last word of each.
    Q_INVOKABLE QVariantList find(const QString& query, bool wholeWords = false) const;
    Q_INVOKABLE QVariantMap sentence(int index) const;
    // Says a phrase differently in the text. Words that stay the same keep their exact time.
    Q_INVOKABLE void rewrite(int first, int last, const QString& text);
    Q_INVOKABLE void reviewReplace(const QString& query, const QString& with);
    Q_INVOKABLE void reviewTidy();
    Q_INVOKABLE void applyReview(const QVariantList& chosen);
    Q_INVOKABLE void discardReview();
    // Text is kept beside the cut, so the film's own Undo never touches it.
    Q_INVOKABLE void undoText();
    Q_INVOKABLE void redoText();
    Q_INVOKABLE void keepOnly(int first, int last);
    Q_INVOKABLE void removeFillers();
    Q_INVOKABLE void findPauses(double longerThan, double keep = .12);
    Q_INVOKABLE void removePauses();
    Q_INVOKABLE void discardPauses();
    Q_INVOKABLE QUrl suggestedCaptions(const QString& extension) const;
    Q_INVOKABLE void saveCaptions(const QUrl& destination);
    Q_INVOKABLE QUrl captionsBeside(const QUrl& movie);
    Q_INVOKABLE void importCaptions(const QUrl& file);
  signals:
    void changed();
    void languageChanged();
    void pausesChanged();
    void breakLinesChanged();
    void reviewChanged();

  private:
    bool writeCaptions(const QString& path);
    void refresh();
    void cutTime(std::vector<Span> spans, const QString& done);
    bool writable() const;
    bool holds(int first, int last) const;
    struct TextEdit {
        Speech before, after;
        std::vector<Id> introduced; // Absent is distinct from a source checked and found silent.
    };
    using History = std::vector<TextEdit>;
    void record(const Speech& before, const Speech& after);
    void keepText(Speech change, const QString& done = {});
    void travel(History& from, History& to, Speech TextEdit::* target);
    bool matches(const Speech& text) const;
    void refreshHistory();
    struct Review {
        bool tidy;
        std::vector<Rewrite> items;
        std::vector<bool> suggested;
    };
    void present(Review next);
    struct Silence {
        Id sequence;
        Revision base;
        std::vector<Span> spans;
    };
    Studio& editor;
    QString tongue;
    std::vector<Spoken> words;
    std::vector<int> hesitations;
    QVariantList rows;
    size_t waiting = 0;
    bool offerDownload = false;
    bool everything = false; // Hear sounds again that already have words.
    std::optional<Silence> silence;
    std::vector<Phrase> stumbles;
    QVariantList hardToRead;
    bool twoLineFiles;
    std::optional<Review> pending;
    QString historyFolder;
    History past, future;
    bool undoable = false, redoable = false;
};
} // namespace aureon::desktop
