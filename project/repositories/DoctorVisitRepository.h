#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>
#include "../models/DoctorVisit.h"

class Database;
struct DoctorCard {
    std::string fullName;
    std::string specialty;
    std::string workplace;
    std::string contacts;
    bool favorite = false;
};

struct SavedDoctor {
    std::int64_t id;
    DoctorCard card;
};

struct VisitDetails {
    std::string title;
    std::string doctorName;
    std::optional<std::string> date;
    std::string note;
};

struct SavedVisit {
    std::int64_t id;
    VisitDetails details;
    bool completed;
};

class DoctorVisitRepository {
private:
    Database& database;

public:
    explicit DoctorVisitRepository(Database& database);

    std::int64_t addDoctorVisit(const DoctorVisit& visit, std::int64_t patientId);

    std::vector<DoctorVisit> getDoctorVisitsByPatientId(std::int64_t patientId);

    std::vector<SavedDoctor> listDoctors(std::int64_t patientId, bool favoritesOnly = false);
    std::int64_t addDoctor(std::int64_t patientId, const DoctorCard& doctor);
    bool updateDoctor(std::int64_t patientId, std::int64_t doctorId, const DoctorCard& doctor);
    bool deleteDoctor(std::int64_t patientId, std::int64_t doctorId);

    // The caller supplies the current calendar date for the active profile.
    std::vector<SavedVisit> listVisits(std::int64_t patientId, const std::string& today);
    std::int64_t planVisit(std::int64_t patientId, const VisitDetails& visit);
    bool updateVisit(std::int64_t patientId, std::int64_t visitId, const VisitDetails& visit);
    bool deleteVisit(std::int64_t patientId, std::int64_t visitId);
};
