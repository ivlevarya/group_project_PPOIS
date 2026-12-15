
#include "DoctorVisitRepository.h"

#include "../models/DoctorVisit.h"
#include "../database/Database.h"
#include "../external/sqlite/sqlite3.h"

#include "../utils/DateUtils.h"
#include "../utils/ValidationUtils.h"

#include <memory>
#include <stdexcept>
#include <string>

DoctorVisitRepository::DoctorVisitRepository(Database& database): database(database) {}

std::int64_t DoctorVisitRepository::addDoctorVisit(const DoctorVisit& visit, std::int64_t patientId){
    sqlite3* db = database.getConnection();

    const char* sql = "INSERT INTO doctor_visits (patient_id, date, doctor_name, clinic_name, reason)"
        "VALUES (?, ?, ?, ?, ?);";

    sqlite3_stmt* statement = nullptr;

    int result = sqlite3_prepare_v2(db, sql, -1, &statement, nullptr);

    if (result != SQLITE_OK) {
        std::string error = sqlite3_errmsg(db);
        sqlite3_finalize(statement);
        throw std::runtime_error(error);
    }

    std::string date = visit.getDate();
    std::string doctorName = visit.getDoctorName();
    std::string clinicName = visit.getClinicName();
    std::string reason = visit.getReason();

    int r1 = sqlite3_bind_int64(statement, 1, patientId);

    int r2 = sqlite3_bind_text(statement, 2, date.c_str(), -1, SQLITE_TRANSIENT);

    int r3 = sqlite3_bind_text(statement, 3, doctorName.c_str(), -1, SQLITE_TRANSIENT);

    int r4 = sqlite3_bind_text(statement, 4, clinicName.c_str(), -1, SQLITE_TRANSIENT);

    int r5 = sqlite3_bind_text(statement, 5, reason.c_str(), -1, SQLITE_TRANSIENT);

    if (r1 != SQLITE_OK || r2 != SQLITE_OK || r3 != SQLITE_OK || r4 != SQLITE_OK || r5 != SQLITE_OK) {
        std::string error = sqlite3_errmsg(db);
        sqlite3_finalize(statement);
        throw std::runtime_error(error);
    }

    result = sqlite3_step(statement);

    if (result != SQLITE_DONE) {
        std::string error = sqlite3_errmsg(db);
        sqlite3_finalize(statement);
        throw std::runtime_error(error);
    }

    std::int64_t id = sqlite3_last_insert_rowid(db);

    result = sqlite3_finalize(statement);

    if (result != SQLITE_OK) {
        throw std::runtime_error(sqlite3_errmsg(db));
    }

    return id;
}


std::vector<DoctorVisit> DoctorVisitRepository::getDoctorVisitsByPatientId(std::int64_t patientId){
    sqlite3* db = database.getConnection();

    const char* sql = "SELECT date, doctor_name, clinic_name, reason FROM doctor_visits "
        "WHERE patient_id = ? AND date <> '' AND doctor_name <> '' AND clinic_name <> '' "
        "ORDER BY date DESC, id DESC;";

    sqlite3_stmt* statement = nullptr;

    int result = sqlite3_prepare_v2(db, sql, -1, &statement, nullptr);

    if (result != SQLITE_OK) {
        std::string error = sqlite3_errmsg(db);
        sqlite3_finalize(statement);
        throw std::runtime_error(error);
    }

    result = sqlite3_bind_int64(statement, 1, patientId);

    if (result != SQLITE_OK) {
        std::string error = sqlite3_errmsg(db);
        sqlite3_finalize(statement);
        throw std::runtime_error(error);
    }

    std::vector<DoctorVisit> visits;

    while ((result = sqlite3_step(statement)) == SQLITE_ROW) {

        const unsigned char* dateText = sqlite3_column_text(statement, 0);

        const unsigned char* doctorText = sqlite3_column_text(statement, 1);

        const unsigned char* clinicText = sqlite3_column_text(statement, 2);

        const unsigned char* reasonText = sqlite3_column_text(statement, 3);

        if (dateText == nullptr || doctorText == nullptr || clinicText == nullptr || reasonText == nullptr) {

            sqlite3_finalize(statement);

            throw std::runtime_error(
                "Invalid doctor visit data"
            );
        }

        std::string date = reinterpret_cast<const char*>(dateText);

        std::string doctorName = reinterpret_cast<const char*>(doctorText);

        std::string clinicName = reinterpret_cast<const char*>(clinicText);

        std::string reason = reinterpret_cast<const char*>(reasonText);

        visits.emplace_back(date, doctorName,clinicName,reason);
    }

    if (result != SQLITE_DONE) {
        std::string error = sqlite3_errmsg(db);
        sqlite3_finalize(statement);
        throw std::runtime_error(error);
    }

    result = sqlite3_finalize(statement);

    if (result != SQLITE_OK) {
        throw std::runtime_error(sqlite3_errmsg(db));
    }

    return visits;
}


