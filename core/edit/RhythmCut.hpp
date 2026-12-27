#pragma once
#include "Sequence.hpp"

namespace aureon {
// A zero tempo means use the supplied timeline hits. The phase offset is in beats, not frames.
std::vector<int> beatGrid(Span range, Rate rate, double bpm, int every, int offset,
                          const std::vector<int>& hits);
Edits rhythmCover(const Sequence&, Span range, const std::vector<int>& beats,
                  const std::vector<Source>& files, const Id& prefix);
Edits rhythmSplit(const Sequence&, const Id& clip, const std::vector<int>& beats, const Id& prefix);
} // namespace aureon
