#include "User.h"
#include "../utils/ValidationUtils.h"

#include <utility>

User::User(const std::string& firstName, const std::string& lastName, const std::string& email,
           const std::string& passwordHash, std::optional<std::string> middleName)
    : name{firstName, lastName, std::move(middleName)}, email(email), passwordHash(passwordHash)
{
    name.validate();

    ValidationUtils::validateRequiredText(this->email, "Email");

    ValidationUtils::validateRequiredText(this->passwordHash, "Password hash");
}

const PersonName& User::getName() const {
    return name;
}

const std::string& User::getFirstName() const {
    return name.firstName;
}

const std::string& User::getLastName() const {
    return name.lastName;
}

const std::string& User::getEmail() const {
    return email;
}

const std::string& User::getPasswordHash() const {
    return passwordHash;
}

