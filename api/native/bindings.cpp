
#include <pybind11/pybind11.h>
#include <pybind11/stl.h>

#include "database/Database.h"
#include "models/User.h"
#include "repositories/UserRepositiry.h"
#include "repositories/PatientRepository.h"
#include "services/PatientService.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace py = pybind11;

// Create a user in SQLite
std::int64_t createUser(
    const std::string& dbPath,
    const std::string& firstName,
    const std::string& lastName,
    const std::string& email,
    const std::string& passwordHash,
    const std::optional<std::string>& middleName
) {
    Database database(dbPath);
    UserRepository repository(database);

    User user(
        firstName,
        lastName,
        email,
        passwordHash,
        middleName
    );

    return repository.registerUserWithPatient(user);
}

// Find a user by email
py::object getUserByEmail(
    const std::string& dbPath,
    const std::string& email
) {
    Database database(dbPath);
    UserRepository repository(database);

    auto result = repository.getUserByEmail(email);

    if (!result.has_value()) {
        return py::none();
    }

    py::dict user;

    user["id"] = result->id;
    user["first_name"] = result->user.getFirstName();
    user["last_name"] = result->user.getLastName();
    user["middle_name"] = py::cast(result->user.getName().middleName);
    user["email"] = result->user.getEmail();
    user["password_hash"] =
        result->user.getPasswordHash();

    return user;
}

namespace {
    py::dict formatMeasurementType(const MeasurementType& type) {
        py::dict result;
        result["id"] = type.id;
        result["name"] = type.name;
        result["unit"] = type.unit;
        result["builtin_code"] = py::cast(type.builtinCode);
        result["requires_secondary"] = type.requiresSecondary;
        return result;
    }

    py::dict formatPatient(const PatientWithId& item, const std::optional<PersonName>& name) {
        py::dict patient;
        patient["id"] = item.id;
        patient["name"] = item.patient.getName();
        patient["is_self"] = item.patient.getIsSelf();
        patient["age"] = py::cast(item.patient.getRecordedAge());
        patient["height_cm"] = py::cast(item.patient.getHeightCm());
        patient["weight_kg"] = py::cast(item.patient.getWeightKg());
        if (name) {
            patient["first_name"] = name->firstName;
            patient["last_name"] = name->lastName;
            patient["middle_name"] = py::cast(name->middleName);
        }
        return patient;
    }

    py::list listPatients(const std::string& dbPath, std::int64_t userId) {
        Database database(dbPath);
        Database::Transaction transaction(database, Database::TransactionMode::Read);
        PatientRepository repository(database);
        const auto accountName = UserRepository(database).getNameById(userId);
        py::list result;
        for (const auto& item : repository.getPatientsByUserId(userId)) {
            const auto& name = item.patient.getIsSelf() ? accountName : item.patient.getProfileName();
            result.append(formatPatient(item, name));
        }
        transaction.commit();
        return result;
    }

    py::dict createFamilyProfile(const std::string& dbPath, std::int64_t userId,
                                 const std::string& firstName, const std::string& lastName,
                                 const std::optional<std::string>& middleName, std::optional<int> age,
                                 std::optional<double> height, std::optional<double> weight) {
        const auto patient = PatientService::createFamilyProfile(dbPath, userId,
            {firstName, lastName, middleName}, age, height, weight);
        return formatPatient(patient, patient.patient.getProfileName());
    }

    void updatePatientProfile(const std::string& dbPath, std::int64_t userId, std::int64_t patientId,
                              const std::string& firstName, const std::string& lastName,
                              const std::optional<std::string>& middleName, std::optional<int> age,
                              std::optional<double> height, std::optional<double> weight) {
        PatientService service(dbPath, userId, patientId);
        service.updateProfile({firstName, lastName, middleName}, age, height, weight);
    }

    void deleteFamilyProfile(const std::string& dbPath, std::int64_t userId, std::int64_t patientId) {
        PatientService service(dbPath, userId, patientId);
        service.deleteFamilyProfile();
    }

    py::list listMeasurementTypes(const std::string& dbPath, std::int64_t userId,
                                  std::int64_t patientId) {
        PatientService service(dbPath, userId, patientId);
        py::list result;
        for (const auto& type : service.getMeasurementTypes()) {
            result.append(formatMeasurementType(type));
        }
        return result;
    }

    py::dict createMeasurementType(const std::string& dbPath, std::int64_t userId,
                                   std::int64_t patientId, const std::string& name,
                                   const std::string& unit) {
        PatientService service(dbPath, userId, patientId);
        return formatMeasurementType(service.createMeasurementType(name, unit));
    }

