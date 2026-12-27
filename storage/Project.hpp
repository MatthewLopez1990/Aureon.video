#pragma once
#include "core/project/ProjectView.hpp"
#include <QString>
#include <memory>

namespace aureon {
namespace sql {
class Database;
}
// Owned and used by the project worker. Copies of the committed view cross the UI boundary.
class Project final {
  public:
    static std::unique_ptr<Project> create(const QString& folder, const QString& title);
    static std::unique_ptr<Project> open(const QString& folderOrDatabase);
    ~Project();
    Project(const Project&) = delete;
    Project& operator=(const Project&) = delete;
    // Create a verified database snapshot in an empty staging directory. Return the original
    // locations for the media copy worker. Only the new database receives portable paths.
    static Library stageSnapshot(const QString& source, const QString& stage, bool recovery);
    ProjectView read() const;
    ProjectView dispatch(const Command& command);
    ProjectView registerFile(const MediaFile&, const std::vector<Document>& changes = {});
    ProjectView switchSequence(const Id& id);
    Document document(const std::string& key) const;
    void put(const std::vector<Document>&);
    void save() const;
    void relocate(const std::map<Id, QString>& verified);
    QString folder() const;

  private:
    const sql::Database& database() const;
    void writable() const;
    void writeDocuments(const std::vector<Document>&);
    bool legacy() const;
    struct Store;
    explicit Project(std::unique_ptr<Store>);
    std::unique_ptr<Store> store;
};
Id newId();
void validateFile(const MediaFile&);
} // namespace aureon
