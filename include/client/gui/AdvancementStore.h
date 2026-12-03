#pragma once

#include "network/packet/AdvancementPackets.h"

#include <string>
#include <unordered_map>
#include <vector>

namespace Client::Gui {

/**
 * Client-side advancement registry (Java ClientAdvancements): definitions
 * received via ClientboundUpdateAdvancementsPacket plus per-criterion
 * progress, kept on the main thread. Shared between InGameScreen (which
 * applies packet updates and fires toasts) and AdvancementsScreen (which
 * renders the tree).
 */
struct AdvancementStore {
    struct Entry {
        std::string id; // registry key ("namespace:path")
        network::packet::s2c::play::AdvancementDefinition def;
        // criterion name -> progress (obtained flag + epoch-millis date)
        std::unordered_map<std::string,
            network::packet::s2c::play::AdvancementCriterionProgress> progress;
    };

    std::unordered_map<std::string, Entry> advancements;
    // Insertion order — drives tab ordering like Java's LinkedHashMap.
    std::vector<std::string> order;
    // Server-selected tab (SelectAdvancementTabS2CPacket); "" = none.
    std::string selectedTab;
    // Bumped on every applied packet so the screen knows to rebuild its
    // tab/widget layout.
    std::uint64_t version = 0;

    // Java AdvancementProgress semantics: an advancement is done when every
    // requirement row has at least one obtained criterion. An empty
    // requirements list falls back to "all criteria obtained".
    static bool isComplete(const Entry& entry);
    // obtained requirement rows / total rows in [0,1].
    static float progressFraction(const Entry& entry);
    // "obtained/total" label or "" when there is a single/no requirement
    // row (Java getProgressBarFraction returns null then).
    static std::string progressFractionLabel(const Entry& entry);
};

} // namespace Client::Gui
