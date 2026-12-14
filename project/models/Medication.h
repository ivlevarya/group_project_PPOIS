#pragma once

#include <optional>
#include <string>
#include <vector>

enum class MealRelation {
    Fasting,
    BeforeMeal,
    WithMeal,
    AfterMeal,
    Independent
};

class Medication {
private:
    std::string name;
    std::string dosage;
    std::string frequency;
    std::string startDate;
    std::string endDate;
    std::string purpose;
    std::string notes;
    std::vector<std::string> intakeTimes;
    MealRelation mealRelation;

public:
    Medication(
        const std::string& name,
        const std::string& dosage,
        const std::string& frequency,
        const std::string& startDate,
        const std::string& endDate,
        const std::string& purpose = "",
        const std::string& notes = ""
    );

    Medication(const std::string& name, const std::string& startDate,
               const std::optional<std::string>& endDate, std::vector<std::string> intakeTimes,
               MealRelation mealRelation, const std::string& notes = "",
               const std::string& dosage = "", const std::string& frequency = "",
               const std::string& purpose = "");

    std::string getName() const;
    std::string getDosage() const;
    std::string getFrequency() const;
    std::string getStartDate() const;
    std::string getEndDate() const;
    std::string getPurpose() const;
    std::string getNotes() const;
    const std::vector<std::string>& getIntakeTimes() const;
    MealRelation getMealRelation() const;
    bool isOngoing() const;
};