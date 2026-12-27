#include "Transport.hpp"
#include "PlaybackClock.hpp"
#include <cmath>

namespace aureon::desktop {
Transport::Transport(QObject* parent)
    : QObject(parent), reader(new FrameReader), clock(new PlaybackClock) {
    reader->moveToThread(&readerThread);
    clock->moveToThread(&clockThread);
    connect(&readerThread, &QThread::finished, reader, &QObject::deleteLater);
    connect(&clockThread, &QThread::finished, clock, &QObject::deleteLater);
    connect(reader, &FrameReader::ready, this, &Transport::showFrame);
    connect(clock, &PlaybackClock::advanced, this, &Transport::tick);
    connect(clock, &PlaybackClock::silentFallback, this, [this](quint64 generation) {
        if (generation == transportGeneration)
            emit warning("No compatible audio output. Playing silently.");
    });
    readerThread.setObjectName("Aureon frame reader");
    clockThread.setObjectName("Aureon transport");
    readerThread.start();
    clockThread.start();
}
Transport::~Transport() {
    leaveFor();
    QMetaObject::invokeMethod(clock, &PlaybackClock::stop, Qt::BlockingQueuedConnection);
    clockThread.quit();
    readerThread.quit();
    clockThread.wait();
    readerThread.wait();
}

QString Transport::timecode() const {
    return plan ? QString::fromStdString(plan->source.rate.timecode(cursor)) : "00:00:00:00";
}
void Transport::setClip(const Plan& snapshot, media::PreviewPtr preview, int position) {
    pause();
    if (preview != source) {
        displayed = -1;
        if (!preview) {
            image = {};
            emit pictureChanged();
        }
    }
    plan = snapshot;
    source = std::move(preview);
    move(position);
}
void Transport::clear() {
    pause();
    leaveFor();
    plan.reset();
    source.reset();
    image = {};
    displayed = -1;
    cursor = 0;
    emit pictureChanged();
    emit moved();
}
// Whatever was asked for before this moment no longer matters.
quint64 Transport::leaveFor() {
    const quint64 next = ++reader->newest;
    reader->oldest = next;
    return next;
}
void Transport::request(int frame) {
    const quint64 generation = running ? ++reader->newest : leaveFor();
    if (frame == displayed)
        return;
    QMetaObject::invokeMethod(reader, [worker = reader, generation, preview = source, frame,
                                         ahead = running && playbackRate > 0] {
        worker->decode(generation, preview, frame, ahead);
    });
}
void Transport::showFrame(quint64 generation, int frame, QImage result, QString error) {
    if (generation < reader->oldest)
        return;
    if (!error.isEmpty()) {
        pause();
        emit warning(error);
        return;
    }
    image = std::move(result);
    displayed = generation == visit ? -1 : frame;
    emit pictureChanged();
}
void Transport::move(int position) {
    cursor = qBound(0, position, plan->frames.size() - 1);
    request(cursor + plan->frames.first);
    emit moved();
}
void Transport::seek(int position) {
    if (!plan)
        return;
    pause();
    move(position);
}
void Transport::step(int frames) {
    seek(int(std::clamp<qint64>(qint64(cursor) + frames, 0, maxFrames)));
}
void Transport::previewFrom(media::PreviewPtr other, int frame) {
    if (!other || !plan)
        return;
    if (other == source)
        return previewSource(frame);
    pause();
    const auto serial = visit = leaveFor();
    displayed = -1;
    QMetaObject::invokeMethod(reader, [worker = reader, serial, other, frame] {
        worker->decode(serial, other, frame, false);
    });
}
void Transport::previewSource(int frame) {
    if (!plan)
        return;
    pause();
    request(qBound(0, frame, plan->source.frames - 1));
}
void Transport::setMuted(bool value) {
    if (value == silent)
        return;
    const auto resume = running;
    const int end = stopFrame;
    pause();
    silent = value;
    emit stateChanged();
    if (resume)
        play(end);
}
void Transport::playRange(int first, int end) {
    if (!plan || first < 0 || end <= first || end > plan->frames.size())
        return;
    seek(first);
    play(end);
}
void Transport::toggle() {
    if (running) {
        pause();
    } else {
        playbackRate = 1.0;
        play();
    }
}
void Transport::shuttle(int direction) {
    if (!plan)
        return;
    if (direction == 0) {
        pause();
        return;
    }
    if (direction > 0) {
        if (!running || playbackRate < 0)
            playbackRate = 1.0;
        else if (playbackRate < 1.5)
            playbackRate = 2.0;
        else
            playbackRate = 4.0;
        play();
        return;
    }
    if (cursor == 0 && (!running || playbackRate <= 0)) {
        pause();
        return;
    }
    if (!running || playbackRate > 0)
        playbackRate = -1.0;
    else if (playbackRate > -1.5)
        playbackRate = -2.0;
    else
        playbackRate = -4.0;
    play();
}
void Transport::play(int end) {
    if (!plan)
        return;
    if (end < 0 && playbackRate > 0 && cursor == plan->frames.size() - 1)
        move(0);
    stopFrame = end;
    running = true;
    const double speed = playbackRate;
    if (std::abs(speed - 1.0) >= 0.001)
        audioClock = false;
    const auto gen = ++transportGeneration;
    auto snapshot = *plan;
    // Bound the audio buffer as well as the picture clock. This keeps the next word out of
    // an audition even when the main window is too busy to process every frame notification.
    if (end >= 0)
        snapshot.frames.end = snapshot.frames.first + end;
    QMetaObject::invokeMethod(
        clock, [worker = clock, gen, snapshot, preview = source, at = cursor, mute = silent, speed] {
            worker->begin(gen, snapshot, preview, at, mute, speed);
        });
    emit stateChanged();
}
void Transport::pause() {
    if (!running && playbackRate == 1.0)
        return;
    ++transportGeneration;
    running = false;
    stopFrame = -1;
    audioClock = false;
    playbackRate = 1.0;
    QMetaObject::invokeMethod(clock, &PlaybackClock::stop);
    emit stateChanged();
}
void Transport::tick(quint64 gen, int position, bool audio, bool ended, qint64 sample, qint64 elapsedUs,
                     int underruns) {
    if (gen != transportGeneration || !running)
        return;
    emit clockObserved(position, sample, elapsedUs, underruns, audio, ended);
    if (gen != transportGeneration)
        return;
    if (position != cursor || ended)
        move(position);
    // A listener may already have paused, sought or restarted playback in response to moved().
    if (gen != transportGeneration)
        return;
    if (ended || audioClock != audio) {
        const bool finishedRange = ended && playingRange();
        running = !ended;
        audioClock = audio && !ended;
        if (ended) {
            stopFrame = -1;
            playbackRate = 1.0;
        }
        emit stateChanged();
        if (finishedRange && gen == transportGeneration)
            emit rangeFinished();
    }
}
} // namespace aureon::desktop
