#include "Codec.hpp"
#include "MusicEar.hpp"
#import <CoreML/CoreML.h>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>

// DBS-TIGER, run by Core ML on the Mac's own graphics processor.
namespace aureon::media {
namespace {
QString modelFolder() {
    const auto beside = QCoreApplication::applicationDirPath();
    for (const auto& place : {beside + "/../Resources", beside})
        if (const auto path = QDir::cleanPath(place + "/MusicEar.mlmodelc"); QFileInfo::exists(path + "/model.mil"))
            return path;
    return {};
}
void need(NSError* error) {
    ensure(!error, "This Mac could not listen for music: " + QString::fromNSString(error.localizedDescription));
}
class MacEar : public MusicEar {
  public:
    explicit MacEar(const QString& folder) {
        @autoreleasepool {
            NSError* error = nil;
            auto* settings = [MLModelConfiguration new];
            settings.computeUnits = MLComputeUnitsCPUAndGPU;
            model = [MLModel modelWithContentsOfURL:[NSURL fileURLWithPath:folder.toNSString()] configuration:settings error:&error];
            need(error);
        }
    }
    void hear(const Page& sound, Page& music) override {
        @autoreleasepool {
            NSError* error = nil;
            NSArray<NSNumber*>* shape = @[ @1, @2, @(bins), @(frames) ];
            NSArray<NSNumber*>* steps = @[ @(2 * bins * frames), @(bins * frames), @(frames), @1 ];
            auto* in = [[MLMultiArray alloc] initWithDataPointer:const_cast<float*>(sound.data()) shape:shape dataType:MLMultiArrayDataTypeFloat32
                                                         strides:steps deallocator:nil error:&error];
            need(error);
            auto* given = [[MLDictionaryFeatureProvider alloc] initWithDictionary:@{@"spectrum" : in} error:&error];
            need(error);
            id<MLFeatureProvider> made = [model predictionFromFeatures:given error:&error];
            need(error);
            auto* out = [made featureValueForName:@"music"].multiArrayValue;
            ensure(out && out.dataType == MLMultiArrayDataTypeFloat32 && out.count == NSInteger(music.size()), "This Mac could not listen for music.");
            auto* values = music.data();
            [out getBytesWithHandler:^(const void* bytes, NSInteger) {
              // Rows may have room after them.
              const auto* from = static_cast<const float*>(bytes);
              const auto part = out.strides[1].integerValue, row = out.strides[2].integerValue, step = out.strides[3].integerValue;
              for (int p = 0; p < 2; ++p)
                  for (int k = 0; k < bins; ++k)
                      for (int t = 0; t < frames; ++t)
                          values[(size_t(p) * bins + size_t(k)) * frames + size_t(t)] = from[p * part + k * row + t * step];
            }];
        }
    }

  private:
    MLModel* model = nil;
};
} // namespace
bool musicEarInstalled() {
    return !modelFolder().isEmpty();
}
std::unique_ptr<MusicEar> openMusicEar() {
    return std::make_unique<MacEar>(modelFolder());
}
} // namespace aureon::media
