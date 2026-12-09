#pragma once

#include <cstdint>
#include <optional>
#include <string>

struct MeasurementType {
    std::int64_t id;
    std::optional<std::string> builtinCode;
    std::string name;
    std::string unit;
    bool requiresSecondary;
};

class DailyMeasurement {
public:
    DailyMeasurement(std::int64_t measurementTypeId, std::string date, double value,
                     std::optional<double> secondaryValue = std::nullopt);

    std::int64_t getMeasurementTypeId() const;
    const std::string& getDate() const;
    double getValue() const;
    std::optional<double> getSecondaryValue() const;

private:
    std::int64_t measurementTypeId;
    std::string date;
    double value;
    std::optional<double> secondaryValue;
};