namespace {
    using Statement = std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)>;

    void checkResult(sqlite3* db, int result, int expected = SQLITE_OK) {
        if (result != expected) {
            throw std::runtime_error(sqlite3_errmsg(db));
        }
    }

    Statement prepareStatement(sqlite3* db, const char* sql) {
        sqlite3_stmt* statement = nullptr;
        checkResult(db, sqlite3_prepare_v2(db, sql, -1, &statement, nullptr));
        return Statement(statement, sqlite3_finalize);
    }

    void bindText(sqlite3* db, sqlite3_stmt* statement, int index, const std::string& value) {
        checkResult(db, sqlite3_bind_text64(statement, index, value.data(), value.size(),
                                           SQLITE_TRANSIENT, SQLITE_UTF8));
    }

    std::string readText(sqlite3_stmt* statement, int column) {
        const auto* text = sqlite3_column_text(statement, column);
        if (!text) {
            throw std::runtime_error("Invalid doctor or visit data");
        }
        return std::string(reinterpret_cast<const char*>(text), sqlite3_column_bytes(statement, column));
    }

    void bindDoctor(sqlite3* db, sqlite3_stmt* statement, const DoctorCard& doctor) {
        ValidationUtils::validateRequiredText(doctor.fullName, "Doctor name");
        bindText(db, statement, 1, doctor.fullName);
        bindText(db, statement, 2, doctor.specialty);
        bindText(db, statement, 3, doctor.workplace);
        bindText(db, statement, 4, doctor.contacts);
        checkResult(db, sqlite3_bind_int(statement, 5, doctor.favorite));
    }

    void bindVisit(sqlite3* db, sqlite3_stmt* statement, const VisitDetails& visit) {
        ValidationUtils::validateRequiredText(visit.title, "Visit title");
        if (visit.date && !DateUtils::isValidDate(*visit.date)) {
            throw std::invalid_argument("Invalid visit date");
        }
        bindText(db, statement, 1, visit.title);
        bindText(db, statement, 2, visit.doctorName);
        bindText(db, statement, 3, visit.date.value_or(""));
        bindText(db, statement, 4, visit.note);
    }

    void bindPatientRecord(sqlite3* db, sqlite3_stmt* statement, int index,
                           std::int64_t patientId, std::int64_t recordId) {
        checkResult(db, sqlite3_bind_int64(statement, index, patientId));
        checkResult(db, sqlite3_bind_int64(statement, index + 1, recordId));
    }
}

std::vector<SavedDoctor> DoctorVisitRepository::listDoctors(std::int64_t patientId, bool favoritesOnly) {
    auto* db = database.getConnection();
    auto query = prepareStatement(db,
        "SELECT id, full_name, specialty, workplace, contacts, is_favorite FROM doctors "
        "WHERE patient_id = ? AND (? = 0 OR is_favorite = 1) ORDER BY id DESC;");
    checkResult(db, sqlite3_bind_int64(query.get(), 1, patientId));
    checkResult(db, sqlite3_bind_int(query.get(), 2, favoritesOnly));

    std::vector<SavedDoctor> doctors;
    int result;
    while ((result = sqlite3_step(query.get())) == SQLITE_ROW) {
        doctors.push_back({sqlite3_column_int64(query.get(), 0), {
            readText(query.get(), 1), readText(query.get(), 2),
            readText(query.get(), 3), readText(query.get(), 4),
            sqlite3_column_int(query.get(), 5) != 0
        }});
    }
    checkResult(db, result, SQLITE_DONE);
    return doctors;
}

std::int64_t DoctorVisitRepository::addDoctor(std::int64_t patientId, const DoctorCard& doctor) {
    auto* db = database.getConnection();
    auto query = prepareStatement(db,
        "INSERT INTO doctors (full_name, specialty, workplace, contacts, is_favorite, patient_id) "
        "VALUES (?, ?, ?, ?, ?, ?);");
    bindDoctor(db, query.get(), doctor);
    checkResult(db, sqlite3_bind_int64(query.get(), 6, patientId));
    checkResult(db, sqlite3_step(query.get()), SQLITE_DONE);
    return sqlite3_last_insert_rowid(db);
}

