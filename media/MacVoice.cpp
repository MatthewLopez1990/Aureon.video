#include "Codec.hpp"
#include "Voice.hpp"
#include <AudioToolbox/AudioToolbox.h>
#include <QtEndian>
#include <algorithm>
#include <array>
#include <cmath>
#include <memory>

// The voice isolation that comes with macOS, run on a recording instead of a microphone.
namespace aureon::media {
namespace {
constexpr UInt32 block = 4096;
AudioComponent isolation() {
    const AudioComponentDescription wanted{kAudioUnitType_Effect, kAudioUnitSubType_AUSoundIsolation,
                                           kAudioUnitManufacturer_Apple, 0, 0};
    return AudioComponentFindNext(nullptr, &wanted);
}
void need(OSStatus status) {
    ensure(status == noErr, QString("macOS could not separate the voice from this sound (%1).").arg(status));
}
struct Reader {
    const QByteArray& pcm;
    Sample position = 0;
};
OSStatus read(void* context, AudioUnitRenderActionFlags*, const AudioTimeStamp*, UInt32, UInt32 count, AudioBufferList* out) {
    auto& from = *static_cast<Reader*>(context);
    const Sample size = from.pcm.size() / 4;
    for (UInt32 c = 0; c < out->mNumberBuffers; ++c) {
        auto* sound = static_cast<float*>(out->mBuffers[c].mData);
        for (UInt32 i = 0; i < count; ++i) {
            const auto pos = from.position + i;
            sound[i] = pos < size ? qFromLittleEndian<qint16>(from.pcm.constData() + pos * 4 + (c % 2) * 2) / 32768.f : 0;
        }
    }
    from.position += count;
    return noErr;
}
struct Release {
    void operator()(AudioUnit unit) const {
        AudioUnitUninitialize(unit);
        AudioComponentInstanceDispose(unit);
    }
};
using Unit = std::unique_ptr<std::remove_pointer_t<AudioUnit>, Release>;
Unit prepare(Reader& reader) {
    const auto kind = isolation();
    ensure(kind, "This Mac cannot separate a voice from other sound.");
    AudioUnit made = nullptr;
    need(AudioComponentInstanceNew(kind, &made));
    Unit unit(made);
    const auto set = [&](AudioUnitPropertyID property, AudioUnitScope scope, const auto& value) {
        need(AudioUnitSetProperty(made, property, scope, 0, &value, sizeof value));
    };
    AudioStreamBasicDescription format{};
    format.mSampleRate = sampleRate;
    format.mFormatID = kAudioFormatLinearPCM;
    format.mFormatFlags = AudioFormatFlags(kAudioFormatFlagsNativeFloatPacked) | AudioFormatFlags(kAudioFormatFlagIsNonInterleaved);
    format.mBytesPerPacket = format.mBytesPerFrame = sizeof(float);
    format.mFramesPerPacket = 1;
    format.mChannelsPerFrame = 2;
    format.mBitsPerChannel = 32;
    set(kAudioUnitProperty_StreamFormat, kAudioUnitScope_Input, format);
    set(kAudioUnitProperty_StreamFormat, kAudioUnitScope_Output, format);
    set(kAudioUnitProperty_MaximumFramesPerSlice, kAudioUnitScope_Global, block);
    set(kAudioUnitProperty_SetRenderCallback, kAudioUnitScope_Input, AURenderCallbackStruct{read, &reader});
    float sound = kAUSoundIsolationSoundType_Voice;
    if (__builtin_available(macOS 15.0, *))
        sound = kAUSoundIsolationSoundType_HighQualityVoice;
    need(AudioUnitSetParameter(made, kAUSoundIsolationParam_SoundToIsolate, kAudioUnitScope_Global, 0, sound, 0));
    need(AudioUnitSetParameter(made, kAUSoundIsolationParam_WetDryMixPercent, kAudioUnitScope_Global, 0, 100, 0));
    need(AudioUnitInitialize(made));
    return unit;
}
} // namespace
bool canLiftVoices() {
    return isolation() != nullptr;
}
QByteArray liftVoice(const QByteArray& pcm, const Work& work) {
    work.check();
    ensure(pcm.size() % 4 == 0, "Choose a clip with stereo sound.");
    if (pcm.isEmpty())
        return {};
    Reader reader{pcm};
    const auto unit = prepare(reader);
    Float64 seconds = 0;
    UInt32 size = sizeof seconds;
    need(AudioUnitGetProperty(unit.get(), kAudioUnitProperty_Latency, kAudioUnitScope_Global, 0, &seconds, &size));
    const auto late = Sample(std::llround(seconds * sampleRate)), count = Sample(pcm.size() / 4);
    QByteArray voice(pcm.size(), Qt::Uninitialized);
    std::array<std::array<float, block>, 2> sound;
    struct {
        AudioBufferList list;
        AudioBuffer second;
    } out;
    AudioTimeStamp now{};
    now.mFlags = kAudioTimeStampSampleTimeValid;
    // The unit answers a little late. Read past the end until the last sample has come out.
    for (Sample position = -late; position < count; position += block) {
        work.check();
        out.list.mNumberBuffers = 2;
        for (size_t c = 0; c < 2; ++c)
            (&out.list.mBuffers[0])[c] = {1, block * UInt32(sizeof(float)), sound[c].data()};
        AudioUnitRenderActionFlags flags = 0;
        need(AudioUnitRender(unit.get(), &flags, &now, 0, block, &out.list));
        now.mSampleTime += block;
        for (Sample i = std::max<Sample>(0, -position); i < block && position + i < count; ++i)
            for (size_t c = 0; c < 2; ++c) {
                const auto* made = static_cast<const float*>((&out.list.mBuffers[0])[c].mData);
                qToLittleEndian(qint16(std::clamp(std::lround(made[i] * 32768), -32768L, 32767L)),
                                voice.data() + (position + i) * 4 + Sample(c) * 2);
            }
        if (work.progress)
            work.progress(int(100 * std::max<Sample>(0, position) / count));
    }
    return voice;
}
} // namespace aureon::media
