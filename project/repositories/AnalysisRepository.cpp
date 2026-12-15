#include "AnalysisRepository.h"

#include "../database/Database.h"
#include "../external/sqlite/sqlite3.h"
#include "../utils/DateUtils.h"
#include "../utils/ValidationUtils.h"

#include <algorithm>
#include <memory>
#include <stdexcept>
#include <utility>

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

    void bindOptionalText(sqlite3* db, sqlite3_stmt* statement, int index, const std::optional<std::string>& value) {
        if (value) bindText(db, statement, index, *value);
        else checkResult(db, sqlite3_bind_null(statement, index));
    }

    std::string readText(sqlite3_stmt* statement, int column) {
        const auto* text = sqlite3_column_text(statement, column);
        if (!text) {
            throw std::runtime_error("Invalid analysis data");
        }
        return std::string(reinterpret_cast<const char*>(text), sqlite3_column_bytes(statement, column));
    }

    std::optional<std::string> readOptionalText(sqlite3_stmt* statement, int column) {
        if (sqlite3_column_type(statement, column) == SQLITE_NULL) {
            return std::nullopt;
        }
        return readText(statement, column);
    }

    constexpr const char* analysisEntryColumns =
        "SELECT a.id, a.name, a.status, a.due_date, NULLIF(a.date, ''), NULLIF(a.result, ''), f.file_name, a.note "
        "FROM analyses a LEFT JOIN analysis_attachments f ON f.analysis_id = a.id ";

    AnalysisEntry readAnalysisEntry(sqlite3_stmt* statement) {
        const auto status = readText(statement, 2) == "planned"
            ? AnalysisStatus::Planned : AnalysisStatus::Completed;
        return {
            sqlite3_column_int64(statement, 0),
            readText(statement, 1),
            status,
            readOptionalText(statement, 3),
            readOptionalText(statement, 4),
            readOptionalText(statement, 5),
            readOptionalText(statement, 6),
            readText(statement, 7)
        };
    }

    void validateAttachment(const AnalysisAttachment& attachment) {
        ValidationUtils::validateRequiredText(attachment.fileName, "Analysis file name");
        if (attachment.fileName.find_first_of("/\\\r\n") != std::string::npos ||
            attachment.fileName.find('\0') != std::string::npos) {
            throw std::invalid_argument("Invalid analysis file name");
        }

        constexpr char pdfHeader[] = "%PDF-";
        constexpr auto headerLength = sizeof(pdfHeader) - 1;
        if (attachment.content.size() <= headerLength ||
            !std::equal(pdfHeader, pdfHeader + headerLength, attachment.content.begin())) {
            throw std::invalid_argument("Analysis attachment must be a PDF");
        }
    }
}

AnalysisRepository::AnalysisRepository(Database& database) : database(database) {}

std::int64_t AnalysisRepository::addAnalysis(const Analysis& analysis, std::int64_t patientId) {
    sqlite3* db = database.getConnection();
    auto insert = prepareStatement(db, "INSERT INTO analyses (patient_id, date, name, result) VALUES (?, ?, ?, ?);");
    checkResult(db, sqlite3_bind_int64(insert.get(), 1, patientId));
    bindText(db, insert.get(), 2, analysis.getDate());
    bindText(db, insert.get(), 3, analysis.getName());
    bindText(db, insert.get(), 4, analysis.getResult());
    checkResult(db, sqlite3_step(insert.get()), SQLITE_DONE);
    return sqlite3_last_insert_rowid(db);
}

std::vector<Analysis> AnalysisRepository::getAnalysesByPatientId(std::int64_t patientId) {
    const auto entries = getAnalysisEntries(patientId, AnalysisStatus::Completed);
    std::vector<Analysis> analyses;
    analyses.reserve(entries.size());
    for (const auto& entry : entries) {
        if (entry.result) {
            analyses.emplace_back(entry.completedDate.value(), entry.name, *entry.result);
        } else {
            analyses.emplace_back(entry.completedDate.value(), entry.name);
        }
    }

    return analyses;
}

