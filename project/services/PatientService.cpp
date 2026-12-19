#include "PatientService.h"

#include "../repositories/PatientRepository.h"
#include "../repositories/UserRepositiry.h"

#include <algorithm>
#include <type_traits>
#include <utility>

namespace {
    using Mode = Database::TransactionMode;

    AnalysisEntry requireAnalysis(AnalysisRepository& repository, std::int64_t patientId,
                                   std::int64_t analysisId) {
        auto entry = repository.getAnalysisEntry(patientId, analysisId);
        if (!entry) {
            throw PatientResourceNotFound("Analysis not found");
        }
        return std::move(*entry);
    }

    MeasurementType requireMeasurementType(DailyMeasurementRepository& repository,
                                           std::int64_t patientId, std::int64_t typeId) {
        const auto types = repository.getMeasurementTypes(patientId);
        const auto type = std::find_if(types.begin(), types.end(), [typeId](const MeasurementType& item) {
            return item.id == typeId;
        });
        if (type == types.end()) {
            throw PatientResourceNotFound("Measurement type not found");
        }
        return *type;
    }

    MedicationWithId requireMedication(MedicationRepository& repository, std::int64_t patientId,
                                       std::int64_t medicationId) {
        const auto cards = repository.getMedicationCardsByPatientId(patientId);
        const auto card = std::find_if(cards.begin(), cards.end(), [medicationId](const MedicationWithId& item) {
            return item.id == medicationId;
        });
        if (card == cards.end()) {
            throw PatientResourceNotFound("Medication not found");
        }
        return *card;
    }
}

PatientService::PatientService(const std::string& dbPath, std::int64_t userId, std::int64_t patientId)
    : database(dbPath), userId(userId), patientId(patientId) {}

template <typename Repository, typename Action>
auto PatientService::withPatient(Database::TransactionMode mode, Action action) {
    Database::Transaction transaction(database, mode);
    PatientRepository patients(database);
    if (!patients.belongsToUser(patientId, userId)) {
        throw PatientResourceNotFound("Patient not found");
    }

    Repository repository(database);
    if constexpr (std::is_void_v<std::invoke_result_t<Action, Repository&>>) {
        action(repository);
        transaction.commit();
    } else {
        auto result = action(repository);
        transaction.commit();
        return result;
    }
}

PatientWithId PatientService::createFamilyProfile(const std::string& dbPath, std::int64_t userId,
                                                  const PersonName& name, std::optional<int> age,
                                                  std::optional<double> height, std::optional<double> weight) {
    Patient patient(name.fullName(), std::nullopt, height, weight, false, age);
    patient.setProfileName(name);

    Database database(dbPath);
    Database::Transaction transaction(database, Mode::Write);
    if (!UserRepository(database).getNameById(userId)) {
        throw PatientResourceNotFound("Account not found");
    }
    auto id = PatientRepository(database).addPatient(patient, userId);
    transaction.commit();
    return {id, std::move(patient)};
}

void PatientService::updateProfile(const PersonName& name, std::optional<int> age,
                                   std::optional<double> height, std::optional<double> weight) {
    withPatient<PatientRepository>(Mode::Write, [&](PatientRepository& repository) {
        auto patient = repository.getPatientById(patientId);
        if (!patient) {
            throw PatientResourceNotFound("Patient not found");
        }

        patient->setRecordedAge(age);
        patient->setHeightCm(height);
        patient->setWeightKg(weight);
        if (patient->getIsSelf()) {
            patient->setName(name.fullName());
            UserRepository(database).updateName(userId, name);
        } else {
            patient->setProfileName(name);
        }
        repository.updatePatient(patientId, *patient);
    });
}

void PatientService::deleteFamilyProfile() {
    withPatient<PatientRepository>(Mode::Write, [&](PatientRepository& repository) {
        const auto patient = repository.getPatientById(patientId);
        if (!patient || patient->getIsSelf()) {
            throw PatientResourceNotFound("Family profile not found");
        }
        repository.deletePatient(patientId);
    });
}

