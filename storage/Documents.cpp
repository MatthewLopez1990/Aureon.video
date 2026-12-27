#include "Project.hpp"
#include "Sqlite.hpp"
#include <QRegularExpression>

namespace aureon {
namespace {
void validateKey(const std::string& key) {
    static const QRegularExpression format("^[a-z][a-z0-9_-]{0,63}$");
    if (!format.match(QString::fromStdString(key)).hasMatch())
        throw std::invalid_argument("Invalid project document name.");
}
} // namespace
Document Project::document(const std::string& key) const {
    validateKey(key);
    if (legacy())
        return {key, 0, {}};
    sql::Statement row(database(), "SELECT version,body FROM documents WHERE key=?");
    row.bind(1, key);
    if (!row.row())
        return {key, 0, {}};
    auto version = row.number(0);
    if (version < 1 || version >= std::numeric_limits<Revision>::max())
        throw std::runtime_error("Invalid document revision.");
    return {key, version, row.text(1)};
}
void Project::put(const std::vector<Document>& documents) {
    writable();
    sql::Transaction transaction(database());
    writeDocuments(documents);
    transaction.commit();
}
void Project::writeDocuments(const std::vector<Document>& documents) {
    for (const auto& doc : documents) {
        if (document(doc.key).version != doc.version)
            throw std::invalid_argument("The project document changed. Reopen it before saving.");
        if (doc.body.size() > 4 * 1024 * 1024 || doc.body.find('\0') != std::string::npos)
            throw std::invalid_argument("Project document is too large or invalid.");
        sql::Statement upsert(database(), "INSERT INTO documents VALUES(?,?,?) ON CONFLICT(key) DO "
                                          "UPDATE SET version=excluded.version,body=excluded.body");
        upsert.bind(1, doc.key);
        upsert.bind(2, doc.version + 1);
        upsert.bind(3, doc.body);
        upsert.run();
    }
}
} // namespace aureon
