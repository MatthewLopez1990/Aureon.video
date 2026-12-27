#include "Dictation.hpp"
#include <QVariant>
#include <algorithm>

namespace aureon::desktop {
#ifndef Q_OS_MACOS
std::unique_ptr<SpeechInput> systemSpeech() {
    return {};
}
#endif
namespace {
bool eligible(QObject* field) {
    return field && field->property("text").isValid() && field->property("enabled").toBool() &&
           field->property("visible").toBool() && !field->property("readOnly").toBool() &&
           !field->property("numeric").toBool() && !field->property("echoMode").toInt() &&
           !(field->property("inputMethodHints").toInt() & (Qt::ImhHiddenText | Qt::ImhSensitiveData));
}
QString spaced(const QString& original, int first, int last, QString words) {
    if (first && original[first - 1].isLetterOrNumber() && words.front().isLetterOrNumber())
        words.prepend(' ');
    if (last < original.size() && original[last].isLetterOrNumber() && !words.back().isSpace())
        words.append(' ');
    return words;
}
} // namespace
Dictation::Dictation(std::unique_ptr<SpeechInput> input, QObject* parent)
    : QObject(parent), capture(std::move(input)) {
    clock.setInterval(250);
    connect(&clock, &QTimer::timeout, this, [this] {
        duration = int(elapsed.elapsed() / 1000);
        emit meterChanged();
        if (duration >= 60)
            stop();
    });
}
Dictation::~Dictation() {
    release();
}
void Dictation::begin(QObject* field) {
    if (!capture || phase != "idle" || !eligible(field))
        return;
    destination = field;
    removed = connect(field, &QObject::destroyed, this, &Dictation::cancel);
    original = field->property("text").toString();
    first = std::clamp(field->property("selectionStart").toInt(), 0, int(original.size()));
    last = std::clamp(field->property("selectionEnd").toInt(), first, int(original.size()));
    phase = "starting";
    const auto token = ++generation;
    emit changed();
    capture->begin([guard = QPointer<Dictation>(this), token](SpeechUpdate update) {
        if (guard && guard->generation == token && guard->target())
            guard->receive(update);
    });
}
void Dictation::receive(const SpeechUpdate& update) {
    switch (update.kind) {
    case SpeechUpdate::Started:
        phase = "listening";
        elapsed.start();
        clock.start();
        break;
    case SpeechUpdate::Level:
        if (phase == "listening") {
            amplitude = std::clamp(update.level, 0., 1.);
            emit meterChanged();
        }
        return;
    case SpeechUpdate::Partial:
        transcript = update.text;
        break;
    case SpeechUpdate::Final:
        return commit(update.text);
    case SpeechUpdate::Failure:
        if (phase == "finishing" && !transcript.isEmpty())
            return commit(transcript);
        return fail(update.text);
    }
    emit changed();
}
void Dictation::stop() {
    if (phase != "listening")
        return;
    clock.stop();
    phase = "finishing";
    emit changed();
    const auto token = generation;
    capture->stop();
    QTimer::singleShot(4500, this, [this, token] {
        if (token == generation && phase == "finishing")
            commit(transcript);
    });
}
void Dictation::commit(QString text) {
    if (!eligible(destination) || destination->property("text").toString() != original)
        return fail("The text changed while you were speaking. Nothing was replaced.");
    text = text.trimmed();
    if (text.isEmpty())
        return fail(
            "No speech detected. Check the microphone selected in System Settings and try again.");
    const auto maximum = destination->property("maximumLength");
    if (maximum.isValid())
        text = text.simplified();
    text = spaced(original, first, last, text);
    if (maximum.isValid() && original.size() + text.size() - (last - first) > maximum.toInt())
        return fail("That phrase is too long for this field. Try a shorter phrase.");
    emit insertText(destination, first, last, text);
    cancel();
}
void Dictation::release() {
    ++generation;
    clock.stop();
    if (capture && phase != "idle")
        capture->cancel();
    amplitude = 0;
    duration = 0;
    emit meterChanged();
}
void Dictation::fail(const QString& reason) {
    release();
    phase = "error";
    transcript = reason;
    emit changed();
}
void Dictation::cancel() {
    if (phase == "idle")
        return;
    release();
    disconnect(removed);
    destination.clear();
    phase = "idle";
    transcript.clear();
    original.clear();
    emit changed();
}
} // namespace aureon::desktop