std::int64_t AnalysisRepository::planAnalysis(std::int64_t patientId, const std::string& name,
                                              const std::string& dueDate, const std::string& note) {
    ValidationUtils::validateRequiredText(name, "Analysis name");
    if (!DateUtils::isValidDate(dueDate)) {
        throw std::invalid_argument("Invalid analysis due date");
    }

    sqlite3* db = database.getConnection();
    auto insert = prepareStatement(db,
        "INSERT INTO analyses (patient_id, name, date, result, status, due_date, note) "
        "VALUES (?, ?, '', '', 'planned', ?, ?);");
    checkResult(db, sqlite3_bind_int64(insert.get(), 1, patientId));
    bindText(db, insert.get(), 2, name);
    bindText(db, insert.get(), 3, dueDate);
    bindText(db, insert.get(), 4, note);
    checkResult(db, sqlite3_step(insert.get()), SQLITE_DONE);
    return sqlite3_last_insert_rowid(db);
}

std::vector<AnalysisEntry> AnalysisRepository::getAnalysisEntries(std::int64_t patientId,
                                                                 std::optional<AnalysisStatus> status) {
    sqlite3* db = database.getConnection();
    const std::string sql = std::string(analysisEntryColumns) +
        "WHERE a.patient_id = ? " + (status ? "AND a.status = ? " : "") +
        "ORDER BY a.status = 'completed', CASE WHEN a.status = 'planned' THEN a.due_date END, a.date DESC, a.id DESC;";
    auto select = prepareStatement(db, sql.c_str());
    checkResult(db, sqlite3_bind_int64(select.get(), 1, patientId));
    if (status) bindText(db, select.get(), 2, *status == AnalysisStatus::Planned ? "planned" : "completed");

    std::vector<AnalysisEntry> entries;
    int result;
    while ((result = sqlite3_step(select.get())) == SQLITE_ROW) {
        entries.push_back(readAnalysisEntry(select.get()));
    }
    checkResult(db, result, SQLITE_DONE);
    return entries;
}

std::optional<AnalysisEntry> AnalysisRepository::getAnalysisEntry(std::int64_t patientId,
                                                                  std::int64_t analysisId) {
    sqlite3* db = database.getConnection();
    const std::string sql = std::string(analysisEntryColumns) + "WHERE a.patient_id = ? AND a.id = ?;";
    auto select = prepareStatement(db, sql.c_str());
    checkResult(db, sqlite3_bind_int64(select.get(), 1, patientId));
    checkResult(db, sqlite3_bind_int64(select.get(), 2, analysisId));
    const auto result = sqlite3_step(select.get());
    if (result == SQLITE_DONE) {
        return std::nullopt;
    }
    checkResult(db, result, SQLITE_ROW);
    return readAnalysisEntry(select.get());
}

bool AnalysisRepository::updateAnalysis(std::int64_t patientId, std::int64_t analysisId, const std::string& name,
                                        const std::optional<std::string>& dueDate, const std::string& note,
                                        const std::optional<std::string>& result) {
    ValidationUtils::validateRequiredText(name, "Analysis name");
    if (dueDate && !DateUtils::isValidDate(*dueDate)) {
        throw std::invalid_argument("Invalid analysis due date");
    }

    sqlite3* db = database.getConnection();
    auto update = prepareStatement(db,
        "UPDATE analyses SET name = ?, due_date = COALESCE(?, due_date), note = ?, result = COALESCE(?, result) "
        "WHERE patient_id = ? AND id = ?;");
    bindText(db, update.get(), 1, name);
    bindOptionalText(db, update.get(), 2, dueDate);
    bindText(db, update.get(), 3, note);
    bindOptionalText(db, update.get(), 4, result);
    checkResult(db, sqlite3_bind_int64(update.get(), 5, patientId));
    checkResult(db, sqlite3_bind_int64(update.get(), 6, analysisId));
    checkResult(db, sqlite3_step(update.get()), SQLITE_DONE);
    return sqlite3_changes(db) != 0;
}

bool AnalysisRepository::deleteAnalysis(std::int64_t patientId, std::int64_t analysisId) {
    sqlite3* db = database.getConnection();
    auto remove = prepareStatement(db, "DELETE FROM analyses WHERE patient_id = ? AND id = ?;");
    checkResult(db, sqlite3_bind_int64(remove.get(), 1, patientId));
    checkResult(db, sqlite3_bind_int64(remove.get(), 2, analysisId));
    checkResult(db, sqlite3_step(remove.get()), SQLITE_DONE);
    return sqlite3_changes(db) != 0;
}

