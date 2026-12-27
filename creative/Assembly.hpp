#pragma once
#include "Assistant.hpp"

namespace aureon::creative {
struct Beat {
    QString shot, name, take;
    int revision, first, frames;
    bool shortened, earlier;
};
struct Assembly {
    Id sequence;
    Revision base, book;
    Rate rate;
    QList<Beat> shots;
    int length = 0;
    bool winterAvailable = false, illustrateWinter = false;
};
Assembly planAssembly(const ProjectView&, const Book&);
Command buildAssembly(Project&, const Assembly&, const media::Engine&, const media::Work&);
} // namespace aureon::creative
