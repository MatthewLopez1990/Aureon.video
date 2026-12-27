#pragma once
#include "core/edit/Sequence.hpp"
#include <map>

namespace aureon {
enum class Origin { Link, Copy, Sample };
struct MediaFile {
    Source source;
    std::string digest;
    std::string name;
    std::string locator;
    Origin origin;
    int width;
    int height;
    std::string streamInfo;
    bool operator==(const MediaFile&) const = default;
};
using Library = std::map<Id, MediaFile>;
struct Undo {};
struct Redo {};
struct Draft {
    Id id;
    std::string label;
    Edits edits;
    bool freshTimeline = false;
};
using Operation = std::variant<Edits, Undo, Redo, Draft>;
struct Command {
    Id sequence;
    Revision base;
    Operation operation;
    std::vector<MediaFile> incoming;
};
struct SequenceName {
    Id id;
    std::string title;
};
struct ProjectView {
    Id id;
    std::string name;
    Sequence sequence;
    std::optional<MediaFile> media; // First source for the direct, single-clip path.
    bool canUndo;
    bool canRedo;
    bool readOnly;
    Library library;
    std::vector<SequenceName> sequences;
    Command command(Operation action, std::optional<MediaFile> file = {}) const {
        Command cmd{sequence.id, sequence.revision, std::move(action), {}};
        if (file)
            cmd.incoming.push_back(std::move(*file));
        return cmd;
    }
};
struct Document {
    std::string key;
    Revision version;
    std::string body;
};
} // namespace aureon
