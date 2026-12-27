#pragma once
#include "Sqlite.hpp"
#include "core/project/ProjectView.hpp"
namespace aureon::sql {
void insertMedia(const Database&, const MediaFile&);
MediaFile readMedia(const Database&, const Id&);
} // namespace aureon::sql
