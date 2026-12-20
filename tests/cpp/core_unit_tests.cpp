#include "models/Analysis.h"
#include "models/DailyMeasurement.h"
#include "models/DoctorVisit.h"
#include "models/Medication.h"
#include "models/MedicationSchedule.h"
#include "models/Patient.h"
#include "models/User.h"
#include "utils/DateUtils.h"
#include "utils/ValidationUtils.h"

#include <cmath>
#include <functional>
#include <iostream>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {
    int passed = 0;
    int failed = 0;

    void test(const std::string& name, const std::function<void()>& body) {
        try {
            body();
            ++passed;
            std::cout << "[PASS] " << name << '\n';
        } catch (const std::exception& error) {
            ++failed;
            std::cerr << "[FAIL] " << name << ": " << error.what() << '\n';
        } catch (...) {
            ++failed;
            std::cerr << "[FAIL] " << name << ": unknown exception\n";
        }
    }

    void expect(bool condition, const std::string& message) {
        if (!condition) {
            throw std::runtime_error(message);
        }
    }

    template <typename Exception, typename Callable>
    void expectThrows(Callable&& callable) {
        try {
            std::forward<Callable>(callable)();
        } catch (const Exception&) {
            return;
        }
        throw std::runtime_error("Expected exception was not thrown");
    }
}

