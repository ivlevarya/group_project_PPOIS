#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include "../models/User.h"

class Database;


struct UserWithId {
    std::int64_t id;
    User user;
};

class UserRepository {
private:
    Database& database;

public:
    explicit UserRepository(Database& database);

    std::int64_t addUser(const User& user);

    std::optional<UserWithId> getUserByEmail(const std::string& email);
    std::optional<PersonName> getNameById(std::int64_t id);
    std::optional<std::string> getPasswordHashById(std::int64_t id);
    bool updatePasswordHash(std::int64_t id, const std::string& expectedHash, const std::string& newHash);
    bool deleteAccount(std::int64_t id, const std::string& expectedHash);
    void updateName(std::int64_t id, const PersonName& name);

    std::int64_t registerUserWithPatient(const User& user);
};
