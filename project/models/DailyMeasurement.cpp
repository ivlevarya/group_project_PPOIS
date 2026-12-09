#include "DailyMeasurement.h"
#include "../utils/DateUtils.h"

#include <cmath>
#include <stdexcept>
#include <utility>

DailyMeasurement::DailyMeasurement(std::int64_t measurementTypeId, std::string date, double value,
                                   std::optional<double> secondaryValue)
    : measurementTypeId(measurementTypeId), date(std::move(date)), value(value), secondaryValue(secondaryValue) {
    if (!DateUtils::isValidDate(this->date)) {
        throw std::invalid_argument("Invalid measurement date");
    }

    if (!std::isfinite(value) || (secondaryValue && !std::isfinite(*secondaryValue))) {
        throw std::invalid_argument("Measurement values must be finite");
    }
}

std::int64_t DailyMeasurement::getMeasurementTypeId() const {
    return measurementTypeId;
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
