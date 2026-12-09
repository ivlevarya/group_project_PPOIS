#pragma once

#include "../models/DailyMeasurement.h"

#include <cstdint>
#include <string>
#include <vector>

class Database;

class DailyMeasurementRepository {
public:
    explicit DailyMeasurementRepository(Database& database);

    void saveMeasurement(std::int64_t patientId, const DailyMeasurement& measurement);

    // Return only recorded days, in ascending order, including both range endpoints.
    std::vector<DailyMeasurement> getMeasurementsByPatientId(
        std::int64_t patientId, MeasurementType type,
        const std::string& fromDate, const std::string& toDate);

private:
    Database& database;
};
