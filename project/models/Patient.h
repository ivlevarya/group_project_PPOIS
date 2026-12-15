
#pragma once

#include "PersonName.h"

#include <string>
#include <optional>

class Patient {
private:
    std::string name;
    std::optional<std::string> birthDate;
    std::optional<double> heightCm;
    std::optional<double> weightKg;
    bool isSelf;
    std::optional<int> recordedAge;
    std::optional<PersonName> profileName;

public:
    Patient(
        std::string name,
        std::optional<std::string> birthDate = std::nullopt,
        std::optional<double> heightCm = std::nullopt,
        std::optional<double> weightKg = std::nullopt,
        bool isSelf = false,
        std::optional<int> recordedAge = std::nullopt
    );

    std::string getName() const;
    std::optional<std::string> getBirthDate() const;
    std::optional<double> getHeightCm() const;
    std::optional<double> getWeightKg() const;
    bool getIsSelf() const;
    std::optional<int> getRecordedAge() const;
    const std::optional<PersonName>& getProfileName() const;

    std::optional<int> getAge() const;

    void setName(std::string newName);
    void setBirthDate(std::optional<std::string> newBirthDate);
    void setHeightCm(std::optional<double> newHeightCm);
    void setWeightKg(std::optional<double> newWeightKg);
    void setRecordedAge(std::optional<int> newAge);
    void setProfileName(const PersonName& newName);
};
