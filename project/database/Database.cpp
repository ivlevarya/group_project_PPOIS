#include "Database.h"
#include "../external/sqlite/sqlite3.h"

#include <stdexcept>
#include <string>

Database::Database(const std::string& path) : connection(nullptr) {
    int result = sqlite3_open_v2(path.c_str(), &connection, SQLITE_OPEN_READWRITE, nullptr);

    if (result != SQLITE_OK) {
        std::string message = connection ? sqlite3_errmsg(connection) : "Unknown SQLite error";

        if (connection != nullptr) {
            sqlite3_close(connection);
            connection = nullptr;
        }

        throw std::runtime_error("Database connection error: " + message);
    }
    sqlite3_busy_timeout(connection, 5000);


    int pragmaResult = sqlite3_exec(connection, "PRAGMA foreign_keys = ON;", nullptr, nullptr, nullptr);

    if (pragmaResult != SQLITE_OK) {
        std::string message = sqlite3_errmsg(connection);

        sqlite3_close(connection);
        connection = nullptr;

        throw std::runtime_error("Failed to enable foreign keys: " + message);
    }

}

Database::~Database()
{
    if (connection != nullptr) {
        sqlite3_close(connection);
    }
}

sqlite3* Database::getConnection() const {
    return connection;
}

Database::Transaction::Transaction(Database& database, TransactionMode mode) : database(database) {
    sqlite3* connection = database.getConnection();
    const char* sql = mode == TransactionMode::Write ? "BEGIN IMMEDIATE;" : "BEGIN;";
    if (sqlite3_exec(connection, sql, nullptr, nullptr, nullptr) != SQLITE_OK) {
        throw std::runtime_error(sqlite3_errmsg(connection));
    }
}

Database::Transaction::~Transaction() {
    if (!committed) {
        sqlite3_exec(database.getConnection(), "ROLLBACK;", nullptr, nullptr, nullptr);
    }
}

void Database::Transaction::commit() {
    sqlite3* connection = database.getConnection();
    if (sqlite3_exec(connection, "COMMIT;", nullptr, nullptr, nullptr) != SQLITE_OK) {
        throw std::runtime_error(sqlite3_errmsg(connection));
    }
    committed = true;
}
