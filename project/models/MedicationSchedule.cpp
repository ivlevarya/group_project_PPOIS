#include "MedicationSchedule.h"

#include <stdexcept>

MedicationSchedule::MedicationSchedule(int dayOfWeek, const std::string& intakeTime,bool reminderEnabled)
    : dayOfWeek(dayOfWeek),intakeTime(intakeTime), reminderEnabled(reminderEnabled) {

    if (dayOfWeek < 0 || dayOfWeek > 7) {
        throw std::invalid_argument("Invalid day of week");
    }

    validateIntakeTime(intakeTime);
}

void MedicationSchedule::validateIntakeTime(const std::string& intakeTime) {
    if (intakeTime.size() != 5 ||
        intakeTime[2] != ':') {
        throw std::invalid_argument("Invalid intake time format");
    }

    for (int i = 0; i < 5; ++i) {
        if (i == 2) {
            continue;
        }

        if (intakeTime[i] < '0' || intakeTime[i] > '9') {
            throw std::invalid_argument("Invalid intake time format");
        }
    }

    int hours = std::stoi(intakeTime.substr(0, 2));
    int minutes = std::stoi(intakeTime.substr(3, 2));

    if (hours > 23 || minutes > 59) {
        throw std::invalid_argument("Invalid intake time");
    }
}

int MedicationSchedule::getDayOfWeek() const {
    return dayOfWeek;
}

std::string MedicationSchedule::getIntakeTime() const {
    return intakeTime;
}

bool MedicationSchedule::getReminderEnabled() const {
    return reminderEnabled;
}