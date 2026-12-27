#pragma once
#include "Book.hpp"
#include "media/Engine.hpp"
#include "storage/Project.hpp"

namespace aureon::creative {
Book exampleBook(const QString& folder, const ProjectView& view, const QString& resources);
ProjectView insertExample(Project& project, const media::Engine& engine, const QString& root,
                          const media::Work& work);
} // namespace aureon::creative
