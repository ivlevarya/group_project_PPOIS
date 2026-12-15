#pragma once

#include "../models/Analysis.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

class Database;

class AnalysisRepository {
private:
    Database& database;

public:
    explicit AnalysisRepository(Database& database);

    std::int64_t addAnalysis(const Analysis& analysis, std::int64_t patientId);

    std::vector<Analysis> getAnalysesByPatientId(std::int64_t patientId);

    std::int64_t planAnalysis(std::int64_t patientId, const std::string& name, const std::string& dueDate,
                              const std::string& note = {});
    std::vector<AnalysisEntry> getAnalysisEntries(std::int64_t patientId, std::optional<AnalysisStatus> status);
    std::optional<AnalysisEntry> getAnalysisEntry(std::int64_t patientId, std::int64_t analysisId);
    bool updateAnalysis(std::int64_t patientId, std::int64_t analysisId, const std::string& name,
                        const std::optional<std::string>& dueDate, const std::string& note,
                        const std::optional<std::string>& result);
    bool deleteAnalysis(std::int64_t patientId, std::int64_t analysisId);
    bool completeAnalysis(std::int64_t patientId, std::int64_t analysisId, const std::string& completedDate);
    bool completeAnalysisWithAttachment(std::int64_t patientId, std::int64_t analysisId,
                                        const std::string& completedDate, const AnalysisAttachment& attachment);
    bool saveAnalysisAttachment(std::int64_t patientId, std::int64_t analysisId, const AnalysisAttachment& attachment);
    std::optional<AnalysisAttachment> getAnalysisAttachment(std::int64_t patientId, std::int64_t analysisId);
};
