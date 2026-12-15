
#include "Patient.h"

#include "../utils/DateUtils.h"
#include "../utils/ValidationUtils.h"

#include <ctime>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace {

    // Get current local date
    std::tm getCurrentDate() {
        std::time_t now = std::time(nullptr);
        std::tm currentDate{};

#ifdef _WIN32
        if (localtime_s(&currentDate, &now) != 0) {
            throw std::runtime_error("Cannot get current date");
        }
#else
        if (localtime_r(&now, &currentDate) == nullptr) {
            throw std::runtime_error("Cannot get current date");
        }
#endif

        return currentDate;
    }

    // Extract year, month and day
    struct DateParts {
        int year;
        int month;
        int day;
    };

    DateParts parseDate(const std::string& date) {
        return {
            std::stoi(date.substr(0, 4)),
            std::stoi(date.substr(5, 2)),
            std::stoi(date.substr(8, 2))
        };
    }

    // Validate date of birth
    void validateBirthDate(const std::optional<std::string>& birthDate) {
        if (!birthDate.has_value()) {
            return;
        }

        if (!DateUtils::isValidDate(*birthDate)) {
            throw std::invalid_argument("Invalid patient birth date");
        }

        DateParts birth = parseDate(*birthDate);
        std::tm today = getCurrentDate();

        int currentYear = today.tm_year + 1900;
        int currentMonth = today.tm_mon + 1;
        int currentDay = today.tm_mday;

        if (birth.year > currentYear ||
            (birth.year == currentYear &&
                birth.month > currentMonth) ||
            (birth.year == currentYear &&
                birth.month == currentMonth &&
                birth.day > currentDay)) {

            throw std::invalid_argument("Birth date cannot be in the future");
        }
    }

    // Validate height and weight
    void validatePositiveValue(const std::optional<double>& value,const std::string& fieldName) {
        if (!value.has_value()) {
            return;
        }

        if (!std::isfinite(*value) || *value <= 0) {
            throw std::invalid_argument("Invalid " + fieldName);
        }
    }
}

// Constructor

Patient::Patient(std::string name,std::optional<std::string> birthDate,std::optional<double> heightCm,
    std::optional<double> weightKg,
    bool isSelf, std::optional<int> recordedAge)
    : name(std::move(name)),
    birthDate(std::move(birthDate)),
    heightCm(heightCm),
    weightKg(weightKg),
    isSelf(isSelf)
{
    ValidationUtils::validateRequiredText(this->name, "Patient name");

    validateBirthDate(this->birthDate);
    validatePositiveValue(this->heightCm, "height");
    validatePositiveValue(this->weightKg, "weight");
    setRecordedAge(recordedAge);
}

// Getters

std::string Patient::getName() const {
    return name;
}

std::optional<std::string> Patient::getBirthDate() const {
    return birthDate;
}

std::optional<double> Patient::getHeightCm() const {
    return heightCm;
}

std::optional<double> Patient::getWeightKg() const {
    return weightKg;
}

bool Patient::getIsSelf() const {
    return isSelf;
}

std::optional<int> Patient::getRecordedAge() const {
    return recordedAge;
}

const std::optional<PersonName>& Patient::getProfileName() const {
    return profileName;
}

void Patient::setRecordedAge(std::optional<int> newAge) {
    if (newAge && (*newAge < 0 || *newAge > 120)) {
        throw std::invalid_argument("Age must be between 0 and 120");
    }
    recordedAge = newAge;
}

// Calculate age

std::optional<int> Patient::getAge() const {
    if (!birthDate.has_value()) {
        return std::nullopt;
    }

    DateParts birth = parseDate(*birthDate);
    std::tm today = getCurrentDate();

    int age = today.tm_year + 1900 - birth.year;

    if (today.tm_mon + 1 < birth.month ||
        (today.tm_mon + 1 == birth.month &&
            today.tm_mday < birth.day)) {
        --age;
    }

    return age;
}

// Setters

void Patient::setName(std::string newName) {
    ValidationUtils::validateRequiredText(
        newName, "Patient name"
    );

    name = std::move(newName);
    profileName.reset();
}

void Patient::setProfileName(const PersonName& newName) {
    newName.validate();
    auto fullName = newName.fullName();
    profileName = newName;
    name = std::move(fullName);
}

void Patient::setBirthDate(
    std::optional<std::string> newBirthDate
) {
    validateBirthDate(newBirthDate);
    birthDate = std::move(newBirthDate);
}

void Patient::setHeightCm(
    std::optional<double> newHeightCm
) {
    validatePositiveValue(newHeightCm, "height");
    heightCm = newHeightCm;
}

void Patient::setWeightKg(
    std::optional<double> newWeightKg
) {
    validatePositiveValue(newWeightKg, "weight");
    weightKg = newWeightKg;
}
