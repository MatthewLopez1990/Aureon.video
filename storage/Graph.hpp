#pragma once
#include "Sqlite.hpp"
#include "core/project/ProjectView.hpp"
namespace aureon::sql {
void writeGraph(const Database&, int64_t state, const Sequence& sequence);
bool readGraph(const Database&, int64_t state, Sequence& sequence, const Library& files);
} // namespace aureon::sql
