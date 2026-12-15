#include "stat/ServerStatHandler.h"

namespace stat {

ServerStatHandler::ServerStatHandler(std::filesystem::path file)
    : file_(std::move(file)) {}

void ServerStatHandler::loadFromFile() {
    if (std::filesystem::exists(file_)) {
        load(file_);
    }
}

void ServerStatHandler::save() const {
    StatHandler::save(file_);
}

void ServerStatHandler::set(const std::string& type, const std::string& value,
                            int count) {
    StatHandler::set(type, value, count);
    // Java ServerStatHandler.setStat -> pendingStats.add(stat). Normalize the
    // custom-stat namespace the same way StatHandler::set does so the pending
    // key matches the stored key.
    std::string normalized = value;
    if (type == "custom" && normalized.find(':') == std::string::npos) {
        normalized = "minecraft:" + normalized;
    }
    pending_.insert(type + ":" + normalized);
}

void ServerStatHandler::updateStatSet() {
    // Java: pendingStats.addAll(statMap.keySet()).
    for (const auto& [key, count] : entries()) {
        (void)count;
        pending_.insert(key);
    }
}

void ServerStatHandler::sendStats(int currentTick) {
    // Java: only flush when >300 ticks since lastStatsUpdate.
    if (currentTick - lastStatsUpdate_ <= 300) return;
    lastStatsUpdate_ = currentTick;

    std::vector<PendingStat> pending;
    pending.reserve(pending_.size());
    for (const std::string& key : pending_) {
        const auto colon = key.find(':');
        if (colon == std::string::npos) continue;
        const std::string type = key.substr(0, colon);
        const std::string value = key.substr(colon + 1);
        pending.push_back({type, value, get(type, value)});
    }
    pending_.clear();
    if (sendCallback_ && !pending.empty()) {
        sendCallback_(pending);
    }
}

void ServerStatHandler::setSendStatsCallback(
    std::function<void(const std::vector<PendingStat>&)> callback) {
    sendCallback_ = std::move(callback);
}

} // namespace stat
