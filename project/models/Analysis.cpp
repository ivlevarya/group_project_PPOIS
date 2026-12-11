#include "Analysis.h"
#include "../utils/ValidationUtils.h"

Analysis::Analysis(const std::string& date, const std::string& name, const std::string& result)
    : Analysis(date, name) {
    ValidationUtils::validateRequiredText(result, "Analysis result");
    this->result = result;
}

Analysis::Analysis(const std::string& date, const std::string& name)
    : MedicalRecord(date), name(name) {
    ValidationUtils::validateRequiredText(name, "Analysis name");
}

std::string Analysis::getDescription() const {
    if (result.empty()) {
        return "Analysis: " + name + ", Date: " + getDate();
    }

    return "Analysis: " + name +
        ", Result: " + result +
        ", Date: " + getDate();
}

std::string Analysis::getName() const {
    return name;
}

std::string Analysis::getResult() const {
    return result;
}
