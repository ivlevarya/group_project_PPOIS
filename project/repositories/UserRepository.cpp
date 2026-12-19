#include "UserRepositiry.h"
#include "../models/User.h"
#include "../database/Database.h"
#include "../external/sqlite/sqlite3.h"
#include "PatientRepository.h"
#include "../models/Patient.h"

#include <stdexcept>
#include <memory>
#include <string>
#include <optional>
#include <cstdint>

namespace {
    using Statement = std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)>;

    void checkResult(sqlite3* db, int result, int expected = SQLITE_OK) {
        if (result != expected) {
            throw std::runtime_error(sqlite3_errmsg(db));
        }
    }

    Statement prepareStatement(sqlite3* db, const char* sql) {
        sqlite3_stmt* statement = nullptr;
        checkResult(db, sqlite3_prepare_v2(db, sql, -1, &statement, nullptr));
        return Statement(statement, sqlite3_finalize);
    }

    std::optional<std::string> readOptionalText(sqlite3_stmt* statement, int column) {
        const auto* text = sqlite3_column_text(statement, column);
        if (!text) return std::nullopt;
        return std::string(reinterpret_cast<const char*>(text));
    }

    int bindOptionalText(sqlite3_stmt* statement, int index, const std::optional<std::string>& value) {
        return value ? sqlite3_bind_text(statement, index, value->c_str(), -1, SQLITE_TRANSIENT)
                     : sqlite3_bind_null(statement, index);
    }
}

UserRepository::UserRepository(Database& database) : database(database) {}

std::int64_t UserRepository::addUser(const User& user){
    sqlite3* db = database.getConnection();

    const char* sql = "INSERT INTO users (first_name, last_name, email, password_hash, middle_name) "
        "VALUES (?, ?, ?, ?, ?);";

    sqlite3_stmt* statement = nullptr;

    int result = sqlite3_prepare_v2(db, sql, -1, &statement, nullptr);

    if (result != SQLITE_OK) {
        sqlite3_finalize(statement);
        throw std::runtime_error(sqlite3_errmsg(db));
    }


    result = sqlite3_bind_text(statement, 1, user.getFirstName().c_str(), -1, SQLITE_TRANSIENT);

    if (result == SQLITE_OK) {
        result = sqlite3_bind_text(statement, 2, user.getLastName().c_str(), -1, SQLITE_TRANSIENT);
    }

    if (result == SQLITE_OK) {
        result = sqlite3_bind_text(statement, 3, user.getEmail().c_str(), -1, SQLITE_TRANSIENT);
    }

    if (result == SQLITE_OK) {
        result = sqlite3_bind_text(statement, 4, user.getPasswordHash().c_str(), -1, SQLITE_TRANSIENT);
    }

    if (result == SQLITE_OK) {
        result = bindOptionalText(statement, 5, user.getName().middleName);
    }

    if (result != SQLITE_OK) {
        std::string error = sqlite3_errmsg(db);
        sqlite3_finalize(statement);
        throw std::runtime_error(error);
    }

    result = sqlite3_step(statement);

    if (result != SQLITE_DONE) {
        std::string error = sqlite3_errmsg(db);
        sqlite3_finalize(statement);
        throw std::runtime_error(error);
    }

    std::int64_t userId = sqlite3_last_insert_rowid(db);

    sqlite3_finalize(statement);

    return userId;
}


std::optional<UserWithId> UserRepository::getUserByEmail(const std::string& email) {
    sqlite3* db = database.getConnection();

    const char* sql = "SELECT id, first_name, last_name, email, password_hash, middle_name FROM users WHERE email = ?;";

    sqlite3_stmt* statement = nullptr;

    int result = sqlite3_prepare_v2(db, sql, -1, &statement, nullptr);

    if (result != SQLITE_OK) {
        sqlite3_finalize(statement);
        throw std::runtime_error(sqlite3_errmsg(db));
    }

    result = sqlite3_bind_text(statement, 1, email.c_str(), -1, SQLITE_TRANSIENT);

    if (result != SQLITE_OK) {
        std::string error = sqlite3_errmsg(db);
        sqlite3_finalize(statement);
        throw std::runtime_error(error);
    }

    result = sqlite3_step(statement);

    if (result == SQLITE_DONE) {
        sqlite3_finalize(statement);
        return std::nullopt;
    }

    if (result != SQLITE_ROW) {
        std::string error = sqlite3_errmsg(db);
        sqlite3_finalize(statement);
        throw std::runtime_error(error);
    }

    try {
        std::int64_t id = sqlite3_column_int64(statement, 0);

        std::string firstName = reinterpret_cast<const char*>(sqlite3_column_text(statement, 1));

        std::string lastName = reinterpret_cast<const char*>(sqlite3_column_text(statement, 2));

        std::string userEmail = reinterpret_cast<const char*>(sqlite3_column_text(statement, 3));

        std::string passwordHash = reinterpret_cast<const char*>(sqlite3_column_text(statement, 4));

        UserWithId resultUser{id, User(firstName, lastName, userEmail, passwordHash, readOptionalText(statement, 5))};

        sqlite3_finalize(statement);

        return resultUser;
    }
    catch (...) {
        sqlite3_finalize(statement);
        throw;
    }
}

