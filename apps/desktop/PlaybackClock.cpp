#include "PlaybackClock.hpp"
#include <QMediaDevices>
#include <QThread>
#include <algorithm>
#include <cmath>

namespace aureon::desktop {
PlaybackClock::PlaybackClock() {
    timer.setTimerType(Qt::PreciseTimer);
    timer.setInterval(6);
    connect(&timer, &QTimer::timeout, this, &PlaybackClock::tick);
}

void PlaybackClock::resetSink() {
    if (sink)
        sink->reset();
    sink.reset();
    data.close();
    data.setData(QByteArray());
}
void PlaybackClock::stop() {
    timer.stop();
    resetSink();
    media.reset();
    plan.reset();
}

bool PlaybackClock::startAudio() {
    const auto device = QMediaDevices::defaultAudioOutput();
    QAudioFormat format;
    format.setChannelCount(2);
    format.setSampleRate(sampleRate);
    format.setSampleFormat(QAudioFormat::Int16);
    if (device.isNull() || !device.isFormatSupported(format))
        return false;
    if (media->pcm.size() < plan->audioEnd() * 4)
        return false;
    // The buffer references already-decoded stereo samples. No file reads or locks in the audio path.
    data.setData(
        QByteArray::fromRawData(media->pcm.constData() + start * 4, (plan->audioEnd() - start) * 4));
    if (!data.open(QIODevice::ReadOnly))
        return false;
    sink = std::make_unique<QAudioSink>(device, format);
    sink->setBufferSize(16384);
    // The sink reports Idle after the final buffer as well. Count only starvation during playback.
    connect(sink.get(), &QAudioSink::stateChanged, sink.get(), [this](QtAudio::State state) {
        if (state == QtAudio::IdleState && timer.isActive() && !data.atEnd())
            ++underruns;
    });
    sink->start(&data);
    return sink->state() != QtAudio::StoppedState && sink->error() == QtAudio::NoError;
}

void PlaybackClock::begin(quint64 serial, Plan snapshot, media::PreviewPtr preview, int frame,
                          bool mute, double rate) {
    stop();
    generation = serial;
    plan = std::move(snapshot);
    media = std::move(preview);
    speed = std::abs(rate) < 0.01 ? 1.0 : rate;
    start = plan->source.rate.sampleAt(plan->frames.first + frame);
    last = start;
    previous = -1;
    underruns = 0;
    lastProgress = 0;
    if (std::abs(speed - 1.0) < 0.001 && !mute && plan->source.hasAudio && !startAudio()) {
        resetSink();
        emit silentFallback(generation);
    }
    elapsed.start();
    timer.start();
    tick();
}
void PlaybackClock::tick() {
    const auto now = elapsed.elapsed();
    Sample sample;
    if (sink) {
        sample = start + (sink->processedUSecs() * sampleRate + 500000) / 1000000;
        if (sample > last)
            lastProgress = now;
        if (sink->state() == QtAudio::IdleState && data.atEnd())
            sample = plan->audioEnd();
        if (sink->state() == QtAudio::StoppedState || now - lastProgress > 800) {
            resetSink();
            emit silentFallback(generation);
            start = sample;
            elapsed.restart();
        }
    } else {
        sample = start + Sample(std::llround(double(elapsed.nsecsElapsed()) * double(sampleRate) *
                                             speed / 1000000000.0));
    }
    last = sample;
    const Sample audioBegin = plan->source.rate.sampleAt(plan->frames.first);
    const Sample audioEnd = plan->audioEnd();
    const bool ended = speed < 0 ? (sample <= audioBegin) : (sample >= audioEnd);
    const Sample clamped = std::clamp(sample, audioBegin, audioEnd);
    const int frame =
        ended ? (speed < 0 ? 0 : plan->frames.size() - 1)
              : std::clamp(plan->source.rate.frameAt(clamped) - plan->frames.first, 0,
                           plan->frames.size() - 1);
    if (ended || previous != frame) {
        previous = frame;
        emit advanced(generation, frame, bool(sink), ended, clamped, elapsed.nsecsElapsed() / 1000,
                      underruns);
    }
    if (ended)
        stop();
}

QImage FrameReader::get(int frame) {
    if (auto* cached = recent.object(frame))
        return *cached;
    auto image = current.lock()->frame(frame);
    recent.insert(frame, new QImage(image), int(image.sizeInBytes() / 1024) + 1);
    return image;
}
void FrameReader::decode(quint64 serial, media::PreviewPtr source, int frame, bool prefetch) {
    if (serial != newest)
        return;
    if (current.lock() != source) {
        recent.clear();
        current = source;
    }
    try {
        auto result = get(frame);
        if (serial < oldest)
            return;
        emit ready(serial, frame, result, {});
        if (prefetch && frame + 1 < source->frameCount() && serial == newest)
            get(frame + 1);
    } catch (const std::exception& error) {
        emit ready(serial, frame, {}, QString::fromUtf8(error.what()));
    }
}
} // namespace aureon::desktop
