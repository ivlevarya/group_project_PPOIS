#include "PatientRepository.h"
#include "../database/Database.h"
#include "../external/sqlite/sqlite3.h"

#include <memory>
#include <stdexcept>
#include <string>

namespace {
    int bindProfileName(sqlite3_stmt* statement, int index, const std::optional<PersonName>& name) {
        const char* parts[] = {
            name ? name->firstName.c_str() : nullptr,
            name ? name->lastName.c_str() : nullptr,
            name && name->middleName ? name->middleName->c_str() : nullptr
        };
        for (const auto* part : parts) {
            const auto result = sqlite3_bind_text(statement, index++, part, -1, SQLITE_TRANSIENT);
            if (result != SQLITE_OK) return result;
        }
        return SQLITE_OK;
    }

    std::optional<PersonName> readProfileName(sqlite3_stmt* statement, int column) {
        const auto* first = reinterpret_cast<const char*>(sqlite3_column_text(statement, column));
        const auto* last = reinterpret_cast<const char*>(sqlite3_column_text(statement, column + 1));
        if (!first || !last) return std::nullopt;
        const auto* middle = reinterpret_cast<const char*>(sqlite3_column_text(statement, column + 2));
        return PersonName{first, last, middle ? std::optional<std::string>(middle) : std::nullopt};
    }
}

PatientRepository::PatientRepository(Database& database) : database(database) {}


bool PatientRepository::belongsToUser(std::int64_t patientId, std::int64_t userId) const {
    sqlite3* db = database.getConnection();
    sqlite3_stmt* rawStatement = nullptr;
    const char* sql = "SELECT 1 FROM patients WHERE id = ? AND user_id = ?;";
    if (sqlite3_prepare_v2(db, sql, -1, &rawStatement, nullptr) != SQLITE_OK) {
        throw std::runtime_error(sqlite3_errmsg(db));
    }

    std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)> statement(rawStatement, sqlite3_finalize);
    if (sqlite3_bind_int64(statement.get(), 1, patientId) != SQLITE_OK ||
        sqlite3_bind_int64(statement.get(), 2, userId) != SQLITE_OK) {
        throw std::runtime_error(sqlite3_errmsg(db));
    }

    const int result = sqlite3_step(statement.get());
    if (result != SQLITE_ROW && result != SQLITE_DONE) {
        throw std::runtime_error(sqlite3_errmsg(db));
    }
    return result == SQLITE_ROW;
}

