#pragma once

#include "../models/DailyMeasurement.h"

#include <cstdint>
#include <string>
#include <vector>

class Database;

class DailyMeasurementRepository {
public:
    explicit DailyMeasurementRepository(Database& database);

    std::int64_t addMeasurementType(std::int64_t patientId,
                                    const std::string& name, const std::string& unit);
    std::vector<MeasurementType> getMeasurementTypes(std::int64_t patientId);
    bool deleteCustomMeasurementType(std::int64_t patientId, std::int64_t measurementTypeId);

    void saveMeasurement(std::int64_t patientId, const DailyMeasurement& measurement);
    void deleteMeasurement(std::int64_t patientId, std::int64_t measurementTypeId,
                           const std::string& date);

    // Return only recorded days, in ascending order, including both range endpoints.
    std::vector<DailyMeasurement> getMeasurementsByPatientId(
        std::int64_t patientId, std::int64_t measurementTypeId,
        const std::string& fromDate, const std::string& toDate);

private:
    Database& database;
};
