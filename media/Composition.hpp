#pragma once
#include "Engine.hpp"
#include "Sound.hpp"

namespace aureon::media {
struct Timeline {
    QString project;
    Sequence sequence;
    Library files;
    Speech speech = {};
    int shortSide = 0; // Zero keeps the size of the first source.
    QSize canvas() const;
};
using PreviewMap = std::map<Id, PreviewPtr>;
using ImageSource = std::function<QImage(const Clip&, int)>;
using AudioSource = std::function<QByteArray(const Id&)>;
class Compositor {
  public:
    Compositor(Sequence sequence, QSize size, const Speech& speech = {});
    QImage frame(int position, const ImageSource& read) const;

  private:
    struct Layer {
        const Clip* clip;
        const Clip* outgoing; // Still visible underneath while a dissolve plays.
        double amount;
    };
    std::vector<Layer> layersAt(int position) const;
    const Cue* cueAt(int position) const;
    bool untouched(const Layer& layer, int position) const;
    Sequence sequence;
    QSize size;
    std::array<std::vector<int>, videoTracks> lanes;
    std::vector<Cue> cues;
};
void streamMix(const Sequence&, const AudioSource&, const Work&, QIODevice&);
std::string audioSignature(const Sequence& sequence);
QByteArray mixSamples(const Sequence& sequence, const AudioSource& read, const Work& work = {});
PreviewPtr compose(const Timeline&, const PreviewMap&, const Work& work = {},
                   const QByteArray* reusePcm = nullptr);
void decodeSound(Preview& preview, const QString& path, Sample samples);
void renderComposite(const Timeline& timeline, const QString& destination, QStringList outputOptions,
                     const std::map<Id, QString>& originals, const Work&);
} // namespace aureon::media
