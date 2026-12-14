#include "Medication.h"

#include "MedicationSchedule.h"
#include "../utils/DateUtils.h"
#include "../utils/ValidationUtils.h"

#include <algorithm>
#include <stdexcept>
#include <utility>

Medication::Medication(const std::string& name, const std::string& dosage,
                       const std::string& frequency, const std::string& startDate,
                       const std::string& endDate, const std::string& purpose,
                       const std::string& notes)
    : Medication(name, startDate, std::optional<std::string>{endDate}, {},
                 MealRelation::Independent, notes, dosage, frequency, purpose) {
    ValidationUtils::validateRequiredText(dosage, "Medication dosage");
    ValidationUtils::validateRequiredText(frequency, "Medication frequency");
}

Medication::Medication(const std::string& name, const std::string& startDate,
                       const std::optional<std::string>& endDate, std::vector<std::string> intakeTimes,
                       MealRelation mealRelation, const std::string& notes, const std::string& dosage,
                       const std::string& frequency, const std::string& purpose)
    : name(name), dosage(dosage), frequency(frequency), startDate(startDate),
      endDate(endDate.value_or("")), purpose(purpose), notes(notes),
      intakeTimes(std::move(intakeTimes)), mealRelation(mealRelation) {
    ValidationUtils::validateRequiredText(name, "Medication name");
    if (!DateUtils::isValidDate(startDate) || (endDate && !DateUtils::isValidDate(*endDate))) {
        throw std::invalid_argument("Invalid medication date");
    }
    if (endDate && *endDate < startDate) {
        throw std::invalid_argument("End date cannot be earlier than start date");
    }

    for (const auto& time : this->intakeTimes) {
        MedicationSchedule::validateIntakeTime(time);
    }
    std::sort(this->intakeTimes.begin(), this->intakeTimes.end());
    if (std::adjacent_find(this->intakeTimes.begin(), this->intakeTimes.end()) != this->intakeTimes.end()) {
        throw std::invalid_argument("Medication intake times must be unique");
    }
}

std::string Medication::getName() const {
    return name;
}

std::string Medication::getDosage() const {
    return dosage;
}

std::string Medication::getFrequency() const {
    return frequency;
}

std::string Medication::getStartDate() const {
    return startDate;
}

std::string Medication::getEndDate() const {
    return endDate;
}

std::string Medication::getPurpose() const {
    return purpose;
}

std::string Medication::getNotes() const {
    return notes;
}

const std::vector<std::string>& Medication::getIntakeTimes() const {
    return intakeTimes;
}

MealRelation Medication::getMealRelation() const {
    return mealRelation;
}

bool Medication::isOngoing() const {
    return endDate.empty();
}