std::optional<PersonName> UserRepository::getNameById(std::int64_t id) {
    sqlite3* db = database.getConnection();
    auto statement = prepareStatement(db, "SELECT first_name, last_name, middle_name FROM users WHERE id = ?;");
    checkResult(db, sqlite3_bind_int64(statement.get(), 1, id));
    const auto result = sqlite3_step(statement.get());
    if (result == SQLITE_DONE) return std::nullopt;
    checkResult(db, result, SQLITE_ROW);
    return PersonName{*readOptionalText(statement.get(), 0), *readOptionalText(statement.get(), 1),
                    readOptionalText(statement.get(), 2)};
}

void UserRepository::updateName(std::int64_t id, const PersonName& name) {
    name.validate();

    sqlite3* db = database.getConnection();
    auto statement = prepareStatement(db, "UPDATE users SET first_name = ?, last_name = ?, middle_name = ? WHERE id = ?;");
    checkResult(db, sqlite3_bind_text(statement.get(), 1, name.firstName.c_str(), -1, SQLITE_TRANSIENT));
    checkResult(db, sqlite3_bind_text(statement.get(), 2, name.lastName.c_str(), -1, SQLITE_TRANSIENT));
    checkResult(db, bindOptionalText(statement.get(), 3, name.middleName));
    checkResult(db, sqlite3_bind_int64(statement.get(), 4, id));
    checkResult(db, sqlite3_step(statement.get()), SQLITE_DONE);
}


std::int64_t UserRepository::registerUserWithPatient(const User& user) {

    sqlite3* db = database.getConnection();

    int result = sqlite3_exec(
        db, "BEGIN IMMEDIATE;", nullptr, nullptr, nullptr
    );

    if (result != SQLITE_OK) {
        throw std::runtime_error(sqlite3_errmsg(db));
    }

    try {
        std::int64_t userId = addUser(user);

        Patient patient(
            user.getName().fullName(),
            std::nullopt,
            std::nullopt,
            std::nullopt,
            true
        );

        PatientRepository patientRepository(database);

        patientRepository.addPatient(patient, userId);

        result = sqlite3_exec(
            db, "COMMIT;", nullptr, nullptr, nullptr
        );

        if (result != SQLITE_OK) {
            throw std::runtime_error(sqlite3_errmsg(db));
        }

        return userId;
    }
    catch (...) {
        sqlite3_exec(
            db, "ROLLBACK;", nullptr, nullptr, nullptr
        );

        throw;
    }
}


std::optional<std::string> UserRepository::getPasswordHashById(std::int64_t id) {
    auto* db = database.getConnection();
    auto statement = prepareStatement(db, "SELECT password_hash FROM users WHERE id = ?;");
    checkResult(db, sqlite3_bind_int64(statement.get(), 1, id));
    const int result = sqlite3_step(statement.get());
    if (result == SQLITE_DONE) return std::nullopt;
    checkResult(db, result, SQLITE_ROW);
    return readOptionalText(statement.get(), 0);
}

bool UserRepository::updatePasswordHash(std::int64_t id, const std::string& expectedHash,
                                        const std::string& newHash) {
    auto* db = database.getConnection();
    auto statement = prepareStatement(db, "UPDATE users SET password_hash = ? WHERE id = ? AND password_hash = ?;");
    checkResult(db, sqlite3_bind_text(statement.get(), 1, newHash.c_str(), -1, SQLITE_TRANSIENT));
    checkResult(db, sqlite3_bind_int64(statement.get(), 2, id));
    checkResult(db, sqlite3_bind_text(statement.get(), 3, expectedHash.c_str(), -1, SQLITE_TRANSIENT));
    checkResult(db, sqlite3_step(statement.get()), SQLITE_DONE);
    return sqlite3_changes(db) == 1;
}

bool UserRepository::deleteAccount(std::int64_t id, const std::string& expectedHash) {
    Database::Transaction transaction(database, Database::TransactionMode::Write);
    const auto actualHash = getPasswordHashById(id);
    if (!actualHash || *actualHash != expectedHash) return false;

    auto* db = database.getConnection();
    // Patient-owned data is removed by foreign-key cascades before removing the account.
    auto patients = prepareStatement(db, "DELETE FROM patients WHERE user_id = ?;");
    checkResult(db, sqlite3_bind_int64(patients.get(), 1, id));
    checkResult(db, sqlite3_step(patients.get()), SQLITE_DONE);
    auto user = prepareStatement(db, "DELETE FROM users WHERE id = ?;");
    checkResult(db, sqlite3_bind_int64(user.get(), 1, id));
    checkResult(db, sqlite3_step(user.get()), SQLITE_DONE);
    transaction.commit();
    return true;
}
