#pragma once

#include "PersonName.h"

#include <optional>
#include <string>

class User {
private:
    PersonName name;
    std::string email;
    std::string passwordHash;

public:
    explicit User(const std::string& firstName, const std::string& lastName,const std::string& email,
        const std::string& passwordHash, std::optional<std::string> middleName = std::nullopt);

    const PersonName& getName() const;
    const std::string& getFirstName() const;
    const std::string& getLastName() const;
    const std::string& getEmail() const;
    const std::string& getPasswordHash() const;
};
