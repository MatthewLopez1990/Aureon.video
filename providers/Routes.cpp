#include "Routes.hpp"
#include "FalCatalog.hpp"
#include "creative/MotionRecipe.hpp"
#include "media/Codec.hpp"
#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <algorithm>
#include <iterator>

namespace aureon::providers {
const QList<VideoService>& videoServices() {
    static const QList<VideoService> list{
        {Service::Fal, "fal", "fal", "https://queue.fal.run", "https://fal.ai/dashboard/keys",
         "Choose your account, then create a key for running models. Copy the whole key, including the "
         "colon if shown.",
         true, 1},
        {Service::Runway, "runway", "Runway", "https://api.dev.runwayml.com", "https://dev.runway.com/",
         "Open or create a developer project. Under API Keys, create a key named Aureon and copy it "
         "while it’s visible.",
         false, 5},
        {Service::Replicate, "replicate", "Replicate", "https://api.replicate.com",
         "https://replicate.com/account/api-tokens",
         "In API tokens, create a token named Aureon. Copy the token without the word Bearer.", true, 2},
        {Service::Grok, "grok", "Grok", "https://api.grok.com", "https://console.x.ai/",
         "Choose the team you want to bill. In API Keys, create an inference key for video and copy it. "
         "Keep management keys private.",
         false, 2},
        {Service::Luma, "luma", "Luma", "https://api.lumalabs.ai",
         "https://lumalabs.ai/dream-machine/api/keys",
         "In Dream Machine’s API settings, create a key with access to Ray 2. Copy the key. Check API "
         "credits before generating.",
         false, 3},
        {Service::WaveSpeed, "wavespeed", "WaveSpeed", "https://api.wavespeed.ai",
         "https://wavespeed.ai/accesskey",
         "Choose the right organization. Open API Keys, choose Generate and copy the new key.", false,
         2},
        {Service::Higgsfield,
         "higgs",
         "Higgsfield broker",
         {},
         {},
         "Ask your administrator for your private server address and an Aureon access token. The "
         "Higgsfield key pair stays on that server.",
         true,
         1}};
    return list;
}
const VideoService* videoService(Service service) {
    const auto& list = videoServices();
    auto it = std::ranges::find(list, service, &VideoService::service);
    return it == list.end() ? nullptr : &*it;
}
// Artificial Analysis v2.1 snapshot, 2026-12-21. See docs/PROVIDERS.md.
// Match exact routes. A start frame, a text prompt and subject references are different tasks.
// Keep display data out of generation terms and saved approval digests.
int falElo(const QString& endpoint) {
    static const QHash<QString, int> scores{
        {"fal-ai/kling-video/v3/pro/text-to-video", 1000},
        {"fal-ai/kling-video/v3/pro/image-to-video", 1000},
        {"fal-ai/ltx-2.3/text-to-video/fast", 827},
        {"fal-ai/ltx-2.3/image-to-video/fast", 827},
        {"meta/muse-video-2/text-to-video", 1260},
        {"meta/muse-video-2/image-to-video", 1185},
        {"kling/v4/text-to-video", 1142},
        {"kling/v4/image-to-video", 1136},
        {"fal-ai/veo3.1", 961},
        {"fal-ai/veo3.1/image-to-video", 950},
        {"fal-ai/veo3.1/fast", 950},
        {"fal-ai/veo3.1/fast/image-to-video", 928},
        {"fal-ai/veo3.1/lite", 949},
        {"fal-ai/veo3.1/lite/image-to-video", 933},
        {"lightricks/ltx-2.5/text-to-video/fast", 933},
        {"lightricks/ltx-2.5/image-to-video/fast", 913},
        {"lightricks/ltx-2.5/text-to-video/pro", 931},
        {"lightricks/ltx-2.5/image-to-video/pro", 914},
        {"pixverse/v7/text-to-video", 1208},
        {"pixverse/v7/image-to-video", 1187},
        {"fal-ai/pixverse/v6/text-to-video", 972},
        {"fal-ai/pixverse/v6/image-to-video", 928},
        {"pixverse/v6/max/text-to-video", 1042},
        {"pixverse/v6/max/image-to-video", 1049},
        {"alibaba/happy-wan/text-to-video", 1197},
        {"alibaba/happy-wan/image-to-video", 1186},
        {"xai/grok-imagine-video/v1.5/text-to-video", 1048},
        {"xai/grok-imagine-video/v1.5/image-to-video", 1042},
        {"xai/grok-imagine-video/v1.5/lite/text-to-video", 986},
        {"xai/grok-imagine-video/v1.5/lite/image-to-video", 991},
        {"fal-ai/flux/schnell", 743},
        {"fal-ai/flux/dev", 812},
        {"fal-ai/flux-2", 1000},
        {"fal-ai/flux-2-pro", 1001},
        {"fal-ai/flux-2-max", 1019},
        {"fal-ai/flux-2/klein/9b", 929},
        {"fal-ai/flux-2/klein/4b", 835},
        {"fal-ai/nano-banana", 986},
        {"fal-ai/nano-banana-pro", 1117},
        {"fal-ai/nano-banana-2", 1145},
        {"google/nano-banana-2.1", 1171},
        {"google/nano-banana-3", 1213},
        {"meta/muse-image-2", 1185},
        {"meta/muse-image/text-to-image", 1127},
        {"kling/v4/text-to-image", 1177},
        {"bytedance/seedream/v5.5/text-to-image", 1135},
        {"bytedance/seedream/v5/pro/text-to-image", 1103},
        {"bytedance/seedream/v5/lite/text-to-image", 1016},
        {"fal-ai/bytedance/seedream/v4.5/text-to-image", 1031},
        {"fal-ai/z-image/turbo", 935},
    };
    return scores.value(endpoint);
}
int modelElo(const Route& r) {
    if (r.service == Service::Fal)
        return falElo(r.endpoint);
    static const QHash<QString, int> scores{{"runway.veo", 961},      {"runway.veo-start", 950},
                                            {"runway.veo-fast", 950}, {"runway.veo-fast-start", 928},
                                            {"grok.imagine15", 1048}, {"grok.lite", 986},
                                            {"higgs.pix", 972}};
    return scores.value(r.id);
}
QString baseTake(const Request& q) {
    return QJsonDocument::fromJson(q.model.toUtf8()).object()["take"].toString();
}
const QList<Route>& catalog() {
    static const QStringList allRatios{"16:9", "21:9", "4:3", "1:1", "9:16"};
    static const QStringList klingRatios{"16:9", "9:16", "1:1"};
    static const QStringList wanRatios{"16:9", "9:16", "1:1", "4:3"};
    static const QStringList dualRatios{"16:9", "9:16"};
    static const QStringList wideOnly{"16:9"};
    const auto still = [](QString id, QString name, QString endpoint, Money price, QString unit,
                          QString format) {
        return Route{id, name, endpoint, Service::Fal, Task::Image, 0, 0, 0, 0, price, unit, format,
                     1, -1, 3500, {}, ReferenceMode::None, allRatios, "2026-12-21"};
    };
    const auto video = [](QString id, QString name, QString endpoint, bool start, int minimum,
                          int maximum, Money price, QString format, int step = 1, Money audio = -1) {
        return Route{start ? id + "-start" : id, start ? name + " • Start image" : name, endpoint,
                     Service::Fal, Task::Motion, start, start, minimum, maximum, price, "second", format,
                     step, audio, 3500, {}, start ? ReferenceMode::StartFrame : ReferenceMode::None,
                     id.startsWith("fal.veo") ? dualRatios : allRatios, "2026-12-21"};
    };
    static const QList<Route> list = {
        {"local.story", "Storyboard", "storyboard-v1", Service::Local, Task::Motion, 0, 16, 1, 30, 0,
         "take", "720p • animated reference board", 1, -1, 3500, {}, ReferenceMode::References,
         allRatios},
        {"local.canvas", "Motion Studio", "motion-recipe-v1", Service::Local, Task::Motion, 0, 6, 1, 30, 0,
         "take", "720p • procedural scenes and titles", 1, -1, 3500, {}, ReferenceMode::References,
         allRatios},
        {"local.motion", "Before the Rain", "deck-v1", Service::Local, Task::Motion, 0, 0, 1, 30, 0,
         "take", "720p • sample shot", 1, -1, 3500, {}, ReferenceMode::None, wideOnly},
        {"local.sound", "Sound studio", "synth-v1", Service::Local, Task::Sound, 0, 0, 1, 120, 0, "cue",
         "48 kHz • stereo WAV"},
        {"local.study", "Sample references", "study-v1", Service::Local, Task::Image, 0, 0, 0, 0, 0,
         "image", "720 × 720 • sample", 1, -1, 3500, {}, ReferenceMode::None, allRatios},
#ifdef Q_OS_MACOS
        {"local.playground", "Apple Image Playground", "ImagePlaygroundViewController-v1",
         Service::Local, Task::Image, 0, 1, 0, 0, 0, "image", "Image selected in the system window", 1,
         -1, 3500, {}, ReferenceMode::References, allRatios},
#endif
        {"fal.kling", "Kling 3 Standard", "fal-ai/kling-video/v3/standard/text-to-video", Service::Fal,
         Task::Motion, 0, 0, 3, 15, 84000, "second", "Standard", 1, 42000, 3500, {},
         ReferenceMode::None, klingRatios},
        {"fal.animate", "Kling 3 • Start image", "fal-ai/kling-video/v3/standard/image-to-video",
         Service::Fal, Task::Motion, 1, 1, 3, 15, 84000, "second", "From first frame • standard", 1,
         42000, 3500, {}, ReferenceMode::StartFrame, klingRatios},
        {"fal.ltx", "LTX 2.3 Fast", "fal-ai/ltx-2.3/text-to-video/fast", Service::Fal, Task::Motion, 0,
         0, 6, 20, 60000, "second", "1080p • 25 fps", 2, 0, 3500, {}, ReferenceMode::None, dualRatios},
        {"fal.kling-pro", "Kling 3 Pro", "fal-ai/kling-video/v3/pro/text-to-video", Service::Fal,
         Task::Motion, 0, 0, 3, 15, 112000, "second", "Pro", 1, 56000, 3500, {}, ReferenceMode::None,
         klingRatios},
        {"fal.kling-pro-start", "Kling 3 Pro • Start image", "fal-ai/kling-video/v3/pro/image-to-video",
         Service::Fal, Task::Motion, 1, 1, 3, 15, 112000, "second", "From first frame • Pro", 1, 56000,
         3500, {}, ReferenceMode::StartFrame, klingRatios},
        {"fal.ltx-start", "LTX 2.3 Fast • Start image", "fal-ai/ltx-2.3/image-to-video/fast",
         Service::Fal, Task::Motion, 1, 1, 6, 20, 60000, "second", "1080p • 25 fps • first frame", 2, 0,
         3500, {}, ReferenceMode::StartFrame, dualRatios},
        {"fal.wan3", "Wan 3.0 Draft", "alibaba/wan-3.0/text-to-video", Service::Fal, Task::Motion, 0, 0,
         2, 30, 50000, "second", "480p", 1, 0, 3500, {}, ReferenceMode::None, wanRatios},
        {"fal.wan3-start", "Wan 3.0 Draft • Start image", "alibaba/wan-3.0/image-to-video", Service::Fal,
         Task::Motion, 1, 1, 2, 30, 50000, "second", "480p • first frame", 1, 0, 3500, {},
         ReferenceMode::StartFrame, wanRatios},
        {"fal.wan", "Wan 2.7", "fal-ai/wan/v2.7/text-to-video", Service::Fal, Task::Motion, 0, 0, 2, 15,
         100000, "second", "720p", 1, -1, 3500, {}, ReferenceMode::None, wanRatios},
        {"fal.wan-start", "Wan 2.7 • Start image", "fal-ai/wan/v2.7/image-to-video", Service::Fal,
         Task::Motion, 1, 1, 2, 15, 100000, "second", "720p • first frame", 1, -1, 3500, {},
         ReferenceMode::StartFrame, wanRatios},
        {"fal.wan-reference", "Wan 2.7 • References", "fal-ai/wan/v2.7/reference-to-video", Service::Fal,
         Task::Motion, 1, 4, 2, 10, 100000, "second", "720p • 1–4 references", 1, -1, 3500, {},
         ReferenceMode::References, wanRatios},
        {"fal.wan-reference-hd", "Wan 2.7 • HD references", "fal-ai/wan/v2.7/reference-to-video",
         Service::Fal, Task::Motion, 1, 4, 2, 10, 100000, "second", "1080p • 1–4 references", 1, -1,
         3500, {}, ReferenceMode::References, wanRatios, "2026-12-21"},
        {"fal.kling4-reference", "Kling 4 • References", "kling/v4/reference-to-video", Service::Fal,
         Task::Motion, 1, 10, 3, 30, 235000, "second", "1080p • 1–10 indexed images", 1, -1,
         3500, {}, ReferenceMode::References, allRatios, "2026-12-21"},
        video("fal.muse2", "Muse Video 2", "meta/muse-video-2/text-to-video", false, 4, 30, 80000,
              "720p • native sound"),
        video("fal.muse2", "Muse Video 2", "meta/muse-video-2/image-to-video", true, 4, 30, 80000,
              "720p • native sound"),
        video("fal.kling4", "Kling 4", "kling/v4/text-to-video", false, 3, 30, 235000, "1080p • SDR"),
        video("fal.kling4", "Kling 4", "kling/v4/image-to-video", true, 3, 30, 235000,
              "1080p • SDR • frame ratio"),
        video("fal.veo", "Veo 3.1", "fal-ai/veo3.1", false, 4, 8, 200000, "720p", 2, 200000),
        video("fal.veo", "Veo 3.1", "fal-ai/veo3.1/image-to-video", true, 4, 8, 200000, "720p", 2,
              200000),
        video("fal.veo-fast", "Veo 3.1 Fast", "fal-ai/veo3.1/fast", false, 4, 8, 100000, "720p", 2,
              50000),
        video("fal.veo-fast", "Veo 3.1 Fast", "fal-ai/veo3.1/fast/image-to-video", true, 4, 8, 100000,
              "720p", 2, 50000),
        video("fal.veo-lite", "Veo 3.1 Lite", "fal-ai/veo3.1/lite", false, 4, 8, 30000, "720p", 2,
              20000),
        video("fal.veo-lite", "Veo 3.1 Lite", "fal-ai/veo3.1/lite/image-to-video", true, 4, 8, 30000,
              "720p", 2, 20000),
        {"fal.flux", "FLUX Schnell", "fal-ai/flux/schnell", Service::Fal, Task::Image, 0, 0, 0, 0, 3000,
         "megapixel", "PNG • matches film or square", 1, -1, 3500, {}, ReferenceMode::None, allRatios},
        still("fal.flux-dev", "FLUX Dev", "fal-ai/flux/dev", 25000, "megapixel",
              "PNG • matches film or square"),
        still("fal.flux2", "FLUX.2 Dev", "fal-ai/flux-2", 12000, "megapixel",
              "PNG • matches film or square"),
        still("fal.flux2-pro", "FLUX.2 Pro", "fal-ai/flux-2-pro", 30000, "image", "PNG • up to 1 MP"),
        still("fal.flux2-max", "FLUX.2 Max", "fal-ai/flux-2-max", 70000, "image", "PNG • up to 1 MP"),
        still("fal.nano", "Nano Banana", "fal-ai/nano-banana", 39800, "image",
              "PNG • matches film or square"),
        still("fal.nano-pro", "Nano Banana Pro", "fal-ai/nano-banana-pro", 150000, "image", "PNG • 1K"),
        still("fal.nano2", "Nano Banana 2", "fal-ai/nano-banana-2", 80000, "image", "PNG • 1K"),
        still("fal.nano21", "Nano Banana 2.1", "google/nano-banana-2.1", -1, "request",
              "PNG • 1K • token pricing"),
        still("fal.nano3", "Nano Banana 3", "google/nano-banana-3", -1, "request",
              "PNG • 1K • token pricing"),
        {"fal.sfx", "ElevenLabs Sound Effects v3", "elevenlabs/sound-effects/v3", Service::Fal,
         Task::Sound, 0, 0, 1, 30, 2000, "second", "MP3 • 44.1 kHz", 1, -1, 450},
        {"higgs.pix", "PixVerse V6", "pixverse/v6/text-to-video", Service::Higgsfield, Task::Motion, 0,
         0, 1, 15, -1, "request", "720p", 1, 0, 3500, {}, ReferenceMode::None, allRatios},
        {"higgs.animate", "PixVerse V6 • Start and end", "pixverse/v6/image-to-video",
         Service::Higgsfield, Task::Motion, 1, 2, 1, 15, -1, "request",
         "720p • first and optional last frame", 1, 0, 3500, {}, ReferenceMode::StartFrame, klingRatios},
        {"higgs.wan", "Wan 2.7", "wan/v2.7/text-to-video", Service::Higgsfield, Task::Motion, 0, 0, 2,
         15, -1, "request", "720p", 1, -1, 3500, {}, ReferenceMode::None, allRatios},
        {"higgs.reference", "Wan 2.7 • References", "wan/v2.7/reference-to-video", Service::Higgsfield,
         Task::Motion, 1, 5, 2, 10, -1, "request", "720p • 1–5 references", 1, -1, 3500, {},
         ReferenceMode::References, wanRatios},
        {"higgs.soul", "Soul 2 Standard", "higgsfield-ai/soul/v2/standard", Service::Higgsfield,
         Task::Image, 0, 0, 0, 0, -1, "request", "Default image size", 1, -1, 3500, {},
         ReferenceMode::None, allRatios},
        {"runway.gen45", "Gen-4.5", "v1/text_to_video", Service::Runway, Task::Motion, 0, 0, 2, 10,
         120000, "second", "720p", 1, -1, 1000, "gen4.5", ReferenceMode::None, allRatios},
        {"runway.animate", "Gen-4.5 • Start image", "v1/image_to_video", Service::Runway, Task::Motion,
         1, 1, 2, 10, 120000, "second", "720p • first frame", 1, -1, 1000, "gen4.5",
         ReferenceMode::StartFrame, allRatios},
        {"runway.turbo", "Gen-4 Turbo • Start image", "v1/image_to_video", Service::Runway, Task::Motion,
         1, 1, 2, 10, 50000, "second", "720p • first frame", 1, -1, 1000, "gen4_turbo",
         ReferenceMode::StartFrame, allRatios},
        {"runway.veo", "Veo 3.1", "v1/text_to_video", Service::Runway, Task::Motion, 0, 0, 4, 8, 200000,
         "second", "720p", 2, 200000, 1000, "veo3.1", ReferenceMode::None, dualRatios},
        {"runway.veo-start", "Veo 3.1 • Start image", "v1/image_to_video", Service::Runway, Task::Motion,
         1, 1, 4, 8, 200000, "second", "720p • first frame", 2, 200000, 1000, "veo3.1",
         ReferenceMode::StartFrame, dualRatios},
        {"runway.veo-fast", "Veo 3.1 Fast", "v1/text_to_video", Service::Runway, Task::Motion, 0, 0, 4,
         8, 100000, "second", "720p", 2, 50000, 1000, "veo3.1_fast", ReferenceMode::None, dualRatios},
        {"runway.veo-fast-start", "Veo 3.1 Fast • Start image", "v1/image_to_video", Service::Runway,
         Task::Motion, 1, 1, 4, 8, 100000, "second", "720p • first frame", 2, 50000, 1000,
         "veo3.1_fast", ReferenceMode::StartFrame, dualRatios},
        {"runway.h3", "MiniMax H3 Max Draft", "v1/text_to_video", Service::Runway, Task::Motion, 0, 0, 5,
         15, 50000, "second", "480p • model framing", 1, -1, 3500, "h3_max", ReferenceMode::None,
         wideOnly},
        {"runway.h3-start", "MiniMax H3 Max Draft • Start image", "v1/image_to_video", Service::Runway,
         Task::Motion, 1, 1, 5, 15, 50000, "second", "480p • first frame", 1, -1, 3500, "h3_max",
         ReferenceMode::StartFrame, wideOnly},
        {"replicate.seedance", "Seedance 1 Lite", "v1/models/bytedance/seedance-1-lite/predictions",
         Service::Replicate, Task::Motion, 0, 0, 5, 10, 36000, "second", "720p", 5, -1, 3500, {},
         ReferenceMode::None, allRatios},
        {"replicate.seedance-start", "Seedance 1 Lite • Start image",
         "v1/models/bytedance/seedance-1-lite/predictions", Service::Replicate, Task::Motion, 1, 1, 5,
         10, 36000, "second", "720p • first frame", 5, -1, 3500, {}, ReferenceMode::StartFrame,
         allRatios},
        {"replicate.seedance-reference", "Seedance 1 Lite • References",
         "v1/models/bytedance/seedance-1-lite/predictions", Service::Replicate, Task::Motion, 1, 4, 5,
         10, 36000, "second", "720p • 1–4 references", 5, -1, 3500, {}, ReferenceMode::References,
         allRatios},
        {"replicate.fast", "Seedance 1 Pro Fast", "v1/models/bytedance/seedance-1-pro-fast/predictions",
         Service::Replicate, Task::Motion, 0, 0, 2, 12, 25000, "second", "720p", 1, -1, 3500, {},
         ReferenceMode::None, allRatios},
        {"replicate.fast-start", "Seedance 1 Pro Fast • Start image",
         "v1/models/bytedance/seedance-1-pro-fast/predictions", Service::Replicate, Task::Motion, 1, 1,
         2, 12, 25000, "second", "720p • first frame", 1, -1, 3500, {}, ReferenceMode::StartFrame,
         allRatios},
        {"replicate.pro", "Seedance 1 Pro", "v1/models/bytedance/seedance-1-pro/predictions",
         Service::Replicate, Task::Motion, 0, 0, 2, 12, 150000, "second", "1080p", 1, -1, 3500, {},
         ReferenceMode::None, allRatios},
        {"replicate.pro-start", "Seedance 1 Pro • Start image",
         "v1/models/bytedance/seedance-1-pro/predictions", Service::Replicate, Task::Motion, 1, 1, 2, 12,
         150000, "second", "1080p • first frame", 1, -1, 3500, {}, ReferenceMode::StartFrame,
         allRatios},
        {"luma.ray", "Ray 2", "dream-machine/v1/generations/video", Service::Luma, Task::Motion, 0, 0, 5,
         9, -1, "request", "720p", 4, -1, 3500, {}, ReferenceMode::None, allRatios},
        {"luma.flash", "Ray 2 Flash", "dream-machine/v1/generations/video", Service::Luma, Task::Motion,
         0, 0, 5, 9, -1, "request", "720p", 4, -1, 3500, {}, ReferenceMode::None, allRatios},
        {"grok.imagine", "Imagine Video", "v1/videos/generations", Service::Grok, Task::Motion, 0, 0, 1,
         15, 70000, "second", "720p", 1, -1, 3500, "grok-imagine-video", ReferenceMode::None, wanRatios},
        {"grok.lite", "Imagine Video 1.5 Lite", "v1/videos/generations", Service::Grok, Task::Motion, 0,
         0, 1, 15, 30000, "second", "720p", 1, 0, 3500, "grok-imagine-video-1.5-lite",
         ReferenceMode::None, wanRatios},
        {"grok.imagine15", "Imagine Video 1.5", "v1/videos/generations", Service::Grok, Task::Motion, 0,
         0, 1, 15, 140000, "second", "720p", 1, 0, 3500, "grok-imagine-video-1.5",
         ReferenceMode::None, wanRatios},
        {"wavespeed.wan", "Wan 2.2", "api/v3/wavespeed-ai/wan-2.2/t2v-720p", Service::WaveSpeed,
         Task::Motion, 0, 0, 5, 8, 60000, "second", "720p", 3, -1, 3500, {}, ReferenceMode::None,
         dualRatios},
        {"chatgpt.image", "Images via Codex", "Codex • image generation", Service::ChatGPT, Task::Image,
         0, 1, 0, 0, 0, "plan", "One image • model chosen by Codex", 1, -1, 3500, {},
         ReferenceMode::References, allRatios},
        {"ollama.text", "Local language model", "api/chat", Service::Ollama, Task::Text, 0, 0, 0, 0, 0,
         "request", "Local Ollama • structured text", 1, -1, 30000}};
    return list;
}
const QList<Route>& continuationCatalog() {
    static const QStringList allRatios{"16:9", "21:9", "4:3", "1:1", "9:16"};
    static const QList<Route> list = {
        {"fal.muse2-continue", "Muse Video 2 • Continue video", "meta/muse-video-2/continue-video",
         Service::Fal, Task::Motion, 0, 0, 4, 30, 80000, "second",
         "720p • native sound • continues clip", 1, -1, 3500, {}, ReferenceMode::VideoContinue,
         allRatios, "2026-12-23"}};
    return list;
}
const QList<Route>& editCatalog() {
    const auto edit = [](QString id, QString name, QString endpoint, int minimum, int maximum,
                         Money price, QString format, int prompt) {
        return Route{id, name, endpoint, Service::Fal, Task::Motion, 0, 0, minimum, maximum, price,
                     "second", format, 1, -1, prompt, {}, ReferenceMode::VideoEdit,
                     {"16:9", "21:9", "4:3", "1:1", "9:16"}, "2026-12-23"};
    };
    // Providers bill the shot that is sent as well as the one returned. These prices include both.
    static const QList<Route> list = {
        edit("fal.kling4-edit", "Kling 4 Edit", "kling/v4/video-to-video/edit", 3, 30, 188000,
             "720p • keeps the shot, changes what you ask", 3500),
        edit("fal.kling4-edit-hd", "Kling 4 Edit • 1080p", "kling/v4/video-to-video/edit", 3, 30, 282000,
             "1080p • keeps the shot, changes what you ask", 3500),
        edit("fal.grok-edit", "Grok Imagine Edit", "xai/grok-imagine-video/edit-video", 1, 8, 80000,
             "720p • up to 8 seconds • softer detail", 3500)};
    return list;
}
const QList<Route>& coverCatalog() {
    const auto redraw = [](QString id, QString name, QString endpoint, Money price, QString format) {
        return Route{id, name, endpoint, Service::Fal, Task::Image, 1, 1, 0, 0, price, "image", format,
                     1, -1, 3500, {}, ReferenceMode::References,
                     {"16:9", "21:9", "4:3", "1:1", "9:16"}, "2026-12-23"};
    };
    static const QList<Route> list = {
        redraw("fal.nano2-edit", "Nano Banana 2", "fal-ai/nano-banana-2/edit", 80000, "PNG • 1K"),
        redraw("fal.nano-pro-edit", "Nano Banana Pro", "fal-ai/nano-banana-pro/edit", 150000, "PNG • 1K"),
        redraw("fal.nano-edit", "Nano Banana", "fal-ai/nano-banana/edit", 39800, "PNG • about 1 MP")};
    return list;
}
const QList<Route>& voiceCatalog() {
    const auto voice = [](QString id, QString name, QString endpoint, Service service, Money price, QString format) {
        return Route{id, name, endpoint, service, Task::Voice, 0, 0, 0, 0, price, "character", format,
                     1, -1, 1000, {}, ReferenceMode::None, {}, service == Service::Local ? "" : "2026-12-30"};
    };
    static const QList<Route> list = {
        voice("fal.narrator", "Chatterbox HD", "resemble-ai/chatterboxhd/text-to-speech", Service::Fal, 40, "48 kHz • from a voice sample"),
        voice("fal.voices", "ElevenLabs v4", "elevenlabs/tts/eleven-v4", Service::Fal, 80, "MP3 • 44.1 kHz"),
        voice("local.voice", "This Mac’s voice", "say-v1", Service::Local, 0, "Rehearsal voice")};
    return list;
}
const QList<ReadyVoice>& readyVoices() {
    static const QList<ReadyVoice> list{{"Brian", "deep, American"},  {"George", "warm, British"},  {"Daniel", "steady, British"},
                                        {"Bill", "older, American"},  {"Rachel", "calm, American"}, {"Matilda", "friendly, American"},
                                        {"Alice", "clear, British"},  {"Lily", "soft, British"},    {"River", "relaxed, American"}};
    return list;
}
bool saysLines(const QString& id) {
    return std::ranges::any_of(voiceCatalog(), [&](const Route& r) { return r.id == id; });
}
const QList<Route>& scoreCatalog() {
    static const QList<Route> list = {
        {"fal.score", "Eleven Music 2.5", "elevenlabs/music/v2.5", Service::Fal, Task::Score, 0, 0, 3, 600, 600000, "minute", "MP3 • 48 kHz",
         1, -1, 700, {}, ReferenceMode::None, {}, "2026-12-30"}};
    return list;
}
bool playsScores(const QString& id) {
    return std::ranges::any_of(scoreCatalog(), [&](const Route& r) { return r.id == id; });
}
bool forFilm(const QString& id) {
    return saysLines(id) || playsScores(id);
}
namespace {
// The parts have to be playable, and together as long as the film.
bool playable(const QJsonArray& chunks, int seconds) {
    qint64 total = 0;
    for (const auto value : chunks) {
        const auto chunk = value.toObject();
        const int length = chunk["duration_ms"].toInt();
        if (length < 3000 || length > 120000 || chunk["text"].toString().isEmpty() || chunk["positive_styles"].toArray().isEmpty())
            return false;
        total += length;
    }
    return !chunks.isEmpty() && chunks.size() <= 30 && total <= seconds * 1000LL && total > (seconds - 1) * 1000LL;
}
const Route* findRoute(const QString& id) {
    for (const auto* list : {&catalog(), &continuationCatalog(), &editCatalog(), &coverCatalog(), &voiceCatalog(), &scoreCatalog()})
        if (const auto it = std::ranges::find(*list, id, &Route::id); it != list->end())
            return &*it;
    return nullptr;
}
} // namespace
bool offered(const QString& id) {
    return liveFalRoute(id) || findRoute(id);
}
const Route& route(const QString& id) {
    if (const auto* live = liveFalRoute(id))
        return *live;
    const auto* known = findRoute(id);
    media::ensure(known, "This model is unavailable. Choose a supported connection.");
    return *known;
}
QString serviceName(Service service) {
    if (const auto* provider = videoService(service))
        return provider->name;
    if (service == Service::ChatGPT)
        return "ChatGPT";
    if (service == Service::Local)
        return "On this device";
    if (service == Service::Ollama)
        return "Ollama";
    throw std::invalid_argument("Unknown service.");
}
bool validDuration(const Route& r, int seconds) {
    return seconds >= r.minSeconds && seconds <= r.maxSeconds &&
           (seconds - r.minSeconds) % r.durationStep() == 0;
}
QString explain(const Request& q) {
    const auto& r = route(q.route);
    const auto count = q.references.size();
    if (count < r.minRefs)
        return "Add an approved image. Mention a view such as @Noah.front.";
    if (count > r.maxRefs)
        return r.maxRefs == 0
                   ? "This model accepts no images. Choose a reference model or remove the mentions."
                   : QString("This model takes up to %1 images. You selected %2. Choose fewer views or "
                             "a different model.")
                         .arg(r.maxRefs)
                         .arg(count);
    if (!validDuration(r, q.seconds)) {
        if (r.durationStep() > 1) {
            QStringList allowed;
            for (int i = r.minSeconds; i <= r.maxSeconds; i += r.durationStep())
                allowed << QString::number(i);
            const auto last = allowed.takeLast();
            return QString("Choose %1 or %2 seconds for %3.").arg(allowed.join(", "), last, r.name);
        }
        return QString("Choose a length from %1 to %2 seconds.").arg(r.minSeconds).arg(r.maxSeconds);
    }
    if (q.nativeAudio && !r.audioToggle())
        return "This model does not offer an audio switch.";
    const int maxLength = r.promptLimit();
    if (q.prompt.trimmed().isEmpty() || q.prompt.size() > maxLength)
        return QString(r.task == Task::Voice ? "Keep each line between 1 and %1 characters." : "Enter a description up to %1 characters.").arg(maxLength);
    if (q.seed < 0 || q.revision < 0 || q.title.size() > 180)
        return "Invalid generation settings.";
    if (q.route == "local.canvas") {
        try {
            if (q.model.isEmpty())
                creative::directMotion(q.prompt, int(count));
            else
                creative::readMotion(q.model.toUtf8(), int(count));
        } catch (const std::exception& e) {
            return QString::fromUtf8(e.what());
        }
    }
    if (r.remote() && (q.account.isEmpty() || !creative::validDigest(q.binding)))
        return "Connect an account in Connections first.";
    if (liveFalRoute(q.route)) {
        const auto fields = QJsonDocument::fromJson(q.model.toUtf8()).object();
        if (const auto error = falInputIssue(fields); !error.isEmpty())
            return error;
        if (liveFalId(r.endpoint, r.task, fields) != r.id)
            return "Review the image inputs in the fal catalog.";
    }
    if (r.referenceMode == ReferenceMode::VideoContinue) {
        const auto meta = QJsonDocument::fromJson(q.model.toUtf8()).object();
        const int inputSeconds = meta["inputSeconds"].toInt(0);
        if (!creative::validDigest(meta["video"].toString()) || inputSeconds < 4 || inputSeconds > 30)
            return "Continue video needs a clip at least 4 seconds long.";
    }
    if (r.referenceMode == ReferenceMode::VideoEdit &&
        !creative::validDigest(
            QJsonDocument::fromJson(q.model.toUtf8()).object()["video"].toString()))
        return "Prepare the shot again before editing it.";
    if (r.task == Task::Voice && r.remote()) {
        const auto voice = QJsonDocument::fromJson(q.model.toUtf8()).object()["voice"].toString();
        if (q.route == "fal.narrator" ? !creative::validDigest(voice) : std::ranges::find(readyVoices(), voice, &ReadyVoice::name) == readyVoices().end())
            return "Choose the narrator’s voice again.";
    }
    if (r.task == Task::Score && !playable(QJsonDocument::fromJson(q.model.toUtf8()).object()["plan"].toObject()["chunks"].toArray(), q.seconds))
        return "Describe the score again. The film may have changed.";
    if (r.service == Service::Ollama && q.model.trimmed().isEmpty())
        return "Enter the name of an installed local model.";
    if (!q.aspectRatio.isEmpty() && !creative::validAspectRatio(q.aspectRatio))
        return "Choose a supported aspect ratio.";
    if (r.task == Task::Motion && !r.aspectRatios.contains(q.effectiveAspectRatio()))
        return QString("%1 supports %2. Change the aspect ratio or pick another model.")
            .arg(r.name, r.aspectRatios.join(", "));
    return {};
}
Money quote(const Request& request) {
    const auto& r = route(request.route);
    if (r.unitCost < 0)
        return -1;
    if (r.unit == "megapixel")
        // Reserve whole decimal megapixels, conservatively rounding the 1024-square output up.
        return ((1024LL * 1024 + 999999) / 1000000) * r.unitCost;
    if (r.unit == "minute")
        return (request.seconds + 59) / 60 * r.unitCost;
    if (r.unit == "character")
        return request.prompt.size() * r.unitCost;
    if (r.unit == "second") {
        if (r.referenceMode == ReferenceMode::VideoContinue) {
            const auto meta = QJsonDocument::fromJson(request.model.toUtf8()).object();
            const int inputSeconds = std::clamp(meta["inputSeconds"].toInt(0), 0, 30);
            return (inputSeconds + request.seconds) * r.unitCost;
        }
        return request.seconds *
               (r.unitCost + (request.nativeAudio && r.audioToggle() ? r.audioExtra : 0));
    }
    return r.unitCost;
}
QString amount(Money value) {
    if (value < 0)
        return "Price unknown";
    if (!value)
        return "Free";
    // Format the exact stored microdollars. Retain every significant digit below one cent.
    auto fraction = QString::number(value % 1000000).rightJustified(6, u'0');
    while (fraction.size() > 2 && fraction.endsWith(u'0'))
        fraction.chop(1);
    return "$" + QString::number(value / 1000000) + "." + fraction;
}
QJsonObject description(const Request& q) {
    QJsonObject obj{{"route", q.route},
                    {"account", q.account},
                    {"binding", q.binding},
                    {"prompt", q.prompt},
                    {"title", q.title},
                    {"shot", q.shot},
                    {"asset", q.asset},
                    {"view", q.view},
                    {"style", q.style},
                    {"model", q.model},
                    {"revision", q.revision},
                    {"seconds", q.seconds},
                    {"seed", q.seed},
                    {"nativeAudio", q.nativeAudio},
                    {"refs", creative::pins(q.references)}};
    if (!q.aspectRatio.isEmpty() && q.aspectRatio != "16:9")
        obj.insert("aspectRatio", q.aspectRatio);
    return obj;
}
Request parseRequest(const QJsonObject& obj, bool historical) {
    Request q{obj["route"].toString(),
              obj["account"].toString(),
              obj["binding"].toString(),
              obj["prompt"].toString(),
              obj["title"].toString(),
              obj["shot"].toString(),
              obj["asset"].toString(),
              obj["view"].toString(),
              obj["style"].toString(),
              obj["model"].toString(),
              obj["revision"].toInt(),
              obj["seconds"].toInt(),
              obj["seed"].toInt(),
              obj["nativeAudio"].toBool(),
              creative::readPins(obj["refs"].toArray()),
              obj["aspectRatio"].toString()};
    media::ensure(obj == description(q), "Invalid generation request fields.");
    if (historical) {
        media::ensure(q.prompt.size() <= 30000 && q.title.size() <= 180 && q.seconds >= 0 &&
                          q.seconds <= 600 && !q.route.isEmpty() && q.route.size() <= 280 &&
                          q.account.size() <= 100 && q.revision >= 0 && q.seed >= 0,
                      "Invalid saved request.");
    } else {
        const auto issue = explain(q);
        media::ensure(issue.isEmpty(), issue);
    }
    return q;
}
QJsonObject termsFor(const Request& q) {
    const auto& r = route(q.route);
    return {{"provider", serviceName(r.service)},
            {"remote", r.remote()},
            {"model", r.name},
            {"endpoint", r.endpoint},
            {"adapter", 1},
            {"unit", r.unit},
            {"format", r.format},
            {"currency", "USD"},
            {"asOf", !r.priceDate.isEmpty() ? r.priceDate
                     : r.api()              ? "2026-12-19"
                                            : ""}};
}
QString approvalDigest(const Request& q, const QJsonObject& terms, Money estimate) {
    QJsonObject record{
        {"request", description(q)}, {"terms", terms}, {"estimate", estimate}, {"quantity", 1}};
    return QCryptographicHash::hash(QJsonDocument(record).toJson(QJsonDocument::Compact),
                                    QCryptographicHash::Sha256)
        .toHex();
}
QString digest(const Request& q) {
    return approvalDigest(q, termsFor(q), quote(q));
}
QString legacyDigest(const Request& q, Money estimate) {
    const auto& r = route(q.route);
    auto obj = description(q);
    obj["endpoint"] = r.endpoint;
    obj["adapter"] = 1;
    obj["estimate"] = estimate;
    obj["quantity"] = 1;
    return QCryptographicHash::hash(QJsonDocument(obj).toJson(QJsonDocument::Compact),
                                    QCryptographicHash::Sha256)
        .toHex();
}
Request motion(const creative::Shot& card, const QString& id, int seed, const QString& aspectRatio) {
    Request q;
    q.route = id;
    q.prompt = card.current().prompt;
    q.title = card.current().title;
    q.shot = card.id;
    q.revision = card.number();
    q.seconds = card.current().seconds;
    q.references = card.current().references;
    q.seed = seed;
    q.aspectRatio = aspectRatio == "16:9" ? QString() : aspectRatio;
    return q;
}
Request audio(const QString& type, const QString& prompt, int seconds, const QString& id, int seed) {
    Request q;
    q.route = id;
    q.title = type;
    q.style = type;
    q.prompt = prompt;
    q.seconds = seconds;
    q.seed = seed;
    return q;
}
namespace {
struct Subject {
    const creative::Asset* asset;
    QStringList images;
    QStringList numbers;
    QString slotLabel() const {
        if (images.first().startsWith('@'))
            return " (" + images.join(", ") + ")";
        if (numbers.size() == 1)
            return " (Image " + numbers.first() + ")";
        return " (Images " + numbers.join(", ") + ")";
    }
    QString imageList() const {
        if (images.size() == 1)
            return images.first();
        auto list = images;
        const auto last = list.takeLast();
        return list.join(", ") + " and " + last;
    }
    QString caption(ReferenceMode mode, int traitLimit) const {
        if (mode != ReferenceMode::References) {
            if (images.size() == 1)
                return images.first() + " depicts " + asset->name + ".";
            return imageList() + " show the same " + asset->kind.toLower() + ", " + asset->name + ".";
        }
        auto traits = traitLimit > 0 ? creative::shortened(creative::referenceTraits(asset->notes), traitLimit)
                                     : QString();
        while (!traits.isEmpty() &&
               (traits.endsWith('.') || traits.endsWith(',') || traits.endsWith(';')))
            traits.chop(1);
        const auto detail = traits.isEmpty() ? QString() : " (" + traits + ")";
        const bool many = images.size() > 1;
        const auto kind = asset->kind;
        if (kind == "Character")
            return imageList() + ": " +
                   (many ? "Character references for the same character, " : "Character reference for ") +
                   asset->name + detail +
                   " — match appearance only, place in the new scene, ignore reference backdrop.";
        if (kind == "Set")
            return imageList() + ": " +
                   (many ? "Environment references for the same set, " : "Environment reference for ") +
                   asset->name + detail + " — match setting architecture and atmosphere.";
        if (kind == "Prop")
            return imageList() + ": " +
                   (many ? "Prop references for the same prop, " : "Prop reference for ") +
                   asset->name + detail + " — match object design in the new scene.";
        return imageList() + ": " +
               (many ? "Visual style references for the same style, " : "Visual style reference for ") +
               asset->name + detail + ".";
    }
};
QList<Subject> subjectsFor(const creative::Book& book, const creative::References& refs, bool indexed) {
    QList<Subject> subjects;
    int number = 0;
    for (const auto& ref : refs) {
        auto it =
            std::ranges::find_if(subjects, [&](const Subject& s) { return s.asset->id == ref.asset; });
        if (it == subjects.end()) {
            subjects.append(Subject{&book.asset(ref.asset), {}, {}});
            it = std::prev(subjects.end());
        }
        const auto slot = QString::number(++number);
        it->numbers << slot;
        it->images << ((indexed ? "@Image" : "Image ") + slot);
    }
    return subjects;
}
// A reference view tells the editor which file to send. It must not give
// the video model a second camera instruction or introduce a second actor.
QString directionLine(const QString& line, const QList<Subject>& subjects, bool annotateSlots) {
    static const QRegularExpression tag(creative::mentionPattern);
    static const QRegularExpression separator(R"(^\s*(?:[,;&+/]\s*)?(?:and\s+)?$)",
                                              QRegularExpression::CaseInsensitiveOption);
    auto matches = tag.globalMatch(line);
    QString text;
    bool onlyTags = true;
    qsizetype offset = 0;
    while (matches.hasNext()) {
        const auto match = matches.next();
        auto pin = std::ranges::find_if(subjects, [&](const Subject& s) {
            return s.asset->alias.compare(match.captured(1), Qt::CaseInsensitive) == 0;
        });
        if (pin == subjects.end())
            continue;
        const auto before = line.mid(offset, match.capturedStart() - offset);
        onlyTags &= offset ? separator.match(before).hasMatch() : before.trimmed().isEmpty();
        text += before + pin->asset->name + (annotateSlots ? pin->slotLabel() : QString());
        offset = match.capturedEnd();
    }
    const auto tail = line.mid(offset);
    if (offset && onlyTags && (tail.trimmed().isEmpty() || tail.trimmed() == "."))
        return {};
    return text + tail;
}
QString expandDirection(const QString& prompt, const creative::Book& book,
                        const creative::References& refs, ReferenceMode mode, int maxChars,
                        bool indexed) {
    if (refs.isEmpty())
        return prompt;
    const auto subjects = subjectsFor(book, refs, indexed);
    const bool annotateSlots = mode == ReferenceMode::References && subjects.size() > 1;
    QStringList lines;
    for (const auto& line : prompt.split('\n')) {
        const auto clean = directionLine(line, subjects, annotateSlots);
        if (!clean.isNull() || line.isEmpty())
            lines << clean;
    }
    const auto text = lines.join('\n');
    if (mode != ReferenceMode::References && refs.size() == 1 &&
        text.contains(subjects.first().asset->name, Qt::CaseInsensitive))
        return text;
    const auto render = [&](int traitLimit) {
        auto out = lines;
        for (const auto& subject : subjects)
            out << subject.caption(mode, traitLimit);
        return out.join('\n');
    };
    if (mode != ReferenceMode::References || maxChars <= 0)
        return render(600);
    for (int limit : {600, 300, 120, 60, 0}) {
        const auto candidate = render(limit);
        if (candidate.size() <= maxChars || limit == 0)
            return candidate;
    }
    return render(0);
}
} // namespace
QString expand(const QString& prompt, const creative::Book& book, const creative::References& refs,
               ReferenceMode mode, int maxChars) {
    return expandDirection(prompt, book, refs, mode, maxChars, false);
}
QString expand(const QString& prompt, const creative::Book& book, const creative::References& refs,
               const Route& model) {
    return expandDirection(prompt, book, refs, model.referenceMode, model.promptLimit(),
                           model.id == "fal.kling4-reference");
}
} // namespace aureon::providers