std::int64_t PatientRepository::addPatient(const Patient& patient, std::int64_t userId) {
    sqlite3* db = database.getConnection();

    const char* sql =
        "INSERT INTO patients (name, birth_date, user_id, height_cm, weight_kg, is_self, age, "
        "first_name, last_name, middle_name) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?);";

    sqlite3_stmt* statement = nullptr;
    int result = sqlite3_prepare_v2(db, sql, -1, &statement, nullptr);

    if (result != SQLITE_OK) {
        throw std::runtime_error(sqlite3_errmsg(db));
    }

    std::string name = patient.getName();
    auto birthDate = patient.getBirthDate();
    auto heightCm = patient.getHeightCm();
    auto weightKg = patient.getWeightKg();

    int r1 = sqlite3_bind_text(statement, 1, name.c_str(), -1, SQLITE_TRANSIENT);
    int r2 = birthDate.has_value()
        ? sqlite3_bind_text(statement, 2, birthDate->c_str(), -1, SQLITE_TRANSIENT)
        : sqlite3_bind_null(statement, 2);
    int r3 = sqlite3_bind_int64(statement, 3, userId);
    int r4 = heightCm.has_value()
        ? sqlite3_bind_double(statement, 4, *heightCm)
        : sqlite3_bind_null(statement, 4);
    int r5 = weightKg.has_value()
        ? sqlite3_bind_double(statement, 5, *weightKg)
        : sqlite3_bind_null(statement, 5);
    int r6 = sqlite3_bind_int(statement, 6, patient.getIsSelf() ? 1 : 0);
    const auto age = patient.getRecordedAge();
    int r7 = age ? sqlite3_bind_int(statement, 7, *age) : sqlite3_bind_null(statement, 7);
    const int nameResult = bindProfileName(statement, 8, patient.getProfileName());

    if (r1 != SQLITE_OK || r2 != SQLITE_OK || r3 != SQLITE_OK ||
        r4 != SQLITE_OK || r5 != SQLITE_OK || r6 != SQLITE_OK || r7 != SQLITE_OK || nameResult != SQLITE_OK) {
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

    std::int64_t id = sqlite3_last_insert_rowid(db);

    result = sqlite3_finalize(statement);
    if (result != SQLITE_OK) {
        throw std::runtime_error(sqlite3_errmsg(db));
    }

    return id;
}

std::optional<Patient> PatientRepository::getPatientById(std::int64_t id) {
    sqlite3* db = database.getConnection();

    const char* sql =
        "SELECT name, birth_date, height_cm, weight_kg, is_self, age, first_name, last_name, middle_name "
        "FROM patients WHERE id = ?;";

    sqlite3_stmt* statement = nullptr;
    int result = sqlite3_prepare_v2(db, sql, -1, &statement, nullptr);

    if (result != SQLITE_OK) {
        throw std::runtime_error(sqlite3_errmsg(db));
    }

    result = sqlite3_bind_int64(statement, 1, id);

    if (result != SQLITE_OK) {
        std::string error = sqlite3_errmsg(db);
        sqlite3_finalize(statement);
        throw std::runtime_error(error);
    }

    result = sqlite3_step(statement);

    if (result == SQLITE_ROW) {
        const unsigned char* nameText = sqlite3_column_text(statement, 0);

        if (nameText == nullptr) {
            sqlite3_finalize(statement);
            throw std::runtime_error("Invalid patient name");
        }

        std::string name = reinterpret_cast<const char*>(nameText);

        std::optional<std::string> birthDate;
        if (sqlite3_column_type(statement, 1) != SQLITE_NULL) {
            birthDate = reinterpret_cast<const char*>(sqlite3_column_text(statement, 1));
        }

        std::optional<double> heightCm;
        if (sqlite3_column_type(statement, 2) != SQLITE_NULL) {
            heightCm = sqlite3_column_double(statement, 2);
        }

        std::optional<double> weightKg;
        if (sqlite3_column_type(statement, 3) != SQLITE_NULL) {
            weightKg = sqlite3_column_double(statement, 3);
        }

        bool isSelf = sqlite3_column_int(statement, 4) == 1;
        std::optional<int> age;
        if (sqlite3_column_type(statement, 5) != SQLITE_NULL) {
            age = sqlite3_column_int(statement, 5);
        }
        const auto profileName = readProfileName(statement, 6);

        result = sqlite3_finalize(statement);
        if (result != SQLITE_OK) {
            throw std::runtime_error(sqlite3_errmsg(db));
        }

        Patient patient(name, birthDate, heightCm, weightKg, isSelf, age);
        if (profileName) patient.setProfileName(*profileName);
        return patient;
    }

    if (result == SQLITE_DONE) {
        sqlite3_finalize(statement);
        return std::nullopt;
    }

    std::string error = sqlite3_errmsg(db);
    sqlite3_finalize(statement);
    throw std::runtime_error(error);
}

bool PatientRepository::updatePatient(std::int64_t id, const Patient& patient) {
    sqlite3* db = database.getConnection();

    // The is_self value is not changed when editing a patient's medical data.
    const char* sql =
        "UPDATE patients SET name = ?, birth_date = ?, height_cm = ?, weight_kg = ?, age = ?, "
        "first_name = ?, last_name = ?, middle_name = ? "
        "WHERE id = ?;";

    sqlite3_stmt* statement = nullptr;
    int result = sqlite3_prepare_v2(db, sql, -1, &statement, nullptr);

    if (result != SQLITE_OK) {
        throw std::runtime_error(sqlite3_errmsg(db));
    }

    std::string name = patient.getName();
    auto birthDate = patient.getBirthDate();
    auto heightCm = patient.getHeightCm();
    auto weightKg = patient.getWeightKg();

    int r1 = sqlite3_bind_text(statement, 1, name.c_str(), -1, SQLITE_TRANSIENT);
    int r2 = birthDate.has_value()
        ? sqlite3_bind_text(statement, 2, birthDate->c_str(), -1, SQLITE_TRANSIENT)
        : sqlite3_bind_null(statement, 2);
    int r3 = heightCm.has_value()
        ? sqlite3_bind_double(statement, 3, *heightCm)
        : sqlite3_bind_null(statement, 3);
    int r4 = weightKg.has_value()
        ? sqlite3_bind_double(statement, 4, *weightKg)
        : sqlite3_bind_null(statement, 4);
    const auto age = patient.getRecordedAge();
    int r5 = age ? sqlite3_bind_int(statement, 5, *age) : sqlite3_bind_null(statement, 5);
    const int nameResult = bindProfileName(statement, 6, patient.getProfileName());
    int r6 = sqlite3_bind_int64(statement, 9, id);

    if (r1 != SQLITE_OK || r2 != SQLITE_OK || r3 != SQLITE_OK ||
        r4 != SQLITE_OK || r5 != SQLITE_OK || r6 != SQLITE_OK || nameResult != SQLITE_OK) {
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

    bool updated = sqlite3_changes(db) > 0;

    result = sqlite3_finalize(statement);
    if (result != SQLITE_OK) {
        throw std::runtime_error(sqlite3_errmsg(db));
    }

    return updated;
}

bool PatientRepository::deletePatient(std::int64_t id) {
    sqlite3* db = database.getConnection();

    const char* sql = "DELETE FROM patients WHERE id = ?;";

    sqlite3_stmt* statement = nullptr;
    int result = sqlite3_prepare_v2(db, sql, -1, &statement, nullptr);

    if (result != SQLITE_OK) {
        throw std::runtime_error(sqlite3_errmsg(db));
    }

    result = sqlite3_bind_int64(statement, 1, id);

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

    bool deleted = sqlite3_changes(db) > 0;

    result = sqlite3_finalize(statement);
    if (result != SQLITE_OK) {
        throw std::runtime_error(sqlite3_errmsg(db));
    }

    return deleted;
}

std::vector<PatientWithId> PatientRepository::getPatientsByUserId(std::int64_t userId) {
    sqlite3* db = database.getConnection();

    const char* sql =
        "SELECT id, name, birth_date, height_cm, weight_kg, is_self, age, first_name, last_name, middle_name "
        "FROM patients WHERE user_id = ? ORDER BY id;";

    sqlite3_stmt* statement = nullptr;
    int result = sqlite3_prepare_v2(db, sql, -1, &statement, nullptr);

    if (result != SQLITE_OK) {
        throw std::runtime_error(sqlite3_errmsg(db));
    }

    result = sqlite3_bind_int64(statement, 1, userId);

    if (result != SQLITE_OK) {
        std::string error = sqlite3_errmsg(db);
        sqlite3_finalize(statement);
        throw std::runtime_error(error);
    }

    std::vector<PatientWithId> patients;

    while ((result = sqlite3_step(statement)) == SQLITE_ROW) {
        std::int64_t id = sqlite3_column_int64(statement, 0);
        const unsigned char* nameText = sqlite3_column_text(statement, 1);

        if (nameText == nullptr) {
            sqlite3_finalize(statement);
            throw std::runtime_error("Invalid patient name");
        }

        std::string name = reinterpret_cast<const char*>(nameText);

        std::optional<std::string> birthDate;
        if (sqlite3_column_type(statement, 2) != SQLITE_NULL) {
            birthDate = reinterpret_cast<const char*>(sqlite3_column_text(statement, 2));
        }

        std::optional<double> heightCm;
        if (sqlite3_column_type(statement, 3) != SQLITE_NULL) {
            heightCm = sqlite3_column_double(statement, 3);
        }

        std::optional<double> weightKg;
        if (sqlite3_column_type(statement, 4) != SQLITE_NULL) {
            weightKg = sqlite3_column_double(statement, 4);
        }

        bool isSelf = sqlite3_column_int(statement, 5) == 1;
        std::optional<int> age;
        if (sqlite3_column_type(statement, 6) != SQLITE_NULL) {
            age = sqlite3_column_int(statement, 6);
        }

        Patient patient(name, birthDate, heightCm, weightKg, isSelf, age);
        if (const auto profileName = readProfileName(statement, 7)) {
            patient.setProfileName(*profileName);
        }
        patients.push_back({ id, patient });
    }

    if (result != SQLITE_DONE) {
        std::string error = sqlite3_errmsg(db);
        sqlite3_finalize(statement);
        throw std::runtime_error(error);
    }

    result = sqlite3_finalize(statement);
    if (result != SQLITE_OK) {
        throw std::runtime_error(sqlite3_errmsg(db));
    }

    return patients;
}

