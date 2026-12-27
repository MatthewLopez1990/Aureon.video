#pragma once
#include "Sequence.hpp"

namespace aureon {
// Edits that change what is seen around a cut and never the length of the cut.
//   Slip     the clip stays in place and shows another stretch of its source.
//   Slide    the clip keeps its frames and moves between its two neighbors, which give way.
//   RollIn   the cut at the start of the clip moves.
//   RollOut  the cut at the end of the clip moves.
enum class TrimMode { Slip, Slide, RollIn, RollOut };

// The least and greatest delta that precisionTrim accepts, in timeline frames. Zero is always inside.
struct TrimRange {
    int minimum, maximum;
    bool operator==(const TrimRange&) const = default;
};
TrimRange trimLimits(const Sequence&, const Id&, TrimMode);

// A positive slip shows later source frames. A positive slide or roll moves the cut later.
// The edits are checked against the sequence, so they apply to this revision as one undo step.
Edits precisionTrim(const Sequence&, const Id&, TrimMode, int delta);
} // namespace aureon
