#include "DailyMeasurementRepository.h"

#include "../database/Database.h"
#include "../external/sqlite/sqlite3.h"
#include "../utils/DateUtils.h"
#include "../utils/ValidationUtils.h"

#include <memory>
#include <stdexcept>
#include <utility>

namespace {
    using Statement = std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)>;

    void checkResult(sqlite3* connection, int result, int expected = SQLITE_OK) {
        if (result != expected) {
            throw std::runtime_error(sqlite3_errmsg(connection));
        }
    }

    Statement prepareStatement(sqlite3* connection, const char* sql) {
        sqlite3_stmt* statement = nullptr;
        checkResult(connection, sqlite3_prepare_v2(connection, sql, -1, &statement, nullptr));
        return Statement(statement, sqlite3_finalize);
    }
}

DailyMeasurementRepository::DailyMeasurementRepository(Database& database) : database(database) {}

std::int64_t DailyMeasurementRepository::addMeasurementType(
    std::int64_t patientId, const std::string& name, const std::string& unit) {
    ValidationUtils::validateRequiredText(name, "Measurement name");
    ValidationUtils::validateRequiredText(unit, "Measurement unit");

    sqlite3* connection = database.getConnection();
    auto statement = prepareStatement(connection,
        "INSERT INTO measurement_types (patient_id, name, unit) VALUES (?, ?, ?);");

    checkResult(connection, sqlite3_bind_int64(statement.get(), 1, patientId));
    checkResult(connection, sqlite3_bind_text(statement.get(), 2, name.c_str(), -1, SQLITE_TRANSIENT));
    checkResult(connection, sqlite3_bind_text(statement.get(), 3, unit.c_str(), -1, SQLITE_TRANSIENT));
    checkResult(connection, sqlite3_step(statement.get()), SQLITE_DONE);
    return sqlite3_last_insert_rowid(connection);
}

std::vector<MeasurementType> DailyMeasurementRepository::getMeasurementTypes(std::int64_t patientId) {
    sqlite3* connection = database.getConnection();
    auto statement = prepareStatement(connection,
        "SELECT id, builtin_code, name, unit, requires_secondary FROM measurement_types "
        "WHERE patient_id IS NULL OR patient_id = ? ORDER BY patient_id IS NOT NULL, id;");
    checkResult(connection, sqlite3_bind_int64(statement.get(), 1, patientId));

    std::vector<MeasurementType> types;
    int result;
    while ((result = sqlite3_step(statement.get())) == SQLITE_ROW) {
        std::optional<std::string> builtinCode;
        if (sqlite3_column_type(statement.get(), 1) != SQLITE_NULL) {
            builtinCode = reinterpret_cast<const char*>(sqlite3_column_text(statement.get(), 1));
        }

        types.push_back({
            sqlite3_column_int64(statement.get(), 0),
            std::move(builtinCode),
            reinterpret_cast<const char*>(sqlite3_column_text(statement.get(), 2)),
            reinterpret_cast<const char*>(sqlite3_column_text(statement.get(), 3)),
            sqlite3_column_int(statement.get(), 4) != 0
        });
    }

    checkResult(connection, result, SQLITE_DONE);
    return types;
}

bool DailyMeasurementRepository::deleteCustomMeasurementType(
    std::int64_t patientId, std::int64_t measurementTypeId) {
    sqlite3* connection = database.getConnection();
    auto statement = prepareStatement(connection,
        "DELETE FROM measurement_types WHERE patient_id = ? AND id = ?;");
    checkResult(connection, sqlite3_bind_int64(statement.get(), 1, patientId));
    checkResult(connection, sqlite3_bind_int64(statement.get(), 2, measurementTypeId));
    checkResult(connection, sqlite3_step(statement.get()), SQLITE_DONE);
    return sqlite3_changes(connection) != 0;
}

