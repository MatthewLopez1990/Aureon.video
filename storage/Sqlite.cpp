#include "Sqlite.hpp"
#include <limits>

namespace aureon::sql {
namespace {
void success(int result, sqlite3* database) {
    if (result == SQLITE_OK)
        return;
    const auto detail = sqlite3_extended_errcode(database);
    if ((detail & 255) == SQLITE_IOERR) {
        throw std::runtime_error("The project drive couldn't complete a save or read. Check the drive "
                                 "and available space, then retry. SQLite " +
                                 std::to_string(detail) + " (system " +
                                 std::to_string(sqlite3_system_errno(database)) + ").");
    }
    throw std::runtime_error(std::string("Project database error. ") + sqlite3_errmsg(database));
}
} // namespace
Database::Database(const QString& path, int flags) {
    const int status =
        sqlite3_open_v2(path.toUtf8().constData(), &handle, flags | SQLITE_OPEN_NOFOLLOW, nullptr);
    if (status != SQLITE_OK) {
        const std::string reason = sqlite3_errmsg(handle);
        sqlite3_close_v2(handle);
        throw std::runtime_error("Could not open the project. " + reason);
    }
    sqlite3_busy_timeout(handle, 1500);
    sqlite3_db_config(handle, SQLITE_DBCONFIG_DEFENSIVE, 1, nullptr);
    sqlite3_db_config(handle, SQLITE_DBCONFIG_TRUSTED_SCHEMA, 0, nullptr);
    sqlite3_db_config(handle, SQLITE_DBCONFIG_ENABLE_FKEY, 1, nullptr);
    sqlite3_limit(handle, SQLITE_LIMIT_LENGTH, 8 * 1024 * 1024);
    sqlite3_limit(handle, SQLITE_LIMIT_ATTACHED, 0);
}
void Database::exec(const char* text) const {
    success(sqlite3_exec(handle, text, nullptr, nullptr, nullptr), handle);
}
void Database::backup(const QString& path) const {
    Database destination(path, SQLITE_OPEN_CREATE | SQLITE_OPEN_READWRITE);
    auto* work = sqlite3_backup_init(destination.get(), "main", handle, "main");
    if (!work)
        throw std::runtime_error("Cannot start a project backup.");
    const int result = sqlite3_backup_step(work, -1);
    const int finished = sqlite3_backup_finish(work);
    success(finished, destination.get());
    if (result != SQLITE_DONE)
        throw std::runtime_error("The backup could not be completed.");
}

Statement::Statement(const Database& db, const char* text) {
    success(sqlite3_prepare_v2(db.get(), text, -1, &handle, nullptr), db.get());
}
void Statement::bind(int index, int64_t value) {
    success(sqlite3_bind_int64(handle, index, value), sqlite3_db_handle(handle));
}
void Statement::bind(int index, const std::string& value) {
    success(sqlite3_bind_text(handle, index, value.data(), int(value.size()), SQLITE_TRANSIENT),
            sqlite3_db_handle(handle));
}
bool Statement::row() {
    const int result = sqlite3_step(handle);
    if (result == SQLITE_ROW)
        return true;
    if (result != SQLITE_DONE)
        success(result, sqlite3_db_handle(handle));
    return false;
}
void Statement::run() {
    if (row())
        throw std::runtime_error("Unexpected database result.");
}
std::string Statement::text(int index) const {
    if (sqlite3_column_type(handle, index) != SQLITE_TEXT)
        throw std::runtime_error("Invalid project text.");
    const auto* data = reinterpret_cast<const char*>(sqlite3_column_text(handle, index));
    if (!data)
        throw std::runtime_error("Could not read project text.");
    std::string value(data, sqlite3_column_bytes(handle, index));
    if (value.find('\0') != std::string::npos)
        throw std::runtime_error("Invalid project text.");
    return value;
}
int64_t Statement::number(int index) const {
    if (sqlite3_column_type(handle, index) != SQLITE_INTEGER)
        throw std::runtime_error("Invalid project number.");
    return sqlite3_column_int64(handle, index);
}
int Statement::integer(int index) const {
    const auto value = number(index);
    if (value < std::numeric_limits<int>::min() || value > std::numeric_limits<int>::max())
        throw std::runtime_error("Project number out of range.");
    return int(value);
}
} // namespace aureon::sql
