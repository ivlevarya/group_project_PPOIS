
#include <pybind11/pybind11.h>
#include <pybind11/stl.h>
#include <sqlite3.h>

#include "database/Database.h"
#include "models/User.h"
#include "repositories/UserRepositiry.h"
#include "repositories/DailyMeasurementRepository.h"
#include "repositories/PatientRepository.h"

#include <algorithm>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>

namespace py = pybind11;

// Create a user in SQLite
std::int64_t createUser(
    const std::string& dbPath,
    const std::string& firstName,
    const std::string& lastName,
    const std::string& email,
    const std::string& passwordHash
) {
    Database database(dbPath);
    UserRepository repository(database);

    User user(
        firstName,
        lastName,
        email,
        passwordHash
    );

    return repository.registerUserWithPatient(user);
}

// Find a user by email
py::object getUserByEmail(
    const std::string& dbPath,
    const std::string& email
) {
    Database database(dbPath);
    UserRepository repository(database);

    auto result = repository.getUserByEmail(email);

    if (!result.has_value()) {
        return py::none();
    }

    py::dict user;

    user["id"] = result->id;
    user["first_name"] = result->user.getFirstName();
    user["last_name"] = result->user.getLastName();
    user["email"] = result->user.getEmail();
    user["password_hash"] =
        result->user.getPasswordHash();

    return user;
}

namespace {
    class MeasurementResourceNotFound : public std::runtime_error {
    public:
        using std::runtime_error::runtime_error;
    };

    void checkSqlite(sqlite3* connection, int result) {
        if (result != SQLITE_OK) {
            throw std::runtime_error(sqlite3_errmsg(connection));
        }
    }

    void requirePatientAccess(sqlite3* connection, std::int64_t userId, std::int64_t patientId) {
        sqlite3_stmt* rawStatement = nullptr;
        checkSqlite(connection, sqlite3_prepare_v2(connection,
            "SELECT 1 FROM patients WHERE id = ? AND user_id = ?;", -1, &rawStatement, nullptr));
        std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)> statement(rawStatement, sqlite3_finalize);
        checkSqlite(connection, sqlite3_bind_int64(statement.get(), 1, patientId));
        checkSqlite(connection, sqlite3_bind_int64(statement.get(), 2, userId));

        const int result = sqlite3_step(statement.get());
        if (result == SQLITE_DONE) {
            throw MeasurementResourceNotFound("Patient not found");
        }
        if (result != SQLITE_ROW) {
            throw std::runtime_error(sqlite3_errmsg(connection));
        }
    }

    template <typename Action>
    auto withPatient(const std::string& dbPath, std::int64_t userId, std::int64_t patientId,
                     bool write, Action action) {
        Database database(dbPath);
        sqlite3* connection = database.getConnection();
        checkSqlite(connection, sqlite3_exec(connection,
            write ? "BEGIN IMMEDIATE;" : "BEGIN;", nullptr, nullptr, nullptr));
        try {
            requirePatientAccess(connection, userId, patientId);
            DailyMeasurementRepository repository(database);
            auto result = action(repository);
            checkSqlite(connection, sqlite3_exec(connection, "COMMIT;", nullptr, nullptr, nullptr));
            return result;
        }
        catch (...) {
            sqlite3_exec(connection, "ROLLBACK;", nullptr, nullptr, nullptr);
            throw;
        }
    }

    MeasurementType requireMeasurementType(DailyMeasurementRepository& repository,
                                           std::int64_t patientId, std::int64_t typeId) {
        const auto types = repository.getMeasurementTypes(patientId);
        const auto type = std::find_if(types.begin(), types.end(), [typeId](const MeasurementType& item) {
            return item.id == typeId;
        });
        if (type == types.end()) {
            throw MeasurementResourceNotFound("Measurement type not found");
        }
        return *type;
    }

    py::dict formatMeasurementType(const MeasurementType& type) {
        py::dict result;
        result["id"] = type.id;
        result["name"] = type.name;
        result["unit"] = type.unit;
        result["builtin_code"] = py::cast(type.builtinCode);
        result["requires_secondary"] = type.requiresSecondary;
        return result;
    }

    py::list listPatients(const std::string& dbPath, std::int64_t userId) {
        Database database(dbPath);
        PatientRepository repository(database);
        py::list result;
        for (const auto& item : repository.getPatientsByUserId(userId)) {
            py::dict patient;
            patient["id"] = item.id;
            patient["name"] = item.patient.getName();
            patient["is_self"] = item.patient.getIsSelf();
            result.append(patient);
        }
        return result;
    }

    py::list listMeasurementTypes(const std::string& dbPath, std::int64_t userId,
                                  std::int64_t patientId) {
        return withPatient(dbPath, userId, patientId, false, [&](DailyMeasurementRepository& repository) {
            py::list result;
            for (const auto& type : repository.getMeasurementTypes(patientId)) {
                result.append(formatMeasurementType(type));
            }
            return result;
        });
    }

    py::dict createMeasurementType(const std::string& dbPath, std::int64_t userId,
                                   std::int64_t patientId, const std::string& name,
                                   const std::string& unit) {
        return withPatient(dbPath, userId, patientId, true, [&](DailyMeasurementRepository& repository) {
            const std::int64_t id = repository.addMeasurementType(patientId, name, unit);
            return formatMeasurementType(requireMeasurementType(repository, patientId, id));
        });
    }

    void saveDailyMeasurement(const std::string& dbPath, std::int64_t userId, std::int64_t patientId,
                              std::int64_t typeId, const std::string& date, double value,
                              std::optional<double> secondaryValue) {
        withPatient(dbPath, userId, patientId, true, [&](DailyMeasurementRepository& repository) {
            const auto type = requireMeasurementType(repository, patientId, typeId);
            if (type.requiresSecondary != secondaryValue.has_value()) {
                throw std::invalid_argument(type.requiresSecondary
                    ? "This measurement requires a second value"
                    : "This measurement accepts only one value");
            }
            if (type.builtinCode && (value < 0 || (secondaryValue && *secondaryValue < 0))) {
                throw std::invalid_argument("Built-in measurement values must be nonnegative");
            }
            repository.saveMeasurement(patientId, DailyMeasurement(typeId, date, value, secondaryValue));
            return py::none();
        });
    }

    py::list getMeasurementHistory(const std::string& dbPath, std::int64_t userId,
                                   std::int64_t patientId, std::int64_t typeId,
                                   const std::string& fromDate, const std::string& toDate) {
        return withPatient(dbPath, userId, patientId, false, [&](DailyMeasurementRepository& repository) {
            requireMeasurementType(repository, patientId, typeId);
            py::list result;
            for (const auto& measurement : repository.getMeasurementsByPatientId(
                     patientId, typeId, fromDate, toDate)) {
                py::dict reading;
                reading["date"] = measurement.getDate();
                reading["value"] = measurement.getValue();
                reading["secondary_value"] = py::cast(measurement.getSecondaryValue());
                result.append(reading);
            }
            return result;
        });
    }
}

PYBIND11_MODULE(medspase_core, m) {
    m.doc() = "MedSpase C++ core";

    m.def("create_user", &createUser);

    m.def("get_user_by_email", &getUserByEmail);

    py::register_exception<MeasurementResourceNotFound>(m, "MeasurementResourceNotFound");
    m.def("list_patients", &listPatients);
    m.def("list_measurement_types", &listMeasurementTypes);
    m.def("create_measurement_type", &createMeasurementType);
    m.def("save_daily_measurement", &saveDailyMeasurement);
    m.def("get_measurement_history", &getMeasurementHistory);
}