bool AnalysisRepository::completeAnalysis(std::int64_t patientId, std::int64_t analysisId,
                                          const std::string& completedDate) {
    if (!DateUtils::isValidDate(completedDate)) {
        throw std::invalid_argument("Invalid analysis completion date");
    }

    sqlite3* db = database.getConnection();
    auto update = prepareStatement(db,
        "UPDATE analyses SET status = 'completed', date = ? "
        "WHERE patient_id = ? AND id = ? AND status = 'planned';");
    bindText(db, update.get(), 1, completedDate);
    checkResult(db, sqlite3_bind_int64(update.get(), 2, patientId));
    checkResult(db, sqlite3_bind_int64(update.get(), 3, analysisId));
    checkResult(db, sqlite3_step(update.get()), SQLITE_DONE);
    return sqlite3_changes(db) != 0;
}

bool AnalysisRepository::completeAnalysisWithAttachment(
    std::int64_t patientId, std::int64_t analysisId, const std::string& completedDate,
    const AnalysisAttachment& attachment) {
    sqlite3* db = database.getConnection();
    checkResult(db, sqlite3_exec(db, "SAVEPOINT analysis_attachment;", nullptr, nullptr, nullptr));
    try {
        const bool completed = completeAnalysis(patientId, analysisId, completedDate);
        if (completed && !saveAnalysisAttachment(patientId, analysisId, attachment)) {
            throw std::runtime_error("Analysis attachment was not saved");
        }
        checkResult(db, sqlite3_exec(db, "RELEASE analysis_attachment;", nullptr, nullptr, nullptr));
        return completed;
    } catch (...) {
        sqlite3_exec(db, "ROLLBACK TO analysis_attachment; RELEASE analysis_attachment;",
                     nullptr, nullptr, nullptr);
        throw;
    }
}

bool AnalysisRepository::saveAnalysisAttachment(std::int64_t patientId, std::int64_t analysisId,
                                                 const AnalysisAttachment& attachment) {
    validateAttachment(attachment);
    sqlite3* db = database.getConnection();
    auto insert = prepareStatement(db,
        "INSERT INTO analysis_attachments (analysis_id, file_name, content) "
        "SELECT id, ?, ? FROM analyses WHERE patient_id = ? AND id = ? AND status = 'completed' "
        "ON CONFLICT(analysis_id) DO UPDATE SET file_name = excluded.file_name, content = excluded.content;");
    bindText(db, insert.get(), 1, attachment.fileName);
    checkResult(db, sqlite3_bind_blob64(insert.get(), 2, attachment.content.data(), attachment.content.size(), SQLITE_STATIC));
    checkResult(db, sqlite3_bind_int64(insert.get(), 3, patientId));
    checkResult(db, sqlite3_bind_int64(insert.get(), 4, analysisId));
    checkResult(db, sqlite3_step(insert.get()), SQLITE_DONE);
    return sqlite3_changes(db) != 0;
}

std::optional<AnalysisAttachment> AnalysisRepository::getAnalysisAttachment(
    std::int64_t patientId, std::int64_t analysisId) {
    sqlite3* db = database.getConnection();
    auto select = prepareStatement(db,
        "SELECT f.file_name, f.content FROM analysis_attachments f "
        "JOIN analyses a ON a.id = f.analysis_id WHERE a.patient_id = ? AND a.id = ?;");
    checkResult(db, sqlite3_bind_int64(select.get(), 1, patientId));
    checkResult(db, sqlite3_bind_int64(select.get(), 2, analysisId));
    const int result = sqlite3_step(select.get());
    if (result == SQLITE_DONE) {
        return std::nullopt;
    }
    checkResult(db, result, SQLITE_ROW);

    const auto* content = static_cast<const unsigned char*>(sqlite3_column_blob(select.get(), 1));
    const int size = sqlite3_column_bytes(select.get(), 1);
    if (!content || size == 0) {
        throw std::runtime_error("Invalid analysis attachment");
    }

    return AnalysisAttachment{readText(select.get(), 0), {content, content + size}};
}
