#pragma once

#include <optional>
#include <string>

enum class MeasurementType {
    Water,
    BloodGlucose,
    BloodPressure,
    Pulse,
    Weight,
    Sleep
};

class DailyMeasurement {
public:
    DailyMeasurement(MeasurementType type, std::string date, double value,
                     std::optional<double> secondaryValue = std::nullopt);

    MeasurementType getType() const;
    const std::string& getDate() const;
    double getValue() const;
    std::optional<double> getSecondaryValue() const;

private:
    MeasurementType type;
    std::string date;
    double value;
    std::optional<double> secondaryValue;
};
