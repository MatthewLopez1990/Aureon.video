#import <AVFoundation/AVFoundation.h>
#import <Speech/Speech.h>

#include "../Dictation.hpp"
#include <cmath>

using aureon::desktop::SpeechInput;
using aureon::desktop::SpeechUpdate;

// All state and recognition events are delivered on the main queue. The audio tap only
// appends PCM to Apple's on-device request and sends a small level reading to the UI.
@interface AureonSpeechSession : NSObject {
  @public
    SpeechInput::Sink receiver;
}
@property(nonatomic, strong) AVAudioEngine* engine;
@property(nonatomic, strong) SFSpeechRecognizer* recognizer;
@property(nonatomic, strong) SFSpeechAudioBufferRecognitionRequest* request;
@property(nonatomic, strong) SFSpeechRecognitionTask* task;
@property(nonatomic) BOOL tapped;
- (void)authorize;
- (void)startAudio;
- (void)endAudio;
- (void)close;
@end

@implementation AureonSpeechSession
- (void)deliver:(SpeechUpdate)update {
    auto sink = receiver;
    if (sink)
        sink(std::move(update));
}
- (void)authorize {
    __weak AureonSpeechSession* weak = self;
    [AVCaptureDevice requestAccessForMediaType:AVMediaTypeAudio
                             completionHandler:^(BOOL granted) {
                               dispatch_async(dispatch_get_main_queue(), ^{
                                 AureonSpeechSession* session = weak;
                                 if (!session || !session->receiver)
                                     return;
                                 if (!granted) {
                                     [session deliver:{SpeechUpdate::Failure,
                                                       "Allow Aureon.video in System Settings → Privacy "
                                                       "& Security → Microphone, then try again."}];
                                     return;
                                 }
                                 [SFSpeechRecognizer requestAuthorization:^(
                                                         SFSpeechRecognizerAuthorizationStatus status) {
                                   dispatch_async(dispatch_get_main_queue(), ^{
                                     AureonSpeechSession* current = weak;
                                     if (!current || !current->receiver)
                                         return;
                                     if (status == SFSpeechRecognizerAuthorizationStatusAuthorized)
                                         [current startAudio];
                                     else
                                         [current deliver:{SpeechUpdate::Failure,
                                                           "Allow Aureon.video in System Settings → "
                                                           "Privacy & Security → Speech Recognition."}];
                                   });
                                 }];
                               });
                             }];
}
- (void)startAudio {
    self.recognizer = [[SFSpeechRecognizer alloc] init];
    if (!self.recognizer.supportsOnDeviceRecognition || !self.recognizer.isAvailable) {
        [self deliver:{SpeechUpdate::Failure,
                       "On-device speech recognition is unavailable for this Mac or language. Check "
                       "Dictation in System Settings → Keyboard."}];
        return;
    }
    self.request = [[SFSpeechAudioBufferRecognitionRequest alloc] init];
    self.request.requiresOnDeviceRecognition = YES;
    self.request.shouldReportPartialResults = YES;
    self.request.taskHint = SFSpeechRecognitionTaskHintDictation;
    if (@available(macOS 13.0, *))
        self.request.addsPunctuation = YES;
    __weak AureonSpeechSession* weak = self;
    self.engine = [[AVAudioEngine alloc] init];
    @try {
        AVAudioInputNode* node = self.engine.inputNode;
        AVAudioFormat* format = [node outputFormatForBus:0];
        if (format.sampleRate <= 0 || format.channelCount == 0) {
            [self deliver:{SpeechUpdate::Failure,
                           "Connect a microphone and select it in System Settings → Sound → Input."}];
            return;
        }
        SFSpeechAudioBufferRecognitionRequest* request = self.request;
        AVAudioNodeTapBlock tap = ^(AVAudioPCMBuffer* buffer, AVAudioTime*) {
          [request appendAudioPCMBuffer:buffer];
          if (!buffer.floatChannelData || !buffer.frameLength)
              return;
          const auto* samples = buffer.floatChannelData[0];
          double sum = 0;
          for (AVAudioFrameCount i = 0; i < buffer.frameLength; ++i)
              sum += samples[i] * samples[i];
          const double level = std::sqrt(sum / buffer.frameLength) * 8.0;
          dispatch_async(dispatch_get_main_queue(), ^{
            [weak deliver:{SpeechUpdate::Level, {}, level}];
          });
        };
#if __MAC_OS_X_VERSION_MAX_ALLOWED >= 270000
        if (@available(macOS 27.0, *)) {
            NSError* tapError = nil;
            if (![node installTapOnBus:0 bufferSize:2048 format:format error:&tapError block:tap]) {
                [self deliver:{SpeechUpdate::Failure, "Couldn’t open the audio input. Choose a working "
                                                      "microphone in Sound settings."}];
                return;
            }
        }
#endif
#if __MAC_OS_X_VERSION_MIN_REQUIRED < 270000
#if __MAC_OS_X_VERSION_MAX_ALLOWED >= 270000
        else
#endif
        {
            [node installTapOnBus:0 bufferSize:2048 format:format block:tap];
        }
#endif
        self.tapped = YES;
        self.task = [self.recognizer
            recognitionTaskWithRequest:request
                         resultHandler:^(SFSpeechRecognitionResult* result, NSError* error) {
                           dispatch_async(dispatch_get_main_queue(), ^{
                             if (result) {
                                 const auto words =
                                     QString::fromNSString(result.bestTranscription.formattedString);
                                 [weak
                                     deliver:{result.final ? SpeechUpdate::Final : SpeechUpdate::Partial,
                                              words}];
                             }
                             if (error && !result.final)
                                 [weak deliver:{SpeechUpdate::Failure,
                                                "No speech was recognized. Check your input device and "
                                                "on-device Dictation language, then try again."}];
                           });
                         }];
        [self.engine prepare];
        NSError* error = nil;
        if (self.task && [self.engine startAndReturnError:&error]) {
            [self deliver:{SpeechUpdate::Started}];
            return;
        }
    } @catch (NSException*) {
        // Audio hardware can disappear between the format check and tap installation.
    }
    [self deliver:{SpeechUpdate::Failure,
                   "Couldn’t start the microphone. Check Sound → Input in System Settings."}];
}
- (void)endAudio {
    if (self.tapped) {
        self.tapped = NO;
        [self.engine stop];
        [self.engine.inputNode removeTapOnBus:0];
        [self.request endAudio];
    }
}
- (void)close {
    receiver = {};
    [self endAudio];
    [self.task cancel];
    self.task = nil;
    self.request = nil;
    self.engine = nil;
    self.recognizer = nil;
}
@end

namespace aureon::desktop {
namespace {
class MacSpeech final : public SpeechInput {
  public:
    void begin(Sink output) override {
        cancel();
        session = [[AureonSpeechSession alloc] init];
        session->receiver = std::move(output);
        [session authorize];
    }
    void stop() override { [session endAudio]; }
    void cancel() override {
        [session close];
        session = nil;
    }

  private:
    AureonSpeechSession* __strong session = nil;
};
} // namespace
std::unique_ptr<SpeechInput> systemSpeech() {
    return std::make_unique<MacSpeech>();
}
} // namespace aureon::desktop
