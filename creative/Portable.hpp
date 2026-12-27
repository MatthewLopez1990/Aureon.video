#pragma once
#include "media/Engine.hpp"
#include "storage/Project.hpp"
namespace aureon::creative {
// Both operations publish a new folder. An interrupted transfer never replaces the user's project.
void collectProject(const Project& project, const QString& destination, const media::Work& work);
void recoverProject(const QString& folder, const QString& destination, const media::Work& work);
} // namespace aureon::creative
