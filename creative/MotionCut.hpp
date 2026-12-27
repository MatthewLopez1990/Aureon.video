#pragma once
#include "MotionRecipe.hpp"
#include "core/edit/Sequence.hpp"

namespace aureon::creative {
// A shaped Motion Studio take expanded into its visible beats, in the cut's frame rate.
Edits motionCut(const Sequence& sequence, const Clip& take, const MotionRecipe& recipe);
} // namespace aureon::creative