bool DoctorVisitRepository::updateDoctor(std::int64_t patientId, std::int64_t doctorId, const DoctorCard& doctor) {
    auto* db = database.getConnection();
    auto query = prepareStatement(db,
        "UPDATE doctors SET full_name = ?, specialty = ?, workplace = ?, contacts = ?, is_favorite = ? "
        "WHERE patient_id = ? AND id = ?;");
    bindDoctor(db, query.get(), doctor);
    bindPatientRecord(db, query.get(), 6, patientId, doctorId);
    checkResult(db, sqlite3_step(query.get()), SQLITE_DONE);
    return sqlite3_changes(db) != 0;
}

bool DoctorVisitRepository::deleteDoctor(std::int64_t patientId, std::int64_t doctorId) {
    auto* db = database.getConnection();
    auto query = prepareStatement(db, "DELETE FROM doctors WHERE patient_id = ? AND id = ?;");
    bindPatientRecord(db, query.get(), 1, patientId, doctorId);
    checkResult(db, sqlite3_step(query.get()), SQLITE_DONE);
    return sqlite3_changes(db) != 0;
}

std::vector<SavedVisit> DoctorVisitRepository::listVisits(std::int64_t patientId, const std::string& today) {
    if (!DateUtils::isValidDate(today)) {
        throw std::invalid_argument("Invalid current date");
    }
    auto* db = database.getConnection();
    auto query = prepareStatement(db,
        "SELECT id, reason, doctor_name, date, note, date <> '' AND date < ? AS completed "
        "FROM doctor_visits WHERE patient_id = ? "
        "ORDER BY completed, "
        "date = '', CASE WHEN completed = 0 THEN date END, "
        "CASE WHEN completed = 1 THEN date END DESC, id DESC;");
    bindText(db, query.get(), 1, today);
    checkResult(db, sqlite3_bind_int64(query.get(), 2, patientId));

    std::vector<SavedVisit> visits;
    int result;
    while ((result = sqlite3_step(query.get())) == SQLITE_ROW) {
        const auto date = readText(query.get(), 3);
        visits.push_back({
            sqlite3_column_int64(query.get(), 0),
            {readText(query.get(), 1), readText(query.get(), 2),
             date.empty() ? std::nullopt : std::optional<std::string>(date), readText(query.get(), 4)},
            sqlite3_column_int(query.get(), 5) != 0
        });
    }
    checkResult(db, result, SQLITE_DONE);
    return visits;
}

std::int64_t DoctorVisitRepository::planVisit(std::int64_t patientId, const VisitDetails& visit) {
    auto* db = database.getConnection();
    auto query = prepareStatement(db,
        "INSERT INTO doctor_visits (reason, doctor_name, date, note, patient_id, clinic_name) "
        "VALUES (?, ?, ?, ?, ?, '');");
    bindVisit(db, query.get(), visit);
    checkResult(db, sqlite3_bind_int64(query.get(), 5, patientId));
    checkResult(db, sqlite3_step(query.get()), SQLITE_DONE);
    return sqlite3_last_insert_rowid(db);
}

bool DoctorVisitRepository::updateVisit(std::int64_t patientId, std::int64_t visitId, const VisitDetails& visit) {
    auto* db = database.getConnection();
    auto query = prepareStatement(db,
        "UPDATE doctor_visits SET reason = ?, doctor_name = ?, date = ?, note = ? "
        "WHERE patient_id = ? AND id = ?;");
    bindVisit(db, query.get(), visit);
    bindPatientRecord(db, query.get(), 5, patientId, visitId);
    checkResult(db, sqlite3_step(query.get()), SQLITE_DONE);
    return sqlite3_changes(db) != 0;
}

bool DoctorVisitRepository::deleteVisit(std::int64_t patientId, std::int64_t visitId) {
    auto* db = database.getConnection();
    auto query = prepareStatement(db, "DELETE FROM doctor_visits WHERE patient_id = ? AND id = ?;");
    bindPatientRecord(db, query.get(), 1, patientId, visitId);
    checkResult(db, sqlite3_step(query.get()), SQLITE_DONE);
    return sqlite3_changes(db) != 0;
}
