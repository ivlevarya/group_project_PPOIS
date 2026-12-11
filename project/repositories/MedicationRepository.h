
#pragma once

#include <cstdint>
#include <vector>
#include "../models/Medication.h"

class Database;
struct MedicationWithId {
    std::int64_t id;
    Medication medication;
};

class MedicationRepository {
private:
    Database& database;

public:
    explicit MedicationRepository(Database& database);

    std::int64_t addMedication(const Medication& medication, std::int64_t patientId);

    std::vector<Medication> getMedicationsByPatientId(std::int64_t patientId);
    std::vector<MedicationWithId> getMedicationCardsByPatientId(std::int64_t patientId);
    bool updateMedicationCard(std::int64_t patientId, std::int64_t medicationId,
                              const Medication& medication);
    bool deleteMedication(std::int64_t patientId, std::int64_t medicationId);
};
