#include "DailyMeasurementRepository.h"

#include "../database/Database.h"
#include "../external/sqlite/sqlite3.h"
#include "../utils/DateUtils.h"

#include <memory>
#include <stdexcept>

namespace {
    const char* getMeasurementTypeName(MeasurementType type) {
        switch (type) {
        case MeasurementType::Water: return "water";
        case MeasurementType::BloodGlucose: return "blood_glucose";
        case MeasurementType::BloodPressure: return "blood_pressure";
        case MeasurementType::Pulse: return "pulse";
        case MeasurementType::Weight: return "weight";
        case MeasurementType::Sleep: return "sleep";
        }

        throw std::invalid_argument("Unknown measurement type");
    }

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

void DailyMeasurementRepository::saveMeasurement(std::int64_t patientId,
                                                  const DailyMeasurement& measurement) {
    sqlite3* connection = database.getConnection();
    auto statement = prepareStatement(connection,
        "INSERT INTO daily_measurements (patient_id, measurement_type, date, value, secondary_value) "
        "VALUES (?, ?, ?, ?, ?) "
        "ON CONFLICT(patient_id, measurement_type, date) DO UPDATE SET "
        "value = excluded.value, secondary_value = excluded.secondary_value;");

    checkResult(connection, sqlite3_bind_int64(statement.get(), 1, patientId));
    checkResult(connection, sqlite3_bind_text(statement.get(), 2,
        getMeasurementTypeName(measurement.getType()), -1, SQLITE_STATIC));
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

std::vector<DailyMeasurement> DailyMeasurementRepository::getMeasurementsByPatientId(
    std::int64_t patientId, MeasurementType type,
    const std::string& fromDate, const std::string& toDate) {

    if (!DateUtils::isValidDate(fromDate) || !DateUtils::isValidDate(toDate) || fromDate > toDate) {
        throw std::invalid_argument("Invalid measurement date range");
    }

    sqlite3* connection = database.getConnection();
    auto statement = prepareStatement(connection,
        "SELECT date, value, secondary_value FROM daily_measurements "
        "WHERE patient_id = ? AND measurement_type = ? AND date BETWEEN ? AND ? "
        "ORDER BY date;");

    checkResult(connection, sqlite3_bind_int64(statement.get(), 1, patientId));
    checkResult(connection, sqlite3_bind_text(statement.get(), 2,
        getMeasurementTypeName(type), -1, SQLITE_STATIC));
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

        measurements.emplace_back(type, reinterpret_cast<const char*>(date),
            sqlite3_column_double(statement.get(), 1), secondaryValue);
    }

    checkResult(connection, result, SQLITE_DONE);
    return measurements;
}