    void deleteCustomMeasurementType(const std::string& dbPath, std::int64_t userId,
                                     std::int64_t patientId, std::int64_t typeId) {
        PatientService service(dbPath, userId, patientId);
        service.deleteCustomMeasurementType(typeId);
    }

    void saveDailyMeasurement(const std::string& dbPath, std::int64_t userId, std::int64_t patientId,
                              std::int64_t typeId, const std::string& date, double value,
                              std::optional<double> secondaryValue) {
        PatientService service(dbPath, userId, patientId);
        service.saveDailyMeasurement(typeId, date, value, secondaryValue);
    }

    void deleteDailyMeasurement(const std::string& dbPath, std::int64_t userId,
                                std::int64_t patientId, std::int64_t typeId, const std::string& date) {
        PatientService service(dbPath, userId, patientId);
        service.deleteDailyMeasurement(typeId, date);
    }

    py::list getMeasurementHistory(const std::string& dbPath, std::int64_t userId,
                                   std::int64_t patientId, std::int64_t typeId,
                                   const std::string& fromDate, const std::string& toDate) {
        PatientService service(dbPath, userId, patientId);
        py::list result;
        for (const auto& measurement : service.getMeasurementHistory(typeId, fromDate, toDate)) {
            py::dict reading;
            reading["date"] = measurement.getDate();
            reading["value"] = measurement.getValue();
            reading["secondary_value"] = py::cast(measurement.getSecondaryValue());
            result.append(reading);
        }
        return result;
    }

    py::dict formatMedication(const MedicationWithId& card) {
        const auto& medication = card.medication;
        py::dict result;
        result["id"] = card.id;
        result["name"] = medication.getName();
        result["start_date"] = medication.getStartDate();
        result["end_date"] = medication.isOngoing() ? py::none()
            : py::cast(medication.getEndDate());
        result["intake_times"] = py::cast(medication.getIntakeTimes());
        result["meal_relation"] = py::cast(medication.getMealRelation()).attr("name");
        result["notes"] = medication.getNotes();
        return result;
    }

    py::list listMedications(const std::string& dbPath, std::int64_t userId, std::int64_t patientId,
                             const std::optional<std::string>& onDate) {
        PatientService service(dbPath, userId, patientId);
        py::list result;
        for (const auto& card : service.getMedications(onDate)) {
            result.append(formatMedication(card));
        }
        return result;
    }

    py::dict getMedication(const std::string& dbPath, std::int64_t userId, std::int64_t patientId,
                           std::int64_t medicationId) {
        PatientService service(dbPath, userId, patientId);
        return formatMedication(service.getMedication(medicationId));
    }

    py::dict createMedication(const std::string& dbPath, std::int64_t userId, std::int64_t patientId,
                              const std::string& name, const std::string& startDate,
                              const std::optional<std::string>& endDate,
                              const std::vector<std::string>& intakeTimes,
                              MealRelation mealRelation, const std::string& notes) {
        PatientService service(dbPath, userId, patientId);
        return formatMedication(service.createMedication(name, startDate, endDate, intakeTimes, mealRelation, notes));
    }

    py::dict updateMedication(const std::string& dbPath, std::int64_t userId, std::int64_t patientId,
                              std::int64_t medicationId, const std::string& name,
                              const std::optional<std::string>& startDate,
                              const std::optional<std::string>& endDate,
                              const std::vector<std::string>& intakeTimes,
                              MealRelation mealRelation, const std::string& notes) {
        PatientService service(dbPath, userId, patientId);
        return formatMedication(service.updateMedication(
            medicationId, name, startDate, endDate, intakeTimes, mealRelation, notes));
    }

    void deleteMedication(const std::string& dbPath, std::int64_t userId, std::int64_t patientId,
                          std::int64_t medicationId) {
        PatientService service(dbPath, userId, patientId);
        service.deleteMedication(medicationId);
    }


    py::dict formatAnalysis(const AnalysisEntry& entry) {
        py::dict result;
        result["id"] = entry.id;
        result["name"] = entry.name;
        result["status"] = py::cast(entry.status).attr("name");
        result["due_date"] = py::cast(entry.dueDate);
        result["completed_date"] = py::cast(entry.completedDate);
        result["result"] = py::cast(entry.result);
        result["attachment_file_name"] = py::cast(entry.attachmentFileName);
        result["note"] = entry.note;
        return result;
    }

    py::list listAnalyses(const std::string& dbPath, std::int64_t userId,
                          std::int64_t patientId, std::optional<AnalysisStatus> status) {
        PatientService service(dbPath, userId, patientId);
        py::list result;
        for (const auto& entry : service.getAnalyses(status)) {
            result.append(formatAnalysis(entry));
        }
        return result;
    }