void DailyMeasurementRepository::saveMeasurement(std::int64_t patientId,
                                                  const DailyMeasurement& measurement) {
    sqlite3* connection = database.getConnection();
    auto statement = prepareStatement(connection,
        "INSERT INTO daily_measurements (patient_id, measurement_type_id, date, value, secondary_value) "
        "VALUES (?, ?, ?, ?, ?) "
        "ON CONFLICT(patient_id, measurement_type_id, date) DO UPDATE SET "
        "value = excluded.value, secondary_value = excluded.secondary_value;");

    checkResult(connection, sqlite3_bind_int64(statement.get(), 1, patientId));
    checkResult(connection, sqlite3_bind_int64(statement.get(), 2, measurement.getMeasurementTypeId()));
    checkResult(connection, sqlite3_bind_text(statement.get(), 3,
        measurement.getDate().c_str(), -1, SQLITE_TRANSIENT));
    checkResult(connection, sqlite3_bind_double(statement.get(), 4, measurement.getValue()));

    const auto secondaryValue = measurement.getSecondaryValue();
    int bindResult = secondaryValue
        ? sqlite3_bind_double(statement.get(), 5, *secondaryValue)
        : sqlite3_bind_null(statement.get(), 5);
    checkResult(connection, bindResult);
    checkResult(connection, sqlite3_step(statement.get()), SQLITE_DONE);
}

void DailyMeasurementRepository::deleteMeasurement(std::int64_t patientId,
    std::int64_t measurementTypeId, const std::string& date) {
    if (!DateUtils::isValidDate(date)) {
        throw std::invalid_argument("Invalid measurement date");
    }

    sqlite3* connection = database.getConnection();
    auto statement = prepareStatement(connection,
        "DELETE FROM daily_measurements WHERE patient_id = ? AND measurement_type_id = ? AND date = ?;");
    checkResult(connection, sqlite3_bind_int64(statement.get(), 1, patientId));
    checkResult(connection, sqlite3_bind_int64(statement.get(), 2, measurementTypeId));
    checkResult(connection, sqlite3_bind_text(statement.get(), 3, date.c_str(), -1, SQLITE_TRANSIENT));
    checkResult(connection, sqlite3_step(statement.get()), SQLITE_DONE);
}

std::vector<DailyMeasurement> DailyMeasurementRepository::getMeasurementsByPatientId(
    std::int64_t patientId, std::int64_t measurementTypeId,
    const std::string& fromDate, const std::string& toDate) {

    if (!DateUtils::isValidDate(fromDate) || !DateUtils::isValidDate(toDate) || fromDate > toDate) {
        throw std::invalid_argument("Invalid measurement date range");
    }

    sqlite3* connection = database.getConnection();
    auto statement = prepareStatement(connection,
        "SELECT date, value, secondary_value FROM daily_measurements "
        "WHERE patient_id = ? AND measurement_type_id = ? AND date BETWEEN ? AND ? "
        "ORDER BY date;");

    checkResult(connection, sqlite3_bind_int64(statement.get(), 1, patientId));
    checkResult(connection, sqlite3_bind_int64(statement.get(), 2, measurementTypeId));
    checkResult(connection, sqlite3_bind_text(statement.get(), 3, fromDate.c_str(), -1, SQLITE_TRANSIENT));
    checkResult(connection, sqlite3_bind_text(statement.get(), 4, toDate.c_str(), -1, SQLITE_TRANSIENT));

    std::vector<DailyMeasurement> measurements;
    int result;
    while ((result = sqlite3_step(statement.get())) == SQLITE_ROW) {
        const auto* date = sqlite3_column_text(statement.get(), 0);
        if (!date) {
            throw std::runtime_error(sqlite3_errmsg(connection));
        }

        std::optional<double> secondaryValue;
        if (sqlite3_column_type(statement.get(), 2) != SQLITE_NULL) {
            secondaryValue = sqlite3_column_double(statement.get(), 2);
        }

        measurements.emplace_back(measurementTypeId, reinterpret_cast<const char*>(date),
            sqlite3_column_double(statement.get(), 1), secondaryValue);
    }

    checkResult(connection, result, SQLITE_DONE);
    return measurements;
}
