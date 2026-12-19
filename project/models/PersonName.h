#pragma once

#include "../utils/ValidationUtils.h"

#include <optional>
#include <string>

struct PersonName {
    std::string firstName;
    std::string lastName;
    std::optional<std::string> middleName;

    std::string fullName() const {
        const auto firstAndLast = firstName + " " + lastName;
        return middleName ? firstAndLast + " " + *middleName : firstAndLast;
    }

    void validate() const {
        ValidationUtils::validateRequiredText(firstName, "First name");
        ValidationUtils::validateRequiredText(lastName, "Last name");
        if (middleName) {
            ValidationUtils::validateRequiredText(*middleName, "Middle name");
        }
    }
};