    py::dict planAnalysis(const std::string& dbPath, std::int64_t userId, std::int64_t patientId,
                          const std::string& name, const std::string& dueDate, const std::string& note) {
        PatientService service(dbPath, userId, patientId);
        return formatAnalysis(service.planAnalysis(name, dueDate, note));
    }

    py::dict updateAnalysis(const std::string& dbPath, std::int64_t userId, std::int64_t patientId,
                            std::int64_t analysisId, const std::string& name, const std::optional<std::string>& dueDate,
                            const std::string& note, const std::optional<std::string>& result) {
        PatientService service(dbPath, userId, patientId);
        return formatAnalysis(service.updateAnalysis(analysisId, name, dueDate, note, result));
    }

    void deleteAnalysis(const std::string& dbPath, std::int64_t userId, std::int64_t patientId, std::int64_t analysisId) {
        PatientService service(dbPath, userId, patientId);
        service.deleteAnalysis(analysisId);
    }

    py::dict completeAnalysis(const std::string& dbPath, std::int64_t userId, std::int64_t patientId,
                              std::int64_t analysisId, const std::string& completedDate,
                              const std::optional<std::string>& result) {
        PatientService service(dbPath, userId, patientId);
        return formatAnalysis(service.completeAnalysis(analysisId, completedDate, std::nullopt, result));
    }

    py::dict attachAnalysisPdf(const std::string& dbPath, std::int64_t userId, std::int64_t patientId,
                               std::int64_t analysisId, const std::string& completedDate,
                               const std::string& fileName, const py::bytes& content,
                               const std::optional<std::string>& result) {
        const std::string_view data = content;
        PatientService service(dbPath, userId, patientId);
        return formatAnalysis(service.completeAnalysis(
            analysisId, completedDate, AnalysisAttachment{fileName, {data.begin(), data.end()}}, result));
    }

    py::dict replaceAnalysisPdf(const std::string& dbPath, std::int64_t userId, std::int64_t patientId,
                                std::int64_t analysisId, const std::string& fileName, const py::bytes& content,
                                const std::optional<std::string>& result) {
        const std::string_view data = content;
        PatientService service(dbPath, userId, patientId);
        return formatAnalysis(service.replaceAnalysisAttachment(
            analysisId, AnalysisAttachment{fileName, {data.begin(), data.end()}}, result));
    }

    py::tuple getAnalysisAttachment(const std::string& dbPath, std::int64_t userId, std::int64_t patientId,
                                    std::int64_t analysisId) {
        PatientService service(dbPath, userId, patientId);
        const auto attachment = service.getAnalysisAttachment(analysisId);
        const auto* content = reinterpret_cast<const char*>(attachment.content.data());
        return py::make_tuple(attachment.fileName, py::bytes(content, attachment.content.size()));
    }

}

