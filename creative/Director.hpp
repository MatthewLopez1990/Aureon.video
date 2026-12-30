#pragma once
#include "Book.hpp"
#include "ClipReports.hpp"
#include "Score.hpp"
#include "core/edit/Montage.hpp"
#include "providers/Subscriptions.hpp"

namespace aureon::creative {
enum class Pace { Story, Highlights, Dialogue };
// What a filmmaker asked for, and what the project already knows about its story.
struct Assignment {
    QString brief, story;
    Pace pace = Pace::Story;
    int seconds = 0;
    bool keepShots = false; // Only joins and sound may change.
    bool score = false;     // One score will replace the music inside the shots.
    bool logo = false;
};
// One shot to edit. Everything said about it counts seconds from the start of `shown`, the stretch
// of its recording that is watched and heard. Picture choices stay inside `used`.
struct Rush {
    Clip clip;
    media::PreviewPtr picture, sound;
    Span shown, used;
    QString name = {}, note = {}, scene = {};
    std::vector<Spoken> words = {}; // In frames of the clip's picture.
};
// Music, narration, overlays and graphics that stay with the shot they were placed on.
struct Rider {
    Clip clip;
    int take = -1; // -1 follows the whole film.
    int frame = 0; // The picture frame it starts on, or the program frame when it follows the film.
};
struct Titled {
    GraphicLayer layer;
    int take = 0, frame = 0;
};
struct Dailies {
    Rate rate;
    std::vector<Rush> takes;
    std::vector<Rider> riders = {};
    std::vector<Titled> layers = {};
    int length = 0; // Of the cut it came from.
};
struct ShotNote {
    QString name, note, scene;
};
using ShotNotes = std::map<Id, ShotNote>; // By source.
// What the production already says about its footage.
ShotNotes notesFrom(const Book&);
Dailies gather(const Sequence&, const Speech&, const media::PreviewMap&, const ShotNotes&,
               bool keepShots, const media::Work&);

struct Stretch {
    double from = 0, to = 0; // Seconds in the shot.
    bool operator==(const Stretch&) const = default;
};
enum class Role { Voice, Effect, Bed, Silent };
struct Watched {
    QString sees, hears, flaws, look;
    std::vector<Stretch> speech = {};
    bool music = false;
};
struct Choice {
    int take = 0;
    double in = 0, out = 0;
    Join join = Join::Cut;
    double joinSeconds = 0;
    Role role = Role::Bed;
    double lead = 0, tail = 0;
    bool slip = false;
    double level = 0; // dB
    std::vector<Stretch> hush = {}, keep = {};
    QString title = {};
    bool logo = false;
    QString why = {};
};
struct Return {
    int take = 0, cut = 0;
    Stretch heard;
    double offset = 0, level = 0, fadeIn = 0, fadeOut = 0;
};
struct EditPlan {
    QString plan;
    double fadeUp = 0, fadeDown = 0;
    std::vector<Watched> log; // One for each take.
    std::vector<Choice> cuts;
    std::vector<Return> echoes = {};
};
QJsonObject planSchema(bool review);
QString planInstructions(const Assignment&, bool review);
// Numbered shots: what each one is called, a dozen of its frames, and its sound.
QList<providers::Exhibit> showTakes(const Dailies&, const media::Work&);
// The assembled film, for a second look: frames around every join, and the finished sound.
QList<providers::Exhibit> showCut(const Dailies&, const EditPlan&, const Sequence&, const media::PreviewMap&,
                     const media::Work&);
EditPlan readPlan(const QByteArray&, const Dailies&, const Assignment&);
EditPlan revisePlan(const QByteArray&, const EditPlan& first, const Dailies&, const Assignment&);
QString describePlan(const EditPlan&, const Dailies&);
// A careful plan made on this computer, from the story, the words and the pictures themselves.
EditPlan localPlan(const Dailies&, const Assignment&, const media::Work&);
Montage arrange(const Dailies&, const EditPlan&, const Assignment&);
// Everything the new sequence holds. Clip ids are new; sound is balanced and looks are matched.
Edits stage(const Dailies&, const EditPlan&, const Assignment&, const Sequence& original,
            const std::string& logo = {});
// An empty sequence with the shape and speed of the original, as a new edit starts out.
Sequence blankFrom(const Sequence& original);
// A new cut from a plan: placed, balanced and matched, ready to be saved.
Edits produce(const Dailies&, const EditPlan&, const Assignment&, const Sequence& original,
              const media::PreviewMap&, const std::string& logo, const media::Work&);
providers::SdkRequest askForPlan(const Dailies&, const Assignment&, const QString& binding, const media::Work&);
providers::SdkRequest askForReview(const Dailies&, const Assignment&, const EditPlan&, const Sequence& cut,
                                   const media::PreviewMap&, const QString& binding, const media::Work&);
// The pictures of a cut made here, one after another.
std::vector<Clip> shotsOf(const Sequence& cut);
// When the cut's own words are heard, in seconds of the film.
std::vector<std::pair<double, double>> linesSaid(const Sequence&, const Speech&);
// What a composer needs to know about a finished film. `shots` holds one clip for each cut of the plan.
Commission commissionFor(const Dailies&, const EditPlan&, const std::vector<Clip>& shots, const Sequence& film,
                         const Speech&);
QByteArray showFilm(const Dailies&, const EditPlan&, const std::vector<Clip>& shots, const media::Work&);
// The finished mix, or nothing when it is too long to send.
QByteArray hearFilm(const Sequence&, const media::PreviewMap&, const media::Work&);
// Shots that share a place are matched to each other, never to a different scene.
Edits matchLooks(const Sequence&, const std::map<Id, QString>& looks, const media::PreviewMap&,
                 const media::Work&);
} // namespace aureon::creative
