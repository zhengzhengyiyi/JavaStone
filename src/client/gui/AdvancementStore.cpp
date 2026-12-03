#include "client/gui/AdvancementStore.h"

namespace Client::Gui {

namespace {

bool criterionObtained(const AdvancementStore::Entry& entry, const std::string& name) {
    const auto it = entry.progress.find(name);
    return it != entry.progress.end() && it->second.obtained;
}

// Java AdvancementProgress.countObtainedRequirements: rows with >=1 obtained
// criterion. requirements rows are alternatives (OR within a row, AND across).
std::size_t countObtainedRequirements(const AdvancementStore::Entry& entry) {
    std::size_t done = 0;
    for (const auto& row : entry.def.requirements) {
        for (const auto& criterion : row)
            if (criterionObtained(entry, criterion)) { ++done; break; }
    }
    return done;
}

} // namespace

bool AdvancementStore::isComplete(const Entry& entry) {
    // Java AdvancementProgress.isDone: an empty requirement matrix is never
    // done; otherwise every row needs at least one obtained criterion.
    if (entry.def.requirements.empty()) return false;
    for (const auto& row : entry.def.requirements) {
        bool rowDone = false;
        for (const auto& criterion : row)
            if (criterionObtained(entry, criterion)) { rowDone = true; break; }
        if (!rowDone) return false;
    }
    return true;
}

float AdvancementStore::progressFraction(const Entry& entry) {
    // Java getProgressBarPercentage: 0 with no criterion progress at all,
    // otherwise obtainedRows / requirements.length.
    if (entry.progress.empty() || entry.def.requirements.empty()) return 0.0f;
    return static_cast<float>(countObtainedRequirements(entry)) /
           static_cast<float>(entry.def.requirements.size());
}

std::string AdvancementStore::progressFractionLabel(const Entry& entry) {
    // Java getProgressBarFraction: null when no progress or <=1 requirement.
    if (entry.progress.empty()) return {};
    const std::size_t total = entry.def.requirements.size();
    if (total <= 1) return {};
    return std::to_string(countObtainedRequirements(entry)) + "/" +
           std::to_string(total);
}

} // namespace Client::Gui
