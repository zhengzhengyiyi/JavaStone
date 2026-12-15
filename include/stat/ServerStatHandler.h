#pragma once

#include "stat/Stats.h"

#include <filesystem>
#include <functional>
#include <set>
#include <string>
#include <vector>

namespace stat {

/**
 * Server-side stat handler: StatHandler plus dirty-stat tracking and the
 * stats.json persistence + StatisticsS2CPacket push. Mirrors
 * net.minecraft.stat.ServerStatHandler.
 *
 * Java stores one per player (PlayerManager -> ServerPlayerEntity.statHandler)
 * and sends deltas every >300 server ticks; our transport callback delivers
 * the (type,value,count) triples the same way StatisticsS2CPacket carries
 * them. Single-player integrated sessions record client-side instead, so
 * this class is wired for dedicated-server use.
 */
class ServerStatHandler : public StatHandler {
public:
    // One pending stat triple, matching a StatisticsS2CPacket::Entry.
    struct PendingStat {
        std::string type;
        std::string value;
        int count = 0;
    };

    explicit ServerStatHandler(std::filesystem::path file);

    // Java ServerStatHandler ctor: loads stats.json when present.
    void loadFromFile();
    // Java ServerStatHandler.save().
    void save() const;

    // Java setStat override: record + mark dirty for the next sendStats.
    void set(const std::string& type, const std::string& value, int count) override;

    // Java updateStatSet: mark every recorded stat dirty (sent on join).
    void updateStatSet();

    // Java sendStats(player): if >300 ticks since the last send, emit the
    // pending stats through the send callback. currentTick is the server
    // tick count; lastStatsUpdate starts at -300 like Java.
    void sendStats(int currentTick);

    // Invoked with the pending triples when sendStats flushes.
    void setSendStatsCallback(
        std::function<void(const std::vector<PendingStat>&)> callback);

private:
    std::filesystem::path file_;
    std::set<std::string> pending_; // stat keys ("type:value")
    int lastStatsUpdate_ = -300;
    std::function<void(const std::vector<PendingStat>&)> sendCallback_;
};

} // namespace stat
