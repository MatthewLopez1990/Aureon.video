#pragma once
#include <QString>
#include <sqlite3.h>
#include <stdexcept>
#include <string>

namespace aureon::sql {
class Database {
  public:
    explicit Database(const QString& path, int flags);
    ~Database() { sqlite3_close_v2(handle); }
    Database(const Database&) = delete;
    Database& operator=(const Database&) = delete;
    void exec(const char* text) const;
    void backup(const QString& path) const;
    sqlite3* get() const { return handle; }

  private:
    sqlite3* handle = nullptr;
};

class Statement {
  public:
    Statement(const Database& db, const char* text);
    ~Statement() { sqlite3_finalize(handle); }
    Statement(const Statement&) = delete;
    Statement& operator=(const Statement&) = delete;
    void bind(int index, int64_t value);
    void bind(int index, const std::string& value);
    bool row();
    void run();
    std::string text(int index) const;
    int64_t number(int index) const;
    int integer(int index) const;
    bool isNull(int index) const { return sqlite3_column_type(handle, index) == SQLITE_NULL; }

  private:
    sqlite3_stmt* handle = nullptr;
};

class Transaction {
  public:
    explicit Transaction(const Database& db, bool write = true) : database(db) {
        database.exec(write ? "BEGIN IMMEDIATE" : "BEGIN");
    }
    ~Transaction() {
        if (!committed)
            sqlite3_exec(database.get(), "ROLLBACK", nullptr, nullptr, nullptr);
    }
    Transaction(const Transaction&) = delete;
    Transaction& operator=(const Transaction&) = delete;
    void commit() {
        database.exec("COMMIT");
        committed = true;
    }

  private:
    const Database& database;
    bool committed = false;
};
} // namespace aureon::sql
