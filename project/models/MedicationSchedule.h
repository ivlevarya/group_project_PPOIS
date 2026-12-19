#pragma once

#include <string>

class MedicationSchedule {
private:
    int dayOfWeek;
    std::string intakeTime;
    bool reminderEnabled;

public:
    MedicationSchedule(int dayOfWeek, const std::string& intakeTime, bool reminderEnabled = false);

    static void validateIntakeTime(const std::string& intakeTime);

    int getDayOfWeek() const;
    std::string getIntakeTime() const;
    bool getReminderEnabled() const;
};