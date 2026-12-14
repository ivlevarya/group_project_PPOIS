#include "MedicationRepository.h"

#include "../database/Database.h"
#include "../external/sqlite/sqlite3.h"

#include <algorithm>
#include <array>
#include <memory>
#include <stdexcept>
#include <utility>

namespace {
    using Statement = std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)>;

    constexpr std::array<const char*, 5> mealRelationCodes = {
        "fasting", "before_meal", "with_meal", "after_meal", "independent"
    };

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
        checkResult(db, sqlite3_bind_text(statement, index, value.c_str(), -1, SQLITE_TRANSIENT));
    }

    std::string readText(sqlite3_stmt* statement, int column) {
        const auto* text = sqlite3_column_text(statement, column);
        if (!text) {
            throw std::runtime_error("Invalid medication data");
        }
        return reinterpret_cast<const char*>(text);
    }

    MealRelation readMealRelation(sqlite3_stmt* statement, int column) {
        const std::string code = readText(statement, column);
        const auto match = std::find(mealRelationCodes.begin(), mealRelationCodes.end(), code);
        if (match == mealRelationCodes.end()) {
            throw std::runtime_error("Invalid medication meal relation");
        }
        return static_cast<MealRelation>(match - mealRelationCodes.begin());
    }

    template <typename Action>
    auto withMedicationSavepoint(sqlite3* db, Action action) {
        checkResult(db, sqlite3_exec(db, "SAVEPOINT medication_card;", nullptr, nullptr, nullptr));
        try {
            auto result = action();
            checkResult(db, sqlite3_exec(db, "RELEASE medication_card;", nullptr, nullptr, nullptr));
            return result;
        }
        catch (...) {
            sqlite3_exec(db, "ROLLBACK TO medication_card; RELEASE medication_card;", nullptr, nullptr, nullptr);
            throw;
        }
    }

    void insertIntakeTimes(sqlite3* db, std::int64_t medicationId,
                           const std::vector<std::string>& intakeTimes) {
        if (intakeTimes.empty()) {
            return;
        }

        auto insert = prepareStatement(db,
            "INSERT INTO medication_intake_times (medication_id, intake_time) VALUES (?, ?);");
        checkResult(db, sqlite3_bind_int64(insert.get(), 1, medicationId));
        for (const auto& time : intakeTimes) {
            bindText(db, insert.get(), 2, time);
            checkResult(db, sqlite3_step(insert.get()), SQLITE_DONE);
            checkResult(db, sqlite3_reset(insert.get()));
        }
    }
}

MedicationRepository::MedicationRepository(Database& database) : database(database) {}

std::int64_t MedicationRepository::addMedication(const Medication& medication, std::int64_t patientId) {
    sqlite3* db = database.getConnection();
    return withMedicationSavepoint(db, [&] {
        auto insert = prepareStatement(db,
            "INSERT INTO medications (patient_id, name, dosage, frequency, start_date, end_date, "
            "purpose, notes, meal_relation) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?);");
        checkResult(db, sqlite3_bind_int64(insert.get(), 1, patientId));
        bindText(db, insert.get(), 2, medication.getName());
        bindText(db, insert.get(), 3, medication.getDosage());
        bindText(db, insert.get(), 4, medication.getFrequency());
        bindText(db, insert.get(), 5, medication.getStartDate());
        bindText(db, insert.get(), 6, medication.getEndDate());
        bindText(db, insert.get(), 7, medication.getPurpose());
        bindText(db, insert.get(), 8, medication.getNotes());
        bindText(db, insert.get(), 9, mealRelationCodes.at(static_cast<std::size_t>(medication.getMealRelation())));
        checkResult(db, sqlite3_step(insert.get()), SQLITE_DONE);

        const std::int64_t id = sqlite3_last_insert_rowid(db);
        insertIntakeTimes(db, id, medication.getIntakeTimes());
        return id;
    });
}

std::vector<Medication> MedicationRepository::getMedicationsByPatientId(std::int64_t patientId) {
    auto cards = getMedicationCardsByPatientId(patientId);
    std::vector<Medication> medications;
    medications.reserve(cards.size());
    for (auto& card : cards) {
        medications.push_back(std::move(card.medication));
    }
    return medications;
}

std::vector<MedicationWithId> MedicationRepository::getMedicationCardsByPatientId(std::int64_t patientId) {
    sqlite3* db = database.getConnection();
    auto select = prepareStatement(db,
        "SELECT m.id, m.name, m.dosage, m.frequency, m.start_date, m.end_date, m.purpose, "
        "m.notes, m.meal_relation, t.intake_time FROM medications m "
        "LEFT JOIN medication_intake_times t ON t.medication_id = m.id "
        "WHERE m.patient_id = ? ORDER BY m.start_date DESC, m.id DESC, t.intake_time;");
    checkResult(db, sqlite3_bind_int64(select.get(), 1, patientId));

    std::vector<MedicationWithId> cards;
    int result = sqlite3_step(select.get());
    while (result == SQLITE_ROW) {
        const auto id = sqlite3_column_int64(select.get(), 0);
        const auto name = readText(select.get(), 1);
        const auto dosage = readText(select.get(), 2);
        const auto frequency = readText(select.get(), 3);
        const auto startDate = readText(select.get(), 4);
        const auto storedEndDate = readText(select.get(), 5);
        const auto endDate = storedEndDate.empty() ? std::nullopt : std::optional{storedEndDate};
        const auto purpose = readText(select.get(), 6);
        const auto notes = readText(select.get(), 7);
        const auto mealRelation = readMealRelation(select.get(), 8);

        std::vector<std::string> intakeTimes;
        do {
            if (sqlite3_column_type(select.get(), 9) != SQLITE_NULL) {
                intakeTimes.push_back(readText(select.get(), 9));
            }
            result = sqlite3_step(select.get());
        } while (result == SQLITE_ROW && sqlite3_column_int64(select.get(), 0) == id);

        cards.push_back({id, Medication(name, startDate, endDate, std::move(intakeTimes),
                                        mealRelation, notes, dosage, frequency, purpose)});
    }

    checkResult(db, result, SQLITE_DONE);
    return cards;
}

bool MedicationRepository::updateMedicationCard(std::int64_t patientId, std::int64_t medicationId,
                                                const Medication& medication) {
    sqlite3* db = database.getConnection();
    return withMedicationSavepoint(db, [&] {
        auto update = prepareStatement(db,
            "UPDATE medications SET name = ?, start_date = ?, end_date = ?, notes = ?, meal_relation = ? "
            "WHERE patient_id = ? AND id = ?;");
        bindText(db, update.get(), 1, medication.getName());
        bindText(db, update.get(), 2, medication.getStartDate());
        bindText(db, update.get(), 3, medication.getEndDate());
        bindText(db, update.get(), 4, medication.getNotes());
        bindText(db, update.get(), 5, mealRelationCodes.at(static_cast<std::size_t>(medication.getMealRelation())));
        checkResult(db, sqlite3_bind_int64(update.get(), 6, patientId));
        checkResult(db, sqlite3_bind_int64(update.get(), 7, medicationId));
        checkResult(db, sqlite3_step(update.get()), SQLITE_DONE);
        if (sqlite3_changes(db) == 0) {
            return false;
        }

        auto removeTimes = prepareStatement(db, "DELETE FROM medication_intake_times WHERE medication_id = ?;");
        checkResult(db, sqlite3_bind_int64(removeTimes.get(), 1, medicationId));
        checkResult(db, sqlite3_step(removeTimes.get()), SQLITE_DONE);
        insertIntakeTimes(db, medicationId, medication.getIntakeTimes());
        return true;
    });
}

bool MedicationRepository::deleteMedication(std::int64_t patientId, std::int64_t medicationId) {
    sqlite3* db = database.getConnection();
    auto remove = prepareStatement(db, "DELETE FROM medications WHERE patient_id = ? AND id = ?;");
    checkResult(db, sqlite3_bind_int64(remove.get(), 1, patientId));
    checkResult(db, sqlite3_bind_int64(remove.get(), 2, medicationId));
    checkResult(db, sqlite3_step(remove.get()), SQLITE_DONE);
    return sqlite3_changes(db) != 0;
}