std::vector<MeasurementType> PatientService::getMeasurementTypes() {
    return withPatient<DailyMeasurementRepository>(Mode::Read, [&](DailyMeasurementRepository& repository) {
        return repository.getMeasurementTypes(patientId);
    });
}

MeasurementType PatientService::createMeasurementType(const std::string& name, const std::string& unit) {
    return withPatient<DailyMeasurementRepository>(Mode::Write, [&](DailyMeasurementRepository& repository) {
        const auto id = repository.addMeasurementType(patientId, name, unit);
        return requireMeasurementType(repository, patientId, id);
    });
}

void PatientService::deleteCustomMeasurementType(std::int64_t typeId) {
    withPatient<DailyMeasurementRepository>(Mode::Write, [&](DailyMeasurementRepository& repository) {
        if (!repository.deleteCustomMeasurementType(patientId, typeId)) {
            throw PatientResourceNotFound("Custom measurement type not found");
        }
    });
}

void PatientService::saveDailyMeasurement(std::int64_t typeId, const std::string& date, double value,
                                          std::optional<double> secondaryValue) {
    withPatient<DailyMeasurementRepository>(Mode::Write, [&](DailyMeasurementRepository& repository) {
        const auto type = requireMeasurementType(repository, patientId, typeId);
        if (type.requiresSecondary != secondaryValue.has_value()) {
            throw std::invalid_argument(type.requiresSecondary
                ? "This measurement requires a second value"
                : "This measurement accepts only one value");
        }
        if (type.builtinCode && (value < 0 || (secondaryValue && *secondaryValue < 0))) {
            throw std::invalid_argument("Built-in measurement values must be nonnegative");
        }
        repository.saveMeasurement(patientId, DailyMeasurement(typeId, date, value, secondaryValue));
    });
}

void PatientService::deleteDailyMeasurement(std::int64_t typeId, const std::string& date) {
    withPatient<DailyMeasurementRepository>(Mode::Write, [&](DailyMeasurementRepository& repository) {
        requireMeasurementType(repository, patientId, typeId);
        repository.deleteMeasurement(patientId, typeId, date);
    });
}

std::vector<DailyMeasurement> PatientService::getMeasurementHistory(
    std::int64_t typeId, const std::string& fromDate, const std::string& toDate) {
    return withPatient<DailyMeasurementRepository>(Mode::Read, [&](DailyMeasurementRepository& repository) {
        requireMeasurementType(repository, patientId, typeId);
        return repository.getMeasurementsByPatientId(patientId, typeId, fromDate, toDate);
    });
}

std::vector<MedicationWithId> PatientService::getMedications(const std::optional<std::string>& onDate) {
    return withPatient<MedicationRepository>(Mode::Read, [&](MedicationRepository& repository) {
        auto cards = repository.getMedicationCardsByPatientId(patientId);
        if (onDate) {
            cards.erase(std::remove_if(cards.begin(), cards.end(), [&](const MedicationWithId& card) {
                const auto& medication = card.medication;
                return medication.getStartDate() > *onDate ||
                    (!medication.isOngoing() && medication.getEndDate() < *onDate) ||
                    medication.getIntakeTimes().empty();
            }), cards.end());
        }

        return cards;
    });
}

MedicationWithId PatientService::getMedication(std::int64_t medicationId) {
    return withPatient<MedicationRepository>(Mode::Read, [&](MedicationRepository& repository) {
        return requireMedication(repository, patientId, medicationId);
    });
}

MedicationWithId PatientService::createMedication(const std::string& name, const std::string& startDate,
                                                  const std::optional<std::string>& endDate,
                                                  const std::vector<std::string>& intakeTimes,
                                                  MealRelation mealRelation, const std::string& notes) {
    return withPatient<MedicationRepository>(Mode::Write, [&](MedicationRepository& repository) {
        Medication medication(name, startDate, endDate, intakeTimes, mealRelation, notes);
        const auto medicationId = repository.addMedication(medication, patientId);
        return MedicationWithId{medicationId, std::move(medication)};
    });
}

