#pragma once

#include "MedicalRecord.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

class Analysis : public MedicalRecord {
private:
    std::string name;
    std::string result;

public:
    Analysis(const std::string& date, const std::string& name, const std::string& result);
    Analysis(const std::string& date, const std::string& name);

    std::string getDescription() const override;

    std::string getName() const;

    std::string getResult() const;
};

enum class AnalysisStatus {
    Planned,
    Completed
};

struct AnalysisEntry {
    std::int64_t id;
    std::string name;
    AnalysisStatus status;
    std::optional<std::string> dueDate;
    std::optional<std::string> completedDate;
    std::optional<std::string> result;
    std::optional<std::string> attachmentFileName;
    std::string note;
};

struct AnalysisAttachment {
    std::string fileName;
    std::vector<unsigned char> content;
};
