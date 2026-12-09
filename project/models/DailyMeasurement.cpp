#include "DailyMeasurement.h"
#include "../utils/DateUtils.h"

#include <cmath>
#include <stdexcept>
#include <utility>

DailyMeasurement::DailyMeasurement(MeasurementType type, std::string date, double value,
                                   std::optional<double> secondaryValue)
    : type(type), date(std::move(date)), value(value), secondaryValue(secondaryValue) {
    if (!DateUtils::isValidDate(this->date)) {
        throw std::invalid_argument("Invalid measurement date");
    }

    if (!std::isfinite(value) || value < 0 ||
        (secondaryValue && (!std::isfinite(*secondaryValue) || *secondaryValue < 0))) {
        throw std::invalid_argument("Measurement values must be finite and nonnegative");
    }

    if ((type == MeasurementType::BloodPressure) != secondaryValue.has_value()) {
        throw std::invalid_argument("Only blood pressure requires a second value");
    }
}

MeasurementType DailyMeasurement::getType() const {
    return type;
}

const std::string& DailyMeasurement::getDate() const {
    return date;
}

double DailyMeasurement::getValue() const {
    return value;
}

std::optional<double> DailyMeasurement::getSecondaryValue() const {
    return secondaryValue;
}