int main() {
    test("DateUtils accepts valid dates and leap days", [] {
        expect(DateUtils::isValidDate("2026-12-20"), "ordinary date should be valid");
        expect(DateUtils::isValidDate("2024-02-29"), "leap day should be valid");
        expect(DateUtils::isValidDate("2000-02-29"), "century leap year should be valid");
    });

    test("DateUtils rejects malformed and impossible dates", [] {
        expect(!DateUtils::isValidDate("2023-02-29"), "non-leap February 29 should be invalid");
        expect(!DateUtils::isValidDate("1900-02-29"), "1900 is not a leap year");
        expect(!DateUtils::isValidDate("2026-13-01"), "month 13 should be invalid");
        expect(!DateUtils::isValidDate("2026-04-31"), "April 31 should be invalid");
        expect(!DateUtils::isValidDate("0000-01-01"), "year zero should be invalid");
        expect(!DateUtils::isValidDate("26-04-30"), "wrong date format should be invalid");
        expect(!DateUtils::isValidDate("2026/04/30"), "wrong separator should be invalid");
    });

    test("ValidationUtils accepts non-empty text", [] {
        ValidationUtils::validateRequiredText("Patient", "Name");
        ValidationUtils::validateRequiredText("  Patient  ", "Name");
    });

    test("ValidationUtils rejects whitespace-only text", [] {
        expectThrows<std::invalid_argument>([] {
            ValidationUtils::validateRequiredText(" \t\r\n", "Name");
        });
    });

    test("User stores account details", [] {
        User user("Alice", "Smith", "alice@example.com", "password-hash", std::string("Marie"));
        expect(user.getFirstName() == "Alice", "first name should be stored");
        expect(user.getLastName() == "Smith", "last name should be stored");
        expect(user.getEmail() == "alice@example.com", "email should be stored");
        expect(user.getPasswordHash() == "password-hash", "password hash should be stored");
        expect(user.getName().middleName == std::optional<std::string>("Marie"),
               "middle name should be stored");
    });

    test("User rejects blank required fields", [] {
        expectThrows<std::invalid_argument>([] {
            User user(" ", "Smith", "alice@example.com", "hash");
        });
        expectThrows<std::invalid_argument>([] {
            User user("Alice", "\t", "alice@example.com", "hash");
        });
        expectThrows<std::invalid_argument>([] {
            User user("Alice", "Smith", "  ", "hash");
        });
        expectThrows<std::invalid_argument>([] {
            User user("Alice", "Smith", "alice@example.com", " ");
        });
    });

    test("Patient stores profile data and supports a structured name", [] {
        Patient patient("Alice Doe", std::nullopt, 170.0, 62.5, false, 28);
        expect(patient.getName() == "Alice Doe", "patient name should be stored");
        expect(patient.getHeightCm() == 170.0, "height should be stored");
        expect(patient.getWeightKg() == 62.5, "weight should be stored");
        expect(patient.getRecordedAge() == 28, "recorded age should be stored");

        patient.setProfileName({"Alice", "Doe", std::string("Marie")});
        expect(patient.getName() == "Alice Doe Marie", "full name should include middle name");
        expect(patient.getProfileName().has_value(), "structured name should be retained");

        patient.setName("Alice Smith");
        expect(!patient.getProfileName().has_value(), "setting plain name should clear structured name");
    });

    test("Patient rejects invalid age, height and weight", [] {
        expectThrows<std::invalid_argument>([] { Patient patient("Alice", std::nullopt, 170.0, 60.0, false, -1); });
        expectThrows<std::invalid_argument>([] { Patient patient("Alice", std::nullopt, 170.0, 60.0, false, 121); });
        expectThrows<std::invalid_argument>([] { Patient patient("Alice", std::nullopt, 0.0, 60.0); });
        expectThrows<std::invalid_argument>([] { Patient patient("Alice", std::nullopt, 170.0, -1.0); });
        expectThrows<std::invalid_argument>([] {
            Patient patient("Alice", std::nullopt, std::numeric_limits<double>::infinity(), 60.0);
        });
    });

    test("Patient setters preserve validation rules", [] {
        Patient patient("Alice");
        expectThrows<std::invalid_argument>([&] { patient.setHeightCm(0.0); });
        expectThrows<std::invalid_argument>([&] {
            patient.setWeightKg(std::numeric_limits<double>::quiet_NaN());
        });
        expectThrows<std::invalid_argument>([&] { patient.setRecordedAge(121); });
        patient.setRecordedAge(120);
        expect(patient.getRecordedAge() == 120, "age boundary 120 should be accepted");
    });

    test("MedicationSchedule accepts valid time boundaries", [] {
        MedicationSchedule midnight(0, "00:00", true);
        MedicationSchedule lastMinute(7, "23:59");
        expect(midnight.getIntakeTime() == "00:00", "midnight should be accepted");
        expect(midnight.getReminderEnabled(), "reminder flag should be stored");
        expect(lastMinute.getIntakeTime() == "23:59", "23:59 should be accepted");
    });

    test("MedicationSchedule rejects invalid days and times", [] {
        expectThrows<std::invalid_argument>([] { MedicationSchedule schedule(-1, "10:00"); });
        expectThrows<std::invalid_argument>([] { MedicationSchedule schedule(8, "10:00"); });
        expectThrows<std::invalid_argument>([] { MedicationSchedule schedule(1, "24:00"); });
        expectThrows<std::invalid_argument>([] { MedicationSchedule schedule(1, "12:60"); });
        expectThrows<std::invalid_argument>([] { MedicationSchedule schedule(1, "9:00"); });
        expectThrows<std::invalid_argument>([] { MedicationSchedule schedule(1, "ab:cd"); });
    });

    test("Medication sorts intake times and identifies ongoing medication", [] {
        Medication medication("Vitamin D", "2026-01-01", std::nullopt,
                              {"20:00", "08:00"}, MealRelation::AfterMeal, "With food");
        expect(medication.getName() == "Vitamin D", "medication name should be stored");
        expect(medication.isOngoing(), "missing end date means ongoing");
        expect(medication.getIntakeTimes() == std::vector<std::string>({"08:00", "20:00"}),
               "intake times should be sorted");
        expect(medication.getMealRelation() == MealRelation::AfterMeal, "meal relation should be stored");
    });

    test("Medication rejects duplicate times and invalid date ranges", [] {
        expectThrows<std::invalid_argument>([] {
            Medication medication("Medicine", "2026-01-01", std::nullopt,
                                  {"08:00", "08:00"}, MealRelation::Independent);
        });
        expectThrows<std::invalid_argument>([] {
            Medication medication("Medicine", "2026-02-01", std::string("2026-01-31"),
                                  {}, MealRelation::Independent);
        });
        expectThrows<std::invalid_argument>([] {
            Medication medication("Medicine", "2026-02-30", std::nullopt,
                                  {}, MealRelation::Independent);
        });
        expectThrows<std::invalid_argument>([] {
            Medication medication("  ", "2026-01-01", std::nullopt,
                                  {}, MealRelation::Independent);
        });
    });

    test("DailyMeasurement stores primary and secondary values", [] {
        DailyMeasurement measurement(3, "2026-02-28", 120.0, 80.0);
        expect(measurement.getMeasurementTypeId() == 3, "type id should be stored");
        expect(measurement.getDate() == "2026-02-28", "date should be stored");
        expect(measurement.getValue() == 120.0, "primary value should be stored");
        expect(measurement.getSecondaryValue() == 80.0, "secondary value should be stored");
    });

    test("DailyMeasurement rejects invalid dates and non-finite values", [] {
        expectThrows<std::invalid_argument>([] { DailyMeasurement value(1, "2026-02-30", 5.0); });
        expectThrows<std::invalid_argument>([] {
            DailyMeasurement value(1, "2026-02-28", std::numeric_limits<double>::infinity());
        });
        expectThrows<std::invalid_argument>([] {
            DailyMeasurement value(1, "2026-02-28", 5.0, std::numeric_limits<double>::quiet_NaN());
        });
    });

    test("Analysis exposes its result and description", [] {
        Analysis analysis("2026-03-05", "Blood test", "All values normal");
        expect(analysis.getDate() == "2026-03-05", "analysis date should be stored");
        expect(analysis.getName() == "Blood test", "analysis name should be stored");
        expect(analysis.getResult() == "All values normal", "analysis result should be stored");
        expect(analysis.getDescription().find("All values normal") != std::string::npos,
               "description should include result");
    });

    test("Analysis rejects invalid date, name and result", [] {
        expectThrows<std::invalid_argument>([] { Analysis analysis("2026-02-30", "Blood test"); });
        expectThrows<std::invalid_argument>([] { Analysis analysis("2026-02-28", "  "); });
        expectThrows<std::invalid_argument>([] { Analysis analysis("2026-02-28", "Blood test", " "); });
    });

    test("DoctorVisit builds a readable description", [] {
        DoctorVisit visit("2026-04-10", "Dr Smith", "City Clinic", "Annual check-up");
        const auto description = visit.getDescription();
        expect(visit.getDoctorName() == "Dr Smith", "doctor name should be stored");
        expect(visit.getClinicName() == "City Clinic", "clinic should be stored");
        expect(description.find("Annual check-up") != std::string::npos,
               "description should include visit reason");
    });

    test("DoctorVisit rejects missing required fields", [] {
        expectThrows<std::invalid_argument>([] { DoctorVisit visit("2026-04-10", " ", "Clinic", "Reason"); });
        expectThrows<std::invalid_argument>([] { DoctorVisit visit("2026-04-10", "Doctor", " ", "Reason"); });
        expectThrows<std::invalid_argument>([] { DoctorVisit visit("2026-04-10", "Doctor", "Clinic", " "); });
    });

    std::cout << "\nC++ unit tests: " << passed << " passed, " << failed << " failed\n";
    return failed == 0 ? 0 : 1;
}
