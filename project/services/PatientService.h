#pragma once

#include "../database/Database.h"
#include "../repositories/AnalysisRepository.h"
#include "../repositories/DailyMeasurementRepository.h"
#include "../repositories/MedicationRepository.h"
#include "../repositories/DoctorVisitRepository.h"

#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

struct PersonName;
struct PatientWithId;

class PatientResourceNotFound : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

class AnalysisAlreadyCompleted : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

class PatientService {
public:
    PatientService(const std::string& dbPath, std::int64_t userId, std::int64_t patientId);

    static PatientWithId createFamilyProfile(const std::string& dbPath, std::int64_t userId,
                                             const PersonName& name, std::optional<int> age,
                                             std::optional<double> height, std::optional<double> weight);
    void updateProfile(const PersonName& name, std::optional<int> age,
                       std::optional<double> height, std::optional<double> weight);
    void deleteFamilyProfile();

    std::vector<MeasurementType> getMeasurementTypes();
    MeasurementType createMeasurementType(const std::string& name, const std::string& unit);
    void deleteCustomMeasurementType(std::int64_t typeId);
    void saveDailyMeasurement(std::int64_t typeId, const std::string& date, double value,
                              std::optional<double> secondaryValue);
    void deleteDailyMeasurement(std::int64_t typeId, const std::string& date);
    std::vector<DailyMeasurement> getMeasurementHistory(
        std::int64_t typeId, const std::string& fromDate, const std::string& toDate);

    std::vector<MedicationWithId> getMedications(const std::optional<std::string>& onDate);
    MedicationWithId getMedication(std::int64_t medicationId);
    MedicationWithId createMedication(const std::string& name, const std::string& startDate,
                                      const std::optional<std::string>& endDate,
                                      const std::vector<std::string>& intakeTimes, MealRelation mealRelation,
                                      const std::string& notes);
    MedicationWithId updateMedication(std::int64_t medicationId, const std::string& name,
                                      const std::optional<std::string>& startDate,
                                      const std::optional<std::string>& endDate,
                                      const std::vector<std::string>& intakeTimes, MealRelation mealRelation,
                                      const std::string& notes);
    void deleteMedication(std::int64_t medicationId);

    std::vector<AnalysisEntry> getAnalyses(std::optional<AnalysisStatus> status);
    AnalysisEntry planAnalysis(const std::string& name, const std::string& dueDate, const std::string& note = {});
    AnalysisEntry updateAnalysis(std::int64_t analysisId, const std::string& name,
                                 const std::optional<std::string>& dueDate, const std::string& note,
                                 const std::optional<std::string>& result);
    void deleteAnalysis(std::int64_t analysisId);
    AnalysisEntry completeAnalysis(std::int64_t analysisId, const std::string& completedDate,
                                  const std::optional<AnalysisAttachment>& attachment = std::nullopt,
                                  const std::optional<std::string>& result = std::nullopt);
    AnalysisEntry replaceAnalysisAttachment(std::int64_t analysisId, const AnalysisAttachment& attachment,
                                            const std::optional<std::string>& result = std::nullopt);
    AnalysisAttachment getAnalysisAttachment(std::int64_t analysisId);

    std::vector<SavedDoctor> listDoctors(bool favoritesOnly);
    std::int64_t addDoctor(const DoctorCard& doctor);
    void updateDoctor(std::int64_t doctorId, const DoctorCard& doctor);
    void deleteDoctor(std::int64_t doctorId);

    std::vector<SavedVisit> listVisits(const std::string& today);
    std::int64_t planVisit(const VisitDetails& visit);
    void updateVisit(std::int64_t visitId, const VisitDetails& visit);
    void deleteVisit(std::int64_t visitId);

private:
    template <typename Repository, typename Action>
    auto withPatient(Database::TransactionMode mode, Action action);

    Database database;
    std::int64_t userId;
    std::int64_t patientId;
};