MedicationWithId PatientService::updateMedication(std::int64_t medicationId, const std::string& name,
                                                  const std::optional<std::string>& startDate,
                                                  const std::optional<std::string>& endDate,
                                                  const std::vector<std::string>& intakeTimes,
                                                  MealRelation mealRelation, const std::string& notes) {
    return withPatient<MedicationRepository>(Mode::Write, [&](MedicationRepository& repository) {
        const std::string effectiveStartDate = startDate ? *startDate
            : requireMedication(repository, patientId, medicationId).medication.getStartDate();
        Medication medication(name, effectiveStartDate, endDate, intakeTimes, mealRelation, notes);
        if (!repository.updateMedicationCard(patientId, medicationId, medication)) {
            throw PatientResourceNotFound("Medication not found");
        }
        return MedicationWithId{medicationId, std::move(medication)};
    });
}

void PatientService::deleteMedication(std::int64_t medicationId) {
    withPatient<MedicationRepository>(Mode::Write, [&](MedicationRepository& repository) {
        if (!repository.deleteMedication(patientId, medicationId)) {
            throw PatientResourceNotFound("Medication not found");
        }
    });
}

std::vector<AnalysisEntry> PatientService::getAnalyses(std::optional<AnalysisStatus> status) {
    return withPatient<AnalysisRepository>(Mode::Read, [&](AnalysisRepository& repository) {
        return repository.getAnalysisEntries(patientId, status);
    });
}

AnalysisEntry PatientService::planAnalysis(const std::string& name, const std::string& dueDate,
                                           const std::string& note) {
    return withPatient<AnalysisRepository>(Mode::Write, [&](AnalysisRepository& repository) {
        const auto analysisId = repository.planAnalysis(patientId, name, dueDate, note);
        return requireAnalysis(repository, patientId, analysisId);
    });
}

AnalysisEntry PatientService::updateAnalysis(std::int64_t analysisId, const std::string& name,
                                             const std::optional<std::string>& dueDate, const std::string& note,
                                             const std::optional<std::string>& result) {
    return withPatient<AnalysisRepository>(Mode::Write, [&](AnalysisRepository& repository) {
        const auto current = requireAnalysis(repository, patientId, analysisId);
        if (result && current.status != AnalysisStatus::Completed) {
            throw std::invalid_argument("Complete the analysis before editing its result");
        }
        if (!repository.updateAnalysis(patientId, analysisId, name, dueDate, note, result)) {
            throw PatientResourceNotFound("Analysis not found");
        }
        return requireAnalysis(repository, patientId, analysisId);
    });
}

void PatientService::deleteAnalysis(std::int64_t analysisId) {
    withPatient<AnalysisRepository>(Mode::Write, [&](AnalysisRepository& repository) {
        if (!repository.deleteAnalysis(patientId, analysisId)) {
            throw PatientResourceNotFound("Analysis not found");
        }
    });
}

AnalysisEntry PatientService::completeAnalysis(std::int64_t analysisId, const std::string& completedDate,
                                                const std::optional<AnalysisAttachment>& attachment,
                                                const std::optional<std::string>& result) {
    return withPatient<AnalysisRepository>(Mode::Write, [&](AnalysisRepository& repository) {
        const auto current = requireAnalysis(repository, patientId, analysisId);
        if (current.status == AnalysisStatus::Completed) {
            throw AnalysisAlreadyCompleted("Analysis is already completed");
        }

        const auto completed = attachment
            ? repository.completeAnalysisWithAttachment(patientId, analysisId, completedDate, *attachment)
            : repository.completeAnalysis(patientId, analysisId, completedDate);
        if (!completed) {
            throw std::runtime_error("Analysis completion was not saved");
        }
        if (result && !repository.updateAnalysis(patientId, analysisId, current.name, std::nullopt, current.note, result)) {
            throw std::runtime_error("Analysis result note was not saved");
        }
        return requireAnalysis(repository, patientId, analysisId);
    });
}