PYBIND11_MODULE(medspase_core, m) {
    m.doc() = "MedSpase C++ core";

    m.def("create_user", &createUser, py::arg("db_path"), py::arg("first_name"), py::arg("last_name"),
          py::arg("email"), py::arg("password_hash"), py::arg("middle_name") = py::none());

    m.def("get_user_by_email", &getUserByEmail);

    m.def("get_password_hash_by_id", [](const std::string& path, std::int64_t id) {
        Database database(path);
        return UserRepository(database).getPasswordHashById(id);
    });
    m.def("update_password_hash", [](const std::string& path, std::int64_t id,
                                    const std::string& expected, const std::string& replacement) {
        Database database(path);
        return UserRepository(database).updatePasswordHash(id, expected, replacement);
    });
    m.def("delete_account", [](const std::string& path, std::int64_t id, const std::string& expected) {
        Database database(path);
        return UserRepository(database).deleteAccount(id, expected);
    });

    py::register_exception<PatientResourceNotFound>(m, "PatientResourceNotFound");
    m.def("list_patients", &listPatients);
    m.def("create_family_profile", &createFamilyProfile);
    m.def("update_patient_profile", &updatePatientProfile);
    m.def("delete_family_profile", &deleteFamilyProfile);
    m.def("list_measurement_types", &listMeasurementTypes);
    m.def("create_measurement_type", &createMeasurementType);
    m.def("delete_custom_measurement_type", &deleteCustomMeasurementType);
    m.def("save_daily_measurement", &saveDailyMeasurement);
    m.def("delete_daily_measurement", &deleteDailyMeasurement);
    m.def("get_measurement_history", &getMeasurementHistory);

    py::enum_<MealRelation>(m, "MealRelation")
        .value("fasting", MealRelation::Fasting)
        .value("before_meal", MealRelation::BeforeMeal)
        .value("with_meal", MealRelation::WithMeal)
        .value("after_meal", MealRelation::AfterMeal)
        .value("independent", MealRelation::Independent);
    m.def("list_medications", &listMedications);
    m.def("get_medication", &getMedication);
    m.def("create_medication", &createMedication);
    m.def("update_medication", &updateMedication);
    m.def("delete_medication", &deleteMedication);

    py::register_exception<AnalysisAlreadyCompleted>(m, "AnalysisAlreadyCompleted");
    py::enum_<AnalysisStatus>(m, "AnalysisStatus")
        .value("planned", AnalysisStatus::Planned)
        .value("completed", AnalysisStatus::Completed);
    m.def("list_analyses", &listAnalyses);
    m.def("plan_analysis", &planAnalysis, py::arg("db_path"), py::arg("user_id"), py::arg("patient_id"),
          py::arg("name"), py::arg("due_date"), py::arg("note") = "");
    m.def("update_analysis", &updateAnalysis);
    m.def("delete_analysis", &deleteAnalysis);
    m.def("complete_analysis", &completeAnalysis, py::arg("db_path"), py::arg("user_id"), py::arg("patient_id"),
          py::arg("analysis_id"), py::arg("completed_date"), py::arg("result") = py::none());
    m.def("attach_analysis_pdf", &attachAnalysisPdf, py::arg("db_path"), py::arg("user_id"), py::arg("patient_id"),
          py::arg("analysis_id"), py::arg("completed_date"), py::arg("file_name"), py::arg("content"), py::arg("result") = py::none());
    m.def("replace_analysis_pdf", &replaceAnalysisPdf, py::arg("db_path"), py::arg("user_id"), py::arg("patient_id"),
          py::arg("analysis_id"), py::arg("file_name"), py::arg("content"), py::arg("result") = py::none());
    m.def("get_analysis_attachment", &getAnalysisAttachment);
    py::class_<DoctorCard>(m, "DoctorCard")
        .def(py::init([](std::string name, std::string specialty, std::string workplace,
                        std::string contacts, bool favorite) {
            return DoctorCard{std::move(name), std::move(specialty), std::move(workplace), std::move(contacts), favorite};
        }));
    py::class_<VisitDetails>(m, "VisitDetails")
        .def(py::init([](std::string title, std::string doctorName, std::optional<std::string> date, std::string note) {
            return VisitDetails{std::move(title), std::move(doctorName), std::move(date), std::move(note)};
        }));

    m.def("list_doctors", [](const std::string& path, std::int64_t user, std::int64_t patient, bool favoritesOnly) {
        py::list result;
        for (const auto& doctor : PatientService(path, user, patient).listDoctors(favoritesOnly)) {
            py::dict row;
            row["id"] = doctor.id;
            row["full_name"] = doctor.card.fullName;
            row["specialty"] = doctor.card.specialty;
            row["workplace"] = doctor.card.workplace;
            row["contacts"] = doctor.card.contacts;
            row["is_favorite"] = doctor.card.favorite;
            result.append(row);
        }
        return result;
    });
    m.def("add_doctor", [](const std::string& path, std::int64_t user, std::int64_t patient, const DoctorCard& doctor) {
        return PatientService(path, user, patient).addDoctor(doctor);
    });
    m.def("update_doctor", [](const std::string& path, std::int64_t user, std::int64_t patient,
                              std::int64_t id, const DoctorCard& doctor) {
        PatientService(path, user, patient).updateDoctor(id, doctor);
    });
    m.def("delete_doctor", [](const std::string& path, std::int64_t user, std::int64_t patient, std::int64_t id) {
        PatientService(path, user, patient).deleteDoctor(id);
    });

    m.def("list_visits", [](const std::string& path, std::int64_t user, std::int64_t patient, const std::string& today) {
        py::list result;
        for (const auto& visit : PatientService(path, user, patient).listVisits(today)) {
            py::dict row;
            row["id"] = visit.id;
            row["title"] = visit.details.title;
            row["doctor_name"] = visit.details.doctorName;
            row["date"] = py::cast(visit.details.date);
            row["note"] = visit.details.note;
            row["status"] = visit.completed ? "completed" : "planned";
            result.append(row);
        }
        return result;
    });
    m.def("plan_visit", [](const std::string& path, std::int64_t user, std::int64_t patient, const VisitDetails& visit) {
        return PatientService(path, user, patient).planVisit(visit);
    });
    m.def("update_visit", [](const std::string& path, std::int64_t user, std::int64_t patient,
                             std::int64_t id, const VisitDetails& visit) {
        PatientService(path, user, patient).updateVisit(id, visit);
    });
    m.def("delete_visit", [](const std::string& path, std::int64_t user, std::int64_t patient, std::int64_t id) {
        PatientService(path, user, patient).deleteVisit(id);
    });

}
