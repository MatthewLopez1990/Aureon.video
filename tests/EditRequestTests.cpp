// Plain-language edits: what the words mean, and what each step does to a cut.
#include "Checks.hpp"
#include "creative/Assistant.hpp"
#include "creative/GraphicLayers.hpp"
#include <QJsonArray>
#include <QJsonDocument>
using namespace aureon;
using namespace aureon::creative;
namespace {
constexpr int fps = 24;
// Clips of 4, 3 and 2 seconds with their own sound, over 9 seconds of music.
EditCut scene() {
    const Source movie{"movie", Rate(), 1000, true}, song{"song", Rate(), 1000, true, true};
    EditCut cut{applyEdits(Sequence("cut"), Edits{Place{clipFrom("a", movie, {0, 96})},
                                                  Place{clipFrom("b", movie, {200, 272}, 96)},
                                                  Place{clipFrom("c", movie, {400, 448}, 168)},
                                                  Place{clipFrom("music", song, {0, 216}, 0, -1, 2)}})};
    cut.names = {{"movie", "Interview.mov"}, {"song", "Theme.wav"}};
    const auto word = [](double from, double to, const char* text) {
        return Word{Sample(from * sampleRate), Sample(to * sampleRate), text};
    };
    cut.speech["movie"] = {word(0, .5, "Good"),       word(.5, 1, "morning,"), word(1, 1.5, "um,"),
                           word(1.5, 2, "everyone."), word(9, 9.5, "Let us"),  word(9.5, 10, "begin.")};
    cut.speech["song"] = {};
    cut.quiet = [](const Sequence&, double seconds) {
        return seconds <= 1 ? std::vector<Span>{{60, 84}} : std::vector<Span>{};
    };
    return cut;
}
const Clip& clip(const Proposal& p, const char* id) {
    return p.after.get(id);
}
int start(const Proposal& p, const char* id) {
    return clip(p, id).lead().at;
}
Proposal one(const EditStep& step, const EditCut& cut = scene()) {
    auto plan = planEdit(cut, {step});
    check(plan.steps.size() == 1 && plan.skipped.isEmpty() && plan.summary == plan.steps.first() &&
              applyEdits(cut.sequence, plan.edits) == plan.after,
          "Approving applies exactly what was shown: " + step.op.toStdString());
    return plan;
}
void clips() {
    check(numberedClips(scene().sequence) == std::vector<Id>{"a", "b", "c", "music"}, "Clip numbers");
    auto p = one({"trim_start", 1, 1});
    check(clip(p, "a").picture->range == Span{24, 96} && start(p, "b") == 72, "Trim the start");
    p = one({"trim_end", 0, .5});
    check(clip(p, "a").picture->range.size() == 84 && start(p, "c") == 144 && p.after.length() == 216,
          "Trim every picture and leave the music");
    p = one({"set_length", 2, 1});
    check(clip(p, "b").picture->range == Span{200, 224} && start(p, "c") == 120, "Set a length");
    p = one({"set_length", 1, 5});
    check(clip(p, "a").picture->range.size() == 120, "A clip can grow into its unused footage");
    p = one({"delete", 2});
    check(!p.after.find("b") && start(p, "c") == 96, "Remove a clip and close the gap");
    p = one({"move", 3, 1});
    check(start(p, "c") == 0 && start(p, "a") == 48 && start(p, "b") == 144, "Move to the front");
    p = one({"move", 1, 3});
    check(start(p, "b") == 0 && start(p, "c") == 72 && start(p, "a") == 120, "Move to the end");
    p = one({"speed", 1, 200});
    check(clip(p, "a").speed == 200 && start(p, "b") == 48, "Faster");
    p = one({"dissolve", 0, .5});
    check(clip(p, "a").dissolve == 0 && clip(p, "b").dissolve == 12 && clip(p, "c").dissolve == 12,
          "Dissolve at every cut");
    p = one({"fade_out", 0, 1});
    check(clip(p, "c").look.fadeOut == 24 && clip(p, "c").mix.fadeOut == 24 &&
              clip(p, "music").mix.fadeOut == 24 && clip(p, "a").look.fadeOut == 0,
          "The film fades out with its music");
    p = one({"volume", 4, 40});
    check(std::abs(clip(p, "music").mix.gain - .4) < 1e-9, "Volume");
    p = one({"duck", 0, 70});
    check(std::abs(p.after.audio[2].duck - .7) < 1e-9 && p.after.audio[0].duck == 0,
          "Lower the music under the voices");
    p = one({"saturation", 0, -1});
    check(clip(p, "a").look.saturation == 0 && clip(p, "c").look.saturation == 0, "Black and white");
    p = one({"exposure", 2, .5});
    check(clip(p, "b").look.exposure == .5 && clip(p, "a").look.exposure == 0, "Brighten one clip");
    p = one({"title", 1, 1, 0, 0, "Harbor"});
    check(p.after.layers.size() == 1 && p.after.layers[0].span.first == start(p, "a") &&
              clip(p, "a").look == Look{} && graphicTitle(p.after.layers[0]) == "Harbor",
          "A title sits above its clip, not in it");
    p = one({"sound_early", 2, .5});
    check(clip(p, "b").sound->at == 84, "Hear the next clip early");
}
void film() {
    auto p = one({"captions", 0, 0, 0, 0, "top"});
    check(p.after.captions.on && p.after.captions.place == CaptionPlace::Top, "Captions");
    p = one({"shape", 0, 0, 0, 0, "9:16"});
    check(p.after.frame.width == 9 && p.after.frame.height == 16 && p.after.frame.fill, "Shape");
    p = one({"remove_pauses", 0, .6});
    check(p.after.length() == 192 && start(p, "b") == 72 &&
              clip(p, "music").sound->range == Span{0, 192},
          "Pauses go, and the music plays on to the new ending");
    p = one({"remove_fillers"});
    check(start(p, "b") == 84, "Hesitations go");
    p = one({"remove_words", 0, 0, 0, 0, "Good morning"});
    check(start(p, "b") == 72 && spokenWords(p.after, scene().speech).front().text == "um,",
          "Cut by what was said");
    p = one({"cut_time", 0, 0, 1, 2});
    check(start(p, "b") == 72, "Cut a stretch of time");
    p = one({"split", 0, 0, 2});
    check(p.after.clips.size() == 5 && p.after.at(0, 60)->lead().at == 48, "Split");
    p = one({"marker", 0, 0, 3});
    check(p.after.markers == std::vector<int>{72}, "Marker");
    auto gapped = scene();
    gapped.sequence = applyEdits(gapped.sequence, Edits{Remove{"b", false}});
    p = one({"close_gaps"}, gapped);
    check(start(p, "c") == 96, "Close gaps");
}
void together() {
    // Numbers and times refer to the cut as it was described.
    const auto plan = planEdit(scene(), {{"cut_time", 0, 0, 7, 8}, {"delete", 1}, {"trim_end", 2, 1}});
    check(plan.steps.size() == 3 && !plan.after.find("a") && start(plan, "b") == 0 &&
              clip(plan, "b").picture->range.size() == 48 && start(plan, "c") == 48 &&
              clip(plan, "c").picture->range == Span{424, 448},
          "Steps do not shift one another");
    check(plan.summary == "3 changes" && plan.beforeLabel.contains("9.0 s") &&
              plan.afterLabel != plan.beforeLabel,
          "Say what will change");
    const auto partial =
        planEdit(scene(), {{"delete", 9}, {"warmth", 1, .2}, {"unsupported", 0, 0, 0, 0, "Add rain"}});
    check(partial.steps.size() == 1 && partial.skipped.size() == 2 &&
              partial.skipped.last().contains("Add rain"),
          "Report what could not be done");
    rejects([] { planEdit(scene(), {{"delete", 9}}); }, "no clip 9");
    rejects([] { planEdit(scene(), {{"trim_end", 3, 5}}); }, "at least one frame");
    rejects([] { planEdit(scene(), {}); }, "nothing to change");
    auto silent = scene();
    silent.speech.clear();
    rejects([&] { planEdit(silent, {{"remove_fillers"}}); }, "Transcribe");
    auto locked = scene();
    locked.sequence = applyEdits(locked.sequence, Edits{Lock{Lane::Video, true}});
    rejects([&] { planEdit(locked, {{"delete", 1}}); }, "locked");
}
void replies() {
    const auto parse = [](const char* json) { return parseSuggestion("edit", QByteArray(json)).steps; };
    check(parse(R"({"steps":[{"op":"trim_end","clip":2,"value":0.5,"from":0,"to":0,"text":""}]})") ==
              EditSteps{{"trim_end", 2, .5}},
          "Read a reply");
    rejects([&] { parse(R"({"steps":[{"op":"rm","clip":2,"value":0,"from":0,"to":0,"text":""}]})"); },
            "supported");
    rejects([&] { parse(R"({"steps":[{"op":"delete","clip":2}]})"); }, "fields");
    rejects(
        [&] { parse(R"({"steps":[{"op":"delete","clip":-2,"value":0,"from":0,"to":0,"text":""}]})"); },
        "numbers");
    rejects([&] { parse(R"({"steps":[]})"); }, "nothing to change");
    const auto text = describeCut(scene(), "Remove the pauses");
    check(text.contains("Remove the pauses") && text.contains("1. 0.00–4.00 s") &&
              text.contains("Interview.mov") && text.contains("Good morning, um, everyone."),
          text.toStdString());
    auto endless = scene();
    endless.speech["movie"] = Transcript(5000, Word{0, 100, "again"});
    check(describeCut(endless, QString(1500, 'x')).size() <= 7500, "Everything sent fits one request");
    rejects([] { describeCut(scene(), QString(1501, 'x')); }, "1,500");
    const auto prompt = writingPrompt("edit", text);
    check(prompt.schema["properties"].toObject().contains("steps") &&
              prompt.instruction.contains("remove_pauses"),
          "The assistant gets the whole vocabulary");
}
void words() {
    auto cut = scene();
    cut.selected = "b";
    cut.playhead = 2 * fps;
    QStringList misread;
    const auto read = [&](const char* request, const EditSteps& wanted) {
        EditSteps steps;
        try {
            steps = readRequest(request, cut);
        } catch (const std::exception&) {
            // Reported below with the wording that was not understood.
        }
        QStringList got;
        for (const auto& s : steps)
            got << QString("%1(%2,%3,%4,%5,%6)")
                       .arg(s.op)
                       .arg(s.clip)
                       .arg(s.value)
                       .arg(s.from)
                       .arg(s.to)
                       .arg(s.text);
        if (steps != wanted)
            misread << QString(request) + " → " + got.join(" ");
    };
    read("Remove the pauses", {{"remove_pauses", 0, .6}});
    read("cut out silences longer than 1.5 seconds", {{"remove_pauses", 0, 1.5}});
    read("Remove the pauses and the ums", {{"remove_pauses", 0, .6}, {"remove_fillers"}});
    read("Take out “good morning”", {{"remove_words", 0, 0, 0, 0, "good morning"}});
    read("Trim half a second off the end of every clip", {{"trim_end", 0, .5}});
    read("trim 1 second from the start of clip 2", {{"trim_start", 2, 1}});
    read("Shorten this clip by two seconds", {{"trim_end", 2, 2}});
    read("Make the last clip 1 second long", {{"set_length", 3, 1}});
    read("Remove the first 2 seconds", {{"cut_time", 0, 0, 0, 2}});
    read("Cut from 0:03 to 0:05", {{"cut_time", 0, 0, 3, 5}});
    read("delete the third clip", {{"delete", 3}});
    read("Move clip 3 to the beginning, then delete clip 1", {{"move", 3, 1}, {"delete", 1}});
    read("move clip 1 after clip 2", {{"move", 1, 2}});
    read("Slow it down to 50%", {{"speed", 2, 50}});
    read("speed up clip 1 by 2x", {{"speed", 1, 200}});
    read("Play every clip in slow motion", {{"speed", 0, 50}});
    read("Add dissolves between all clips", {{"dissolve", 0, .5}});
    read("fade out at the end over 2 seconds", {{"fade_out", 0, 2}});
    read("Fade in from black", {{"fade_in", 0, 1}});
    read("Mute clip 1", {{"volume", 1, 0}});
    read("Lower the music under the voices", {{"duck", 0, 70}});
    read("Make everything black and white", {{"saturation", 0, -1}});
    read("Make clip 1 warmer and a bit brighter", {{"exposure", 1, .25}, {"warmth", 1, .2}});
    read("Make it vertical for TikTok with captions",
         {{"captions", 0, 0, 0, 0, "on"}, {"shape", 0, 0, 0, 0, "9:16"}});
    read("Turn off the captions", {{"captions", 0, 0, 0, 0, "off"}});
    read("Add the title \"Harbor at dawn\" to clip 1", {{"title", 1, 0, 0, 0, "Harbor at dawn"}});
    read("make clip 1 2 seconds long and clip 2 warmer", {{"set_length", 1, 2}, {"warmth", 2, .2}});
    read("Can you please tighten this clip by 12 frames?", {{"trim_end", 2, .5}});
    read("trim the last half second", {{"cut_time", 0, 0, 8.5, 9}});
    read("Bring the volume of clip 4 down to 40%", {{"volume", 4, 40}});
    read("remove clips 2", {{"delete", 2}});
    read("get rid of the title on clip 1", {{"title", 1}});
    read("Move the last clip before clip 2", {{"move", 3, 2}});
    read("fade this clip out over 12 frames", {{"fade_out", 2, .5}});
    read("Make it square; captions at the top",
         {{"shape", 0, 0, 0, 0, "1:1"}, {"captions", 0, 0, 0, 0, "top"}});
    read("remove clip 1 and clip 3", {{"delete", 1}, {"delete", 3}});
    read("Make clips 1, 2 and 3 warmer", {{"warmth", 1, .2}, {"warmth", 2, .2}, {"warmth", 3, .2}});
    read("Delete the last two clips", {{"delete", 2}, {"delete", 3}});
    read("Mute clips 1 to 2", {{"volume", 1, 0}, {"volume", 2, 0}});
    read("Crossfade between clips 1 and 2", {{"dissolve", 2, .5}});
    read("Trim clip 2 to 1 second", {{"set_length", 2, 1}});
    read("Delete the first second of clip 2", {{"trim_start", 2, 1}});
    read("make clip 2 20% faster", {{"speed", 2, 120}});
    read("make clip 1 20% louder", {{"volume", 1, 120}});
    read("Remove the sound from clip 2", {{"volume", 2, 0}});
    read("Split clip 2 in half", {{"split", 0, 0, 5.5}});
    read("Split clip 2 at 1 second", {{"split", 0, 0, 5}});
    read("Split at 0:05", {{"split", 0, 0, 5}});
    read("Mark 0:03", {{"marker", 0, 0, 3}});
    read("Put clip 3 first", {{"move", 3, 1}});
    read("Add captions to every clip", {{"captions", 0, 0, 0, 0, "on"}});
    read("Make clip 2 half speed and dissolve between every clip",
         {{"speed", 2, 50}, {"dissolve", 0, .5}});
    read("Remove the pauses, make clip 2 warmer and fade out over 2 seconds",
         {{"remove_pauses", 0, .6}, {"warmth", 2, .2}, {"fade_out", 0, 2}});
    read("Remove the pauses and ums, then fade out over 2 seconds.",
         {{"remove_pauses", 0, .6}, {"remove_fillers"}, {"fade_out", 0, 2}});
    read("Make it vertical with captions and lower the music under the voices",
         {{"captions", 0, 0, 0, 0, "on"}, {"shape", 0, 0, 0, 0, "9:16"}, {"duck", 0, 70}});
    read("Dissolve between every clip", {{"dissolve", 0, .5}});
    read("Split here", {{"split", 0, 0, 2}});
    read("close the gaps", {{"close_gaps"}});
    read("Remove the pauses. Paint the sky green",
         {{"remove_pauses", 0, .6}, {"unsupported", 0, 0, 0, 0, "Paint the sky green"}});
    read("Level audio", {{"level_audio", 0, -16}});
    read("Level clip 2 audio", {{"level_audio", 2, -16}});
    read("Match color", {{"match_color", 0, 0}});
    read("Add audio crossfades", {{"audio_crossfade", 0, .5}});
    read("Audio crossfade between clips 1 and 2", {{"audio_crossfade", 2, .5}});
    read("Turn on the limiter", {{"limiter", 0, 1}});
    read("Reduce noise on clip 1", {{"reduce_noise", 1, 1}});
    read("Unlink audio on clip 1", {{"unlink_audio", 1, 0}});
    read("Extend clip 2 by 2 seconds", {{"extend_clip", 2, 2}});
    read("Zoom in on clip 1", {{"motion_key", 1, 0, 0, 0, "zoom_in"}});
    read("Add a slide title \"Dawn\" to clip 1", {{"title", 1, 0, 0, 0, "Dawn"}});
    read("Make clip 2 look like clip 1", {{"copy_look", 2, 1}});
    read("Copy the look of clip 1 to clips 2 and 3", {{"copy_look", 2, 1}, {"copy_look", 3, 1}});
    read("Match the color of the last clip to clip 1", {{"copy_look", 3, 1}});
    read("Give every clip the grade of clip 2", {{"copy_look", 0, 2}});
    read("Make clip 2 sound like clip 1", {{"copy_sound", 2, 1}});
    read("Apply the sound settings from clip 1 to every clip", {{"copy_sound", 0, 1}});
    read("Limit every clip to 2 seconds", {{"limit_length", 0, 2}});
    read("Keep all clips under 3 seconds", {{"limit_length", 0, 3}});
    read("Make clip 1 no longer than 2 seconds", {{"limit_length", 1, 2}});
    read("Trim every clip longer than 3 seconds to 3 seconds", {{"limit_length", 0, 3}});
    read("Remove every clip shorter than 1 second", {{"drop_short", 0, 1}});
    read("Speed up clip 1 to fit 2 seconds", {{"fit_speed", 1, 2}});
    read("Slow clip 3 down so it lasts 4 seconds", {{"fit_speed", 3, 4}});
    read("Fit clip 1 into 2 seconds by changing its speed", {{"fit_speed", 1, 2}});
    read("Swap clips 1 and 2", {{"swap", 1, 2}});
    read("Swap the first clip with the last clip", {{"swap", 1, 3}});
    read("Duplicate clip 2", {{"duplicate", 2, 1}});
    read("Duplicate this clip 3 times", {{"duplicate", 2, 3}});
    read("Lay clip 3 over clip 1", {{"overlay", 3, 1}});
    read("Put the last clip on top of clip 1", {{"overlay", 3, 1}});
    read("Add 1 second of black before clip 2", {{"insert_gap", 2, 1}});
    read("Add a half second gap between clips 2 and 3", {{"insert_gap", 3, .5}});
    read("Insert a 2 second pause after clip 1", {{"insert_gap", 2, 2}});
    read("Keep only 0:02 to 0:05", {{"keep_time", 0, 0, 2, 5}});
    read("Keep only the first 5 seconds", {{"keep_time", 0, 0, 0, 5}});
    read("Keep only the last 4 seconds of the film", {{"keep_time", 0, 0, 5, 9}});
    read("Mark every cut", {{"mark_cuts"}});
    read("Mark where they say “good morning”", {{"mark_words", 0, 0, 0, 0, "good morning"}});
    read("Clear all the markers", {{"clear_markers"}});
    read("Remove the marker at 0:03", {{"clear_markers", 0, 0, 3, 0, "at"}});
    read("Split at every marker", {{"split_markers"}});
    read("Mute the words “good morning”", {{"mute_words", 0, 0, 0, 0, "good morning"}});
    read("Remove the repeated words", {{"remove_repeats"}});
    read("Cut the stutters and hide the jump cuts", {{"remove_repeats"}, {"hide_jump_cuts", 0, 112}});
    read("Make the captions bigger", {{"caption_style", 0, 125, 0, 0, "size"}});
    read("Set the caption size to 80%", {{"caption_style", 0, 80, 0, 0, "size"}});
    read("Remove the box behind the captions", {{"caption_style", 0, 0, 0, 0, "box"}});
    read("Highlight the spoken word in the captions", {{"caption_style", 0, 1, 0, 0, "highlight"}});
    read("Punch in to hide the jump cuts", {{"hide_jump_cuts", 0, 112}});
    read("End the sound with the picture", {{"end_sound"}});
    read("Remove the sound after the last clip", {{"end_sound"}});
    read("Make the voices clearer", {{"clear_voice"}});
    read("Make the voice in clip 1 clearer", {{"clear_voice", 1}});
    read("Zoom out on clip 1", {{"motion_key", 1, 0, 0, 0, "zoom_out"}});
    read("Pan left across the last clip", {{"motion_key", 3, 0, 0, 0, "pan_left"}});
    read("Please duplicate clip 1", {{"duplicate", 1, 1}});
    read("Swap clips 1 and 3 and mute it", {{"swap", 1, 3}, {"unsupported", 0, 0, 0, 0, "mute it"}});
    read("Make this clip look like clip 1", {{"copy_look", 2, 1}});
    read("Trim clip 1 by 1 second and put it over clip 2", {{"trim_end", 1, 1}, {"overlay", 1, 2}});
    read("Mute clip 1 and slow clip 3 down so it lasts 4 seconds",
         {{"volume", 1, 0}, {"fit_speed", 3, 4}});
    read("Make the last clip warmer and slow it down", {{"warmth", 3, .2}, {"speed", 3, 50}});
    read("Remove the title and captions from every clip",
         {{"title", 1}, {"captions", 0, 0, 0, 0, "off"}});
    // One clause can hold several changes, and “it” is the clip that was just named.
    read("Make clip 1 faster and louder", {{"speed", 1, 200}, {"volume", 1, 150}});
    read("Make clip 1 warmer and mute it", {{"warmth", 1, .2}, {"volume", 1, 0}});
    read("Trim clip 1 to 2 seconds and make it vertical",
         {{"set_length", 1, 2}, {"shape", 0, 0, 0, 0, "9:16"}});
    read("Remove the pauses and level the audio", {{"remove_pauses", 0, .6}, {"level_audio", 0, -16}});
    read("Make clip 1 black and white with more contrast", {{"saturation", 1, -1}, {"contrast", 1, .2}});
    read("Set the volume level of clip 1 to 40%", {{"volume", 1, 40}});
    // Anything it does not fully understand is left to an assistant, never guessed at.
    for (const char* unclear : {"Paint the sky green",
                                "Don't remove the pauses",
                                "Remove everything except clip 2",
                                "Keep only clip 2",
                                "don't cut clip 2",
                                "Cut clip 2",
                                "Make the sky darker",
                                "Speed up the pauses",
                                "Speed up the boring parts",
                                "Make it more cinematic",
                                "Mute the music",
                                "Fade the music out",
                                "Cut the film down to 30 seconds",
                                "Make the film 30 seconds long",
                                "Remove the end of clip 2",
                                "Translate the captions to Spanish",
                                "Make clip 1 louder than clip 2",
                                "Fade out at 5 seconds",
                                "Remove all clips",
                                "Split clip 2",
                                "Cut 2 seconds after clip 1",
                                "Move clips 1 and 2 to the end",
                                "Hazlo más corto",
                                "Trim clip 1 from 1 to 2 seconds",
                                "Speed up clip 1 for 2 seconds",
                                "Make clip 2 warmer at 5 seconds",
                                "Make clip 3 brighter than this",
                                "Remove clip 2 captions",
                                "Make clip 2 vertical",
                                "Remove the pauses from this clip",
                                "Remove the pauses in clip 2",
                                "Split clip 2 at 9 seconds",
                                "Match clip 2 to clip 1",
                                "Match the color of clip 2",
                                "Make clip 2 look like clip 1 but warmer",
                                "Make clip 1 look like clips 2 and 3",
                                "Copy the sound of clip 1 to clip 2",
                                "Keep the film under 5 seconds",
                                "Remove all clips longer than 5 seconds",
                                "Trim every clip longer than 3 seconds",
                                "Trim every clip longer than 3 seconds to 2 seconds",
                                "Keep the last 2 seconds of clip 2",
                                "Cut out silences shorter than 1 second",
                                "Slow clip 1 down to fit 2 seconds",
                                "Fit clip 1 into 2 seconds",
                                "Swap clips 1, 2 and 3",
                                "Swap clips 1 and 2 in the next scene",
                                "Repeat clip 2 three times",
                                "Duplicate clips 1 and 2",
                                "Lay clip 3 over clips 1 and 2",
                                "Add 1 second of black after clip 3",
                                "Add a gap before clip 2",
                                "Keep only 1 to 2 seconds of clip 2",
                                "Remove the marker",
                                "Mark every clip",
                                "Add a marker “Intro”",
                                "Mute “good morning” in clip 1",
                                "Make clip 1 warmer “now”",
                                "Take out “good” and “morning”",
                                "Remove repeated shots",
                                "Remove the jump cuts",
                                "Make clip 1 20% faster and louder",
                                "Remove pauses under 1 second",
                                "Split every clip",
                                "Don't swap clips 1 and 2",
                                "Swap clip 1 with clip 1",
                                "Make clip 2 look like clip 9",
                                "Keep only 0:05 to 0:02",
                                "Hide the jump cuts in clip 2",
                                "Mark where they say",
                                "Make the captions bigger and red",
                                "Duplicate clip 2 faster",
                                "Add 1 second of black before clips 2 and 3",
                                "End the music with the picture"}) {
        QString got;
        try {
            for (const auto& step : readRequest(unclear, cut))
                got += " " + step.op;
        } catch (const std::exception& e) {
            check(QString(e.what()).contains("assistant"), "Say who can read it");
        }
        if (!got.isEmpty())
            misread << QString("Never guess: ") + unclear + " →" + got;
    }
    check(misread.isEmpty(), misread.join("\n").toStdString());
    rejects([&] { readRequest("  ", cut); }, "Describe");
    // A cut made only of sound still has a last clip.
    auto radio = scene();
    const Source song{"song", Rate(), 1000, true, true};
    radio.sequence =
        applyEdits(Sequence("radio"), Edits{Place{clipFrom("intro", song, {0, 96}, 0, -1)},
                                            Place{clipFrom("outro", song, {96, 192}, 96, -1)}});
    check(readRequest("Mute the last clip", radio) == readRequest("Mute clip 2", radio),
          "The last clip is one clip, not every clip");
}
void sameVocabulary() {
    // Apple’s writer needs its choices at compile time, in another language.
    QFile file(WRITER_SOURCE);
    check(file.open(QIODevice::ReadOnly), "Read the helper");
    const auto source = QString::fromUtf8(file.readAll());
    const auto from = source.indexOf(".anyOf([", source.indexOf("struct EditStep"));
    const auto list = source.mid(from, source.indexOf("])", from) - from);
    static const QRegularExpression quoted("\"([a-z_]+)\"");
    QStringList helper;
    for (auto each = quoted.globalMatch(list); each.hasNext();)
        helper << each.next().captured(1);
    helper.sort();
    check(helper == editOperations(), "Apple’s writer offers exactly the edits Aureon can make");
}
void fullTools() {
    auto cut = scene();
    cut.levelClip = [](const Sequence&, const Clip&, double targetLufs, double& gainOut,
                       std::vector<VolumeKey>& keysOut) {
        gainOut = targetLufs < -18 ? 1.1 : 1.4;
        keysOut = {{0, 1.0}, {24, 1.2}};
        return true;
    };
    cut.matchColor = [](const Sequence& seq) {
        Edits out;
        for (const auto& c : seq.clips)
            if (c.picture) {
                auto look = c.look;
                look.exposure = .2;
                out.emplace_back(AdjustLook{c.id, look});
            }
        return out;
    };

    // Full-length clips auto-trim for dissolve (from Clip 1), audio_crossfade, and av_crossfade.
    const Source fullClip{"fullclip", Rate(), 48, true};
    EditCut fullCut{applyEdits(Sequence("full"),
                               Edits{Place{clipFrom("f1", fullClip, {0, 48}, 0)},
                                     Place{clipFrom("f2", fullClip, {0, 48}, 48)},
                                     Place{clipFrom("f3", fullClip, {0, 48}, 96)}})};
    auto p = one({"dissolve", 1, .5}, fullCut);
    check(clip(p, "f2").dissolve == 12 && p.after.length() < 144,
          "Upgraded dissolve auto-trims handles targeting Clip 1");
    p = one({"audio_crossfade", 2, .5}, fullCut);
    check(clip(p, "f2").mix.crossfade == 12 && clip(p, "f2").dissolve == 0,
          "audio_crossfade applies only audio crossfade");
    p = one({"av_crossfade", 0, .5}, fullCut);
    check(clip(p, "f2").dissolve == 12 && clip(p, "f2").mix.crossfade == 12 &&
              clip(p, "f3").dissolve == 12 && clip(p, "f3").mix.crossfade == 12,
          "av_crossfade applies to every seam across full-length clips");

    // Separate video and audio fades.
    p = one({"video_fade_in", 1, .5}, cut);
    check(clip(p, "a").look.fadeIn == 12 && clip(p, "a").mix.fadeIn == 0, "video_fade_in only picture");
    p = one({"video_fade_out", 1, .5}, cut);
    check(clip(p, "a").look.fadeOut == 12 && clip(p, "a").mix.fadeOut == 0, "video_fade_out only picture");
    p = one({"audio_fade_in", 1, .5}, cut);
    check(clip(p, "a").mix.fadeIn == 12 && clip(p, "a").look.fadeIn == 0, "audio_fade_in only audio");
    p = one({"audio_fade_out", 1, .5}, cut);
    check(clip(p, "a").mix.fadeOut == 12 && clip(p, "a").look.fadeOut == 0, "audio_fade_out only audio");

    // Leveling, volume keyframes, dips, pan, eq, noise, bypass, limiter, track_mix.
    p = one({"level_audio", 1, -16}, cut);
    check(std::abs(clip(p, "a").mix.gain - 1.4) < 1e-6 && clip(p, "a").mix.volume.size() == 2,
          "level_audio uses levelClip callback");
    p = one({"volume_key", 1, 150, 1.0}, cut);
    check(clip(p, "a").mix.volume.size() == 1 && clip(p, "a").mix.volume[0].frame == 24 &&
              std::abs(clip(p, "a").mix.volume[0].gain - 1.5) < 1e-6,
          "volume_key sets keyframe at film offset");
    auto withKey = cut;
    withKey.sequence = p.after;
    auto removed = one({"volume_key", 1, 0, 1.0, 0, "remove"}, withKey);
    check(clip(removed, "a").mix.volume.empty(), "volume_key removes keyframe");
    auto cleared = one({"volume_key", 1, 0, 0, 0, "clear"}, withKey);
    check(clip(cleared, "a").mix.volume.empty(), "volume_key clears all keyframes");

    p = one({"audio_dip", 1, 30, 1.0, 3.0}, cut);
    check(clip(p, "a").mix.volume.size() == 4, "audio_dip inserts four-point dip");
    p = one({"pan", 1, -0.5}, cut);
    check(std::abs(clip(p, "a").mix.pan - (-0.5)) < 1e-6, "pan sets stereo balance");
    p = one({"eq", 1, 0, 0, 0, "3,-2,1.5"}, cut);
    check(clip(p, "a").mix.eq == std::array<double, 3>{3, -2, 1.5}, "eq parses triplet");
    p = one({"eq", 1, 4, 0, 0, "low"}, cut);
    check(clip(p, "a").mix.eq[0] == 4, "eq sets single band");
    auto withEq = cut;
    withEq.sequence = one({"eq", 1, 0, 0, 0, "3,-2,1.5"}, cut).after;
    p = one({"eq", 1, 0, 0, 0, "flat"}, withEq);
    check(clip(p, "a").mix.eq == std::array<double, 3>{0, 0, 0}, "eq flat resets");
    p = one({"reduce_noise", 1, 1}, cut);
    check(clip(p, "a").mix.reduceNoise, "reduce_noise toggles on");
    p = one({"audio_bypass", 1, 1}, cut);
    check(clip(p, "a").mix.bypass, "audio_bypass toggles on");
    p = one({"limiter", 0, 1}, cut);
    check(p.after.limiter, "limiter enables sequence limiter");
    p = one({"track_mix", 0, 1, 0, 0, "a1:mute"}, cut);
    check(p.after.audio[0].muted, "track_mix mutes A1");
    p = one({"track_mix", 0, 0.5, 0, 0, "a3:gain"}, cut);
    check(std::abs(p.after.audio[2].gain - 0.5) < 1e-6, "track_mix sets A3 gain");
    p = one({"track_mix", 0, 1, 0, 0, "v1:lock"}, cut);
    check(p.after.video[0].locked, "track_mix locks V1");
    rejects([&] { planEdit(cut, {{"track_mix", 0, 1, 0, 0, "a20:mute"}}); }, "track");
    rejects([&] { planEdit(cut, {{"track_mix", 0, 1, 0, 0, "v12:lock"}}); }, "track");

    // Link / unlink.
    p = one({"unlink_audio", 1}, cut);
    check(p.after.clips.size() == 5 && !clip(p, "a").sound, "unlink_audio separates linked sound");
    auto unlinked = cut;
    unlinked.sequence = p.after;
    p = one({"link_audio", 1}, unlinked);
    check(p.after.clips.size() == 4 && clip(p, "a").sound.has_value(), "link_audio reattaches aligned sound");

    // Color grade & match_color.
    p = one({"color_grade", 1, 0.2, 0, 0, "shadows"}, cut);
    check(std::abs(clip(p, "a").look.tones.shadows - 0.2) < 1e-6, "color_grade single tone");
    p = one({"color_grade", 1, 0, 0, 0, "exposure=0.2,warmth=-0.1,highlights=-0.15,blend=screen"}, cut);
    check(std::abs(clip(p, "a").look.exposure - 0.2) < 1e-6 &&
              std::abs(clip(p, "a").look.warmth - (-0.1)) < 1e-6 &&
              std::abs(clip(p, "a").look.tones.highlights - (-0.15)) < 1e-6 &&
              clip(p, "a").look.blend == Blend::Screen,
          "color_grade multi-param + blend");
    auto graded = cut;
    graded.sequence = p.after;
    p = one({"color_grade", 1, 0, 0, 0, "reset"}, graded);
    check(clip(p, "a").look.exposure == 0 && clip(p, "a").look.blend == Blend::Normal,
          "color_grade reset restores defaults");
    p = one({"match_color", 0}, cut);
    check(std::abs(clip(p, "a").look.exposure - 0.2) < 1e-6 &&
              std::abs(clip(p, "c").look.exposure - 0.2) < 1e-6,
          "match_color invokes callback");

    // Motion keyframes.
    p = one({"motion_key", 1, 0, 1.0, 0, "scale=1.2,x=0.45,y=0.55,opacity=0.8"}, cut);
    check(clip(p, "a").look.motion.size() == 1 &&
              std::abs(clip(p, "a").look.motion[0].scale - 1.2) < 1e-6 &&
              std::abs(clip(p, "a").look.motion[0].opacity - 0.8) < 1e-6,
          "motion_key sets explicit keyframe");
    auto withMotion = cut;
    withMotion.sequence = p.after;
    p = one({"motion_key", 1, 0, 1.0, 0, "remove"}, withMotion);
    check(clip(p, "a").look.motion.empty(), "motion_key removes keyframe");
    p = one({"motion_key", 1, 0, 0, 0, "zoom_in"}, cut);
    check(clip(p, "a").look.motion.size() == 2 &&
              clip(p, "a").look.motion.back().scale > clip(p, "a").look.motion.front().scale,
          "motion_key zoom_in adds start and end keyframes");
    withMotion.sequence = p.after;
    p = one({"motion_key", 1, 0, 0, 0, "clear"}, withMotion);
    check(clip(p, "a").look.motion.empty(), "motion_key clear empties keyframes");

    // Graphics on their own track.
    p = one({"graphic", 0, 0, 1, 4, "name | Ben Ode | Pilot | palette=mint | x=0.1"}, cut);
    const auto& added = p.after.layers.front();
    check(p.after.layers.size() == 1 && added.kind == GraphicLayer::Scene && added.span == Span{24, 96} &&
              std::abs(added.x - .6) < 1e-9 && QString::fromStdString(added.content).contains("Pilot") &&
              QString::fromStdString(added.content).contains("#83e2cc") && p.after.clips == cut.sequence.clips,
          "An animated graphic goes on the track and leaves every clip alone");
    auto withGraphic = cut;
    withGraphic.sequence = p.after;
    p = one({"graphic", 0, 0, 2, 0, "Countdown to launch"}, withGraphic);
    check(p.after.layers.size() == 2 && p.after.layers[1].track == 1 && p.after.layers[1].span == Span{48, 120},
          "A second one at the same time lands on the next track, for its usual length");
    check(describeCut(withGraphic, "shorter").contains("Graphics\n1. 1.00–4.00 s Ben Ode"), "The assistant sees graphics");
    withGraphic.sequence = p.after;
    p = one({"remove_graphic", 0, 1}, withGraphic);
    check(p.after.layers.size() == 1 && p.after.layers[0].track == 1, "Remove one graphic");
    p = one({"remove_graphic", 0, 0, 0, 0, "all"}, withGraphic);
    check(p.after.layers.empty(), "Remove all graphics");

    // extend_clip: within handle -> Trim; past source end -> Proposal::extensions.
    p = one({"extend_clip", 1, 1.0}, cut);
    check(clip(p, "a").picture->range.size() == 120 && p.extensions.empty(),
          "extend_clip within handle uses Trim");
    auto ext = planEdit(fullCut, {{"extend_clip", 3, 2.0}});
    check(ext.extensions.size() == 1 && ext.extensions[0].clip == "f3" &&
              ext.extensions[0].extraFrames == 48 && !ext.extensions[0].atStart &&
              ext.skipped.isEmpty(),
          "extend_clip past source end queues ExtensionPlan");
    check(ext.edits.empty() ? (fullCut.sequence == ext.after)
                            : (applyEdits(fullCut.sequence, ext.edits) == ext.after),
          "extend_clip keeps Proposal::edits consistent with Proposal::after");
}

Sequence edited(const EditCut& cut, const Edits& edits) {
    return applyEdits(cut.sequence, edits);
}
void matching() {
    auto cut = scene();
    auto look = cut.sequence.get("a").look;
    look.exposure = .3;
    look.tones.shadows = .2;
    look.fadeIn = 10;
    auto mix = cut.sequence.get("a").mix;
    mix.gain = .5;
    mix.eq = {1, 2, 3};
    mix.volume = {{0, .7}};
    cut.sequence = edited(cut, {AdjustLook{"a", look}, AdjustSound{"a", mix}});
    auto p = one({"copy_look", 0, 1}, cut);
    check(clip(p, "b").look.exposure == .3 && clip(p, "c").look.tones.shadows == .2 &&
              clip(p, "b").look.fadeIn == 0 && clip(p, "a") == cut.sequence.get("a"),
          "Every clip gets the color of clip 1, and keeps its own fades");
    p = one({"copy_sound", 4, 1}, cut);
    check(clip(p, "music").mix.gain == .5 && clip(p, "music").mix.eq[2] == 3 &&
              clip(p, "music").mix.volume.empty() && clip(p, "b").mix == Mix{},
          "Copy volume and tone, not the timed changes");
    rejects([&] { planEdit(cut, {{"copy_look", 1, 1}}); }, "two different clips");
    rejects([&] { planEdit(cut, {{"copy_look", 1, 1.5}}); }, "number");
    rejects([&] { planEdit(cut, {{"copy_look", 1, 4}}); }, "no picture");
    rejects([&] { planEdit(cut, {{"copy_look", 1, 9}}); }, "no clip 9");
    rejects([&] { planEdit(cut, {{"copy_look", 3, 2}}); }, "already");

    // Only the clips someone talks in.
    p = one({"clear_voice"});
    check(clip(p, "a").mix.eq[2] > 0 && clip(p, "b").mix.eq[0] < 0 && clip(p, "c").mix == Mix{} &&
              clip(p, "music").mix == Mix{},
          "Clear up the voices and leave the music");
    rejects([] { planEdit(scene(), {{"clear_voice", 3}}); }, "No speech");
}
void pacing() {
    auto p = one({"limit_length", 0, 2.5});
    check(clip(p, "a").picture->range == Span{0, 60} && start(p, "c") == 120 &&
              clip(p, "c").picture->range.size() == 48,
          "Only longer clips are cut down");
    rejects([] { planEdit(scene(), {{"limit_length", 0, 8}}); }, "longer than");
    p = one({"drop_short", 0, 2.5});
    check(!p.after.find("c") && p.after.find("a") && p.after.find("b"), "Short clips go");
    // As listed: a clip shortened in the same request was not a short one.
    const auto both = planEdit(scene(), {{"trim_end", 1, 3}, {"drop_short", 0, 2.5}});
    check(both.after.find("a") && !both.after.find("c"), "Lengths are those of the described cut");
    rejects([] { planEdit(scene(), {{"drop_short", 0, 10}}); }, "every clip");
    rejects([] { planEdit(scene(), {{"drop_short", 0, 1}}); }, "shorter than");
    p = one({"fit_speed", 1, 2});
    check(clip(p, "a").speed == 200 && clip(p, "a").picture->range.size() == 48 && start(p, "b") == 48,
          "Speed that fits a length");
    p = one({"fit_speed", 3, 4});
    check(clip(p, "c").speed == 50 && clip(p, "c").picture->range.size() == 96, "Slower to fill time");
    const Source reel{"reel", Rate(), 288, true};
    EditCut beats{applyEdits(Sequence("beats"), Edits{Place{clipFrom("intro", reel, {0, 96})},
                                                      Place{clipFrom("city", reel, {96, 156}, 96)},
                                                      Place{clipFrom("outro", reel, {156, 288}, 156)}})};
    p = one({"fit_speed", 2, 4}, beats);
    const auto& city = clip(p, "city");
    check(city.picture->range.size() == 96 && city.sound->range == city.picture->range &&
              city.sound->end() == 192 && start(p, "outro") == 192 && p.after.length() == 324,
          "A 60-frame scene fitted to four seconds at 24 fps spans exactly 96 frames");
    check(city.frameAt(city.picture->range.first, p.after.rate) == 96 &&
              city.frameAt(city.picture->range.end - 1, p.after.rate) == 155,
          "Rounding must not import images from either adjacent scene");
    check(p.summary.contains("96 frames") && p.summary.contains("trim", Qt::CaseInsensitive),
          "Review states the exact duration and any trim used to achieve it");
    for (int wanted : {16, 19, 29, 43, 59, 61, 67, 92, 97, 117, 153, 199, 240}) {
        const auto plan = one({"fit_speed", 2, double(wanted) / fps}, beats);
        const auto& changed = clip(plan, "city");
        check(changed.lead().range.size() == wanted && changed.sound->range.size() == wanted &&
                  start(plan, "outro") == 96 + wanted &&
                  changed.frameAt(changed.lead().range.first, plan.after.rate) >= 96 &&
                  changed.frameAt(changed.lead().range.end - 1, plan.after.rate) < 156,
              "Bounded rate fitting keeps the reviewed picture and sound duration");
    }
    const auto oneFrame = one({"fit_speed", 4, 215.0 / fps});
    check(clip(oneFrame, "music").sound->range.size() == 215 && start(oneFrame, "c") == 168,
          "A sub-percent audio length edit still takes effect without moving video");
    rejects([&] { planEdit(beats, {{"fit_speed", 2, 2.5}}); }, "already");
    rejects([] { planEdit(scene(), {{"fit_speed", 1, .5}}); }, "25% to 400%");
}
void order() {
    auto p = one({"swap", 1, 3});
    check(start(p, "c") == 0 && start(p, "b") == 48 && start(p, "a") == 120, "Trade places");
    p = one({"swap", 2, 1});
    check(start(p, "b") == 0 && start(p, "a") == 72 && start(p, "c") == 168, "Trade neighbours");
    rejects([] { planEdit(scene(), {{"swap", 1, 4}}); }, "no picture");
    p = one({"duplicate", 2, 2});
    check(p.after.clips.size() == 6 && start(p, "c") == 312 &&
              p.after.at(0, 170)->source == clip(p, "b").source &&
              p.after.at(0, 170)->picture->range == clip(p, "b").picture->range &&
              p.after.at(0, 170)->sound->at == 168 && clip(p, "music").sound->range.size() == 216,
          "Copies follow the clip and push the rest later");
    p = one({"overlay", 3, 1});
    check(clip(p, "c").picture->lane == 1 && start(p, "c") == 0 && clip(p, "c").sound->at == 0 &&
              clip(p, "c").sound->lane != clip(p, "a").sound->lane && start(p, "b") == 96,
          "A cutaway goes over the picture on the next track");
    p = one({"overlay", 1, 2}, [] {
        auto cut = scene();
        cut.sequence = edited(cut, {Trim{"a", {0, 48}, true}});
        return cut;
    }());
    check(start(p, "b") == 0 && start(p, "a") == 0 && clip(p, "a").picture->lane == 1,
          "Its old place closes first");
    rejects([] { planEdit(scene(), {{"overlay", 1, 3}}); }, "longer than");
    p = one({"insert_gap", 2, 1});
    check(start(p, "a") == 0 && start(p, "b") == 120 && start(p, "c") == 192 &&
              clip(p, "b").sound->at == 120 && start(p, "music") == 0,
          "Black before a clip, while the music goes on");
    rejects([] { planEdit(scene(), {{"insert_gap", 4, 1}}); }, "no picture");
}
void moments() {
    auto p = one({"keep_time", 0, 0, 1, 5});
    check(p.after.length() == 96 && start(p, "b") == 72 && !p.after.find("c"), "Keep one stretch");
    rejects([] { planEdit(scene(), {{"keep_time", 0, 0, 0, 9}}); }, "whole film");
    p = one({"mark_cuts"});
    check(p.after.markers == std::vector<int>{96, 168}, "A marker at every cut");
    const auto later = planEdit(scene(), {{"mark_cuts"}, {"remove_pauses", 0, .6}});
    check(later.after.markers == std::vector<int>{60, 72, 144}, "Cuts are marked once they are final");
    p = one({"mark_words", 0, 0, 0, 0, "everyone"});
    check(p.after.markers == std::vector<int>{36}, "Mark what was said");
    auto cut = scene();
    cut.sequence = edited(cut, {Marker{48, true}, Marker{60, true}, Marker{96, true}});
    check(describeCut(cut, "shorter").contains("Markers\n2.00, 2.50, 4.00"),
          "The assistant sees markers");
    p = one({"split_markers"}, cut);
    check(p.after.clips.size() == 6 && p.after.at(0, 50)->picture->range == Span{48, 60},
          "Split a clip at both of its markers");
    p = one({"clear_markers"}, cut);
    check(p.after.markers.empty(), "Clear the markers");
    p = one({"clear_markers", 0, 0, 2.5, 0, "at"}, cut);
    check(p.after.markers == std::vector<int>{48, 96}, "Clear one marker");
    rejects([&] { planEdit(cut, {{"clear_markers", 0, 0, 8, 0, "at"}}); }, "no marker");
    rejects([] { planEdit(scene(), {{"split_markers"}}); }, "no markers");
}
void speech() {
    auto p = one({"mute_words", 0, 0, 0, 0, "um"});
    check(clip(p, "a").mix.volume == std::vector<VolumeKey>{{23, 1}, {24, 0}, {36, 0}, {37, 1}} &&
              p.after.length() == 216 && clip(p, "music").mix == Mix{},
          "Silence a word without moving anything");
    p = one({"mute_words", 0, 0, 0, 0, "Good"});
    check(clip(p, "a").mix.volume.front() == VolumeKey{0, 0}, "Silence the very first word");
    auto cut = scene();
    const auto say = [&](std::vector<const char*> words) {
        cut.speech["movie"].clear();
        for (size_t i = 0; i < words.size(); ++i)
            cut.speech["movie"].push_back(
                {Sample(i * sampleRate / 4), Sample((i + 1) * sampleRate / 4), words[i]});
    };
    const auto left = [&](const Proposal& plan) {
        QString text;
        for (const auto& word : spokenWords(plan.after, cut.speech))
            text += QString::fromStdString(word.text) + " ";
        return text.trimmed();
    };
    say({"I", "I", "I", "think", "we", "should", "we", "should", "go."});
    check(left(one({"remove_repeats"}, cut)) == "I think we should go.", "Stutters and restarts go");
    say({"It", "was", "very", "very", "good.", "Good", "work."});
    rejects([&] { planEdit(cut, {{"remove_repeats"}}); }, "No repeated words");
    // Two microphones hear every word twice. That is one voice, not a stutter.
    auto pair = scene();
    pair.sequence = Sequence("pair");
    const Source camera{"camera", Rate(), 240, true}, recorder{"recorder", Rate(), 240, true};
    pair.sequence = edited(pair, {Place{clipFrom("camera", camera, {0, 240}, 0)},
                                  Place{clipFrom("recorder", recorder, {0, 240}, 0, -1, 1)}});
    pair.speech.clear();
    const std::vector<const char*> line{"We", "opened", "the", "shop"};
    for (size_t i = 0; i < line.size(); ++i)
        for (auto id : {"camera", "recorder"}) {
            const Sample late =
                pair.speech.contains("recorder") && id == std::string("recorder") ? 900 : 0;
            pair.speech[id].push_back(
                {Sample(i) * sampleRate / 2 + late, Sample(i + 1) * sampleRate / 2 + late, line[i]});
        }
    rejects([&] { planEdit(pair, {{"remove_repeats"}}); }, "No repeated words");
    say({"the", "end"});
    cut.speech["movie"].push_back({3 * sampleRate, 3 * sampleRate + sampleRate / 4, "end"});
    rejects([&] { planEdit(cut, {{"remove_repeats"}}); }, "No repeated words");
    rejects([] { planEdit(scene(), {{"caption_style", 0, 125, 0, 0, "size"}}); }, "Show the captions");
    cut = scene();
    cut.sequence = one({"captions", 0, 0, 0, 0, "on"}).after;
    check(one({"caption_style", 0, 125, 0, 0, "size"}, cut).after.captions.size == 125 &&
              !one({"caption_style", 0, 0, 0, 0, "box"}, cut).after.captions.boxed &&
              one({"caption_style", 0, 1, 0, 0, "highlight"}, cut).after.captions.highlight,
          "Size, box and spoken word of the captions");
    rejects([&] { planEdit(cut, {{"caption_style", 0, 300, 0, 0, "size"}}); }, "50% to 200%");
    rejects([&] { planEdit(cut, {{"caption_style", 0, 1, 0, 0, "font"}}); }, "size, box or highlight");
}
void finishing() {
    auto p = one({"hide_jump_cuts", 0, 112});
    const auto zoom = [&](const char* id) { return motionAt(clip(p, id).look, 5).scale; };
    check(zoom("a") == 1 && zoom("b") == 1.12 && zoom("c") == 1, "Every other piece is closer");
    auto cut = scene();
    cut.sequence = edited(cut, {Split{"b", 120, "b2"}});
    p = one({"hide_jump_cuts", 0, 112}, cut);
    check(zoom("b") == 1.12 && zoom("b2") == 1.12 && zoom("c") == 1,
          "A split that continues the shot is not a jump");
    const auto tightened = planEdit(scene(), {{"hide_jump_cuts", 0, 112}, {"cut_time", 0, 0, 1, 2}});
    const auto* rest = tightened.after.at(0, 30);
    check(motionAt(rest->look, 0).scale == 1.12 && motionAt(tightened.after.get("b").look, 0).scale == 1,
          "Jumps made by the same request are hidden too");
    rejects([] { planEdit(scene(), {{"hide_jump_cuts", 0, 300}}); }, "101% to 150%");
    rejects([] { planEdit(scene(), {{"end_sound"}}); }, "already ends");
    cut = scene();
    cut.sequence =
        edited(cut, {Remove{"music"},
                     Place{clipFrom("music", {"song", Rate(), 1000, true, true}, {0, 300}, 0, -1, 2)}});
    p = one({"end_sound", 0, 1}, cut);
    check(p.after.length() == 216 && clip(p, "music").sound->range == Span{0, 216} &&
              clip(p, "music").mix.fadeOut == 24,
          "Sound stops with the last picture");
}
void unusualCuts() {
    // Clip b is heard before it is seen, and blends with clip a.
    auto cut = scene();
    cut.sequence = one({"sound_early", 2, .5}).after;
    cut.sequence = one({"av_crossfade", 2, .25}, cut).after;
    const int seen = cut.sequence.get("b").picture->at, heard = cut.sequence.get("b").sound->at;
    auto p = one({"insert_gap", 2, 1}, cut);
    check(clip(p, "b").picture->at == seen + 24 && clip(p, "b").sound->at == heard + 24 &&
              clip(p, "b").dissolve == 0 && clip(p, "b").mix.crossfade == 0,
          "Sound and picture move together, and there is nothing left to blend with");
    p = one({"swap", 2, 3}, cut);
    check(clip(p, "c").picture->at < clip(p, "b").picture->at &&
              clip(p, "b").picture->at - clip(p, "b").sound->at == seen - heard,
          "A swap keeps sound with its picture");
    rejects([&] { planEdit(cut, {{"swap", 1, 2}}); }, "after its start");
    // A step that stops halfway leaves nothing behind when other steps succeed.
    auto halfway = planEdit(cut, {{"swap", 1, 2}, {"volume", 3, 50}});
    check(halfway.skipped.size() == 1 && halfway.steps.size() == 1 &&
              halfway.after == planEdit(cut, {{"volume", 3, 50}}).after,
          "A change that was left out does not move clips");
    // Separate sound has no main track to push along.
    rejects([] { planEdit(scene(), {{"copy_look", 4, 1}}); }, "no picture");
    p = one({"duplicate", 4});
    check(p.after.clips.size() == 5 && p.after.length() == 432 && start(p, "c") == 168,
          "Repeating music moves no picture");
    p = one({"limit_length", 4, 5});
    check(clip(p, "music").sound->range.size() == 120 && start(p, "c") == 168, "Limit one sound");
    rejects([] { planEdit(scene(), {{"duplicate", 1, 21}}); }, "20 copies");
    rejects([] { planEdit(scene(), {{"copy_sound", 0, 0}}); }, "other clip");
    // A sound that only starts after the picture has ended goes away.
    cut = scene();
    cut.sequence =
        edited(cut, {Place{clipFrom("late", {"song", Rate(), 1000, true, true}, {0, 24}, 230, -1, 3)}});
    p = one({"end_sound"}, cut);
    check(!p.after.find("late") && p.after.length() == 216 && p.after.find("music"), "Late sound goes");
    // A second cutaway at the same place needs another track.
    cut = scene();
    cut.sequence = one({"overlay", 3, 1}).after;
    p = one({"overlay", 2, 1}, cut);
    check(clip(p, "c").picture->lane == 1 && clip(p, "b").picture->lane == 2 && start(p, "b") == 0,
          "Cutaways stack");
    // Moments follow their footage when clips change first.
    cut = scene();
    cut.sequence = edited(cut, {Marker{120, true}});
    const auto shifted = planEdit(cut, {{"split_markers"}, {"trim_end", 1, 1}});
    check(shifted.after.at(0, 96)->picture->at == 96 &&
              shifted.after.at(0, 96)->picture->range.first == 224,
          "A marker splits the moment it was put on");
    // Every one of these would change a picture on a track that is locked.
    cut.sequence = edited(cut, {AdjustLook{"a", Look{.exposure = .5, .motion = {}}}});
    cut.sequence = edited(cut, {Lock{Lane::Video, true}});
    for (const auto& step : EditSteps{{"copy_look", 2, 1},
                                      {"swap", 1, 2},
                                      {"overlay", 3, 1},
                                      {"insert_gap", 2, 1},
                                      {"limit_length", 2, 1},
                                      {"fit_speed", 2, 1.5},
                                      {"drop_short", 0, 2.5},
                                      {"duplicate", 2, 1},
                                      {"keep_time", 0, 0, 1, 3},
                                      {"split_markers"},
                                      {"hide_jump_cuts", 0, 112}})
        rejects([&] { planEdit(cut, {step}); }, "locked");
}
} // namespace
int main() {
    return runTests([] {
        clips();
        film();
        together();
        matching();
        pacing();
        order();
        moments();
        speech();
        finishing();
        unusualCuts();
        replies();
        words();
        sameVocabulary();
        fullTools();
    });
}