AnalysisEntry PatientService::replaceAnalysisAttachment(std::int64_t analysisId, const AnalysisAttachment& attachment,
                                                        const std::optional<std::string>& result) {
    return withPatient<AnalysisRepository>(Mode::Write, [&](AnalysisRepository& repository) {
        const auto current = requireAnalysis(repository, patientId, analysisId);
        if (current.status != AnalysisStatus::Completed) {
            throw std::invalid_argument("Complete the analysis before replacing its PDF");
        }
        if (!repository.saveAnalysisAttachment(patientId, analysisId, attachment)) {
            throw std::runtime_error("Analysis attachment was not saved");
        }
        if (result && !repository.updateAnalysis(patientId, analysisId, current.name, std::nullopt, current.note, result)) {
            throw std::runtime_error("Analysis result note was not saved");
        }
        return requireAnalysis(repository, patientId, analysisId);
    });
}

AnalysisAttachment PatientService::getAnalysisAttachment(std::int64_t analysisId) {
    return withPatient<AnalysisRepository>(Mode::Read, [&](AnalysisRepository& repository) {
        auto attachment = repository.getAnalysisAttachment(patientId, analysisId);
        if (!attachment) {
            throw PatientResourceNotFound("Analysis file not found");
        }
        return std::move(*attachment);
    });
}

std::vector<SavedDoctor> PatientService::listDoctors(bool favoritesOnly) {
    return withPatient<DoctorVisitRepository>(Mode::Read, [&](DoctorVisitRepository& repository) {
        return repository.listDoctors(patientId, favoritesOnly);
    });
}

std::int64_t PatientService::addDoctor(const DoctorCard& doctor) {
    return withPatient<DoctorVisitRepository>(Mode::Write, [&](DoctorVisitRepository& repository) {
        return repository.addDoctor(patientId, doctor);
    });
}

void PatientService::updateDoctor(std::int64_t doctorId, const DoctorCard& doctor) {
    withPatient<DoctorVisitRepository>(Mode::Write, [&](DoctorVisitRepository& repository) {
        if (!repository.updateDoctor(patientId, doctorId, doctor)) {
            throw PatientResourceNotFound("Doctor not found");
        }
    });
}

void PatientService::deleteDoctor(std::int64_t doctorId) {
    withPatient<DoctorVisitRepository>(Mode::Write, [&](DoctorVisitRepository& repository) {
        if (!repository.deleteDoctor(patientId, doctorId)) {
            throw PatientResourceNotFound("Doctor not found");
        }
    });
}

std::vector<SavedVisit> PatientService::listVisits(const std::string& today) {
    return withPatient<DoctorVisitRepository>(Mode::Read, [&](DoctorVisitRepository& repository) {
        return repository.listVisits(patientId, today);
    });
}

std::int64_t PatientService::planVisit(const VisitDetails& visit) {
    return withPatient<DoctorVisitRepository>(Mode::Write, [&](DoctorVisitRepository& repository) {
        return repository.planVisit(patientId, visit);
    });
}

void PatientService::updateVisit(std::int64_t visitId, const VisitDetails& visit) {
    withPatient<DoctorVisitRepository>(Mode::Write, [&](DoctorVisitRepository& repository) {
        if (!repository.updateVisit(patientId, visitId, visit)) {
            throw PatientResourceNotFound("Visit not found");
        }
    });
}

void PatientService::deleteVisit(std::int64_t visitId) {
    withPatient<DoctorVisitRepository>(Mode::Write, [&](DoctorVisitRepository& repository) {
        if (!repository.deleteVisit(patientId, visitId)) {
            throw PatientResourceNotFound("Visit not found");
        }
    });
}
