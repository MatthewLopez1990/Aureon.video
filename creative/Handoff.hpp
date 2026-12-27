#pragma once
#include "core/project/ProjectView.hpp"
#include <QByteArray>
#include <QString>

namespace aureon::creative {
// The cut as a file for another person or program. Formats: edl, otio, clips, markers, chapters, media
// and review. An EDL or chapter list that cannot describe the cut exactly is refused with the reason.
// An OpenTimelineIO file carries every track, and lists what it had to leave out under
// metadata.aureon.warnings. Files name media by file name or by its place inside the project, never by a
// path on this device.
QByteArray handoff(const ProjectView& view, const QString& format);
} // namespace aureon::creative
