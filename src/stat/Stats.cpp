#include "stat/Stats.h"

#include "stat/StatType.h"
#include "util/text/JsonValue.h"

#include <cstdio>
#include <fstream>
#include <sstream>
#include <string_view>

namespace stat {
namespace {

using Format = stat::Format;
constexpr Format kDefault = Format::Default;
constexpr Format kDiv10 = Format::DivideByTen;
constexpr Format kDistance = Format::Distance;
constexpr Format kTime = Format::Time;

// Java Stats.java CUSTOM fields, in declaration (= registration) order.
const std::vector<CustomStat> kCustomStats = {
    {"minecraft:leave_game", kDefault},
    {"minecraft:play_one_minute", kTime},
    {"minecraft:time_since_death", kTime},
    {"minecraft:time_since_rest", kTime},
    {"minecraft:sneak_time", kTime},
    {"minecraft:walk_one_cm", kDistance},
    {"minecraft:crouch_one_cm", kDistance},
    {"minecraft:sprint_one_cm", kDistance},
    {"minecraft:walk_on_water_one_cm", kDistance},
    {"minecraft:fall_one_cm", kDistance},
    {"minecraft:climb_one_cm", kDistance},
    {"minecraft:fly_one_cm", kDistance},
    {"minecraft:walk_under_water_one_cm", kDistance},
    {"minecraft:minecart_one_cm", kDistance},
    {"minecraft:boat_one_cm", kDistance},
    {"minecraft:pig_one_cm", kDistance},
    {"minecraft:horse_one_cm", kDistance},
    {"minecraft:aviate_one_cm", kDistance},
    {"minecraft:swim_one_cm", kDistance},
    {"minecraft:jump", kDefault},
    {"minecraft:drop", kDefault},
    {"minecraft:damage_dealt", kDiv10},
    {"minecraft:damage_dealt_absorbed", kDiv10},
    {"minecraft:damage_dealt_resisted", kDiv10},
    {"minecraft:damage_taken", kDiv10},
    {"minecraft:damage_blocked_by_shield", kDiv10},
    {"minecraft:damage_absorbed", kDiv10},
    {"minecraft:damage_resisted", kDiv10},
    {"minecraft:deaths", kDefault},
    {"minecraft:mob_kills", kDefault},
    {"minecraft:animals_bred", kDefault},
    {"minecraft:player_kills", kDefault},
    {"minecraft:fish_caught", kDefault},
    {"minecraft:talked_to_villager", kDefault},
    {"minecraft:traded_with_villager", kDefault},
    {"minecraft:eat_cake_slice", kDefault},
    {"minecraft:fill_cauldron", kDefault},
    {"minecraft:use_cauldron", kDefault},
    {"minecraft:clean_armor", kDefault},
    {"minecraft:clean_banner", kDefault},
    {"minecraft:clean_shulker_box", kDefault},
    {"minecraft:interact_with_brewingstand", kDefault},
    {"minecraft:interact_with_beacon", kDefault},
    {"minecraft:inspect_dropper", kDefault},
    {"minecraft:inspect_hopper", kDefault},
    {"minecraft:inspect_dispenser", kDefault},
    {"minecraft:play_noteblock", kDefault},
    {"minecraft:tune_noteblock", kDefault},
    {"minecraft:pot_flower", kDefault},
    {"minecraft:trigger_trapped_chest", kDefault},
    {"minecraft:open_enderchest", kDefault},
    {"minecraft:enchant_item", kDefault},
    {"minecraft:play_record", kDefault},
    {"minecraft:interact_with_furnace", kDefault},
    {"minecraft:interact_with_crafting_table", kDefault},
    {"minecraft:open_chest", kDefault},
    {"minecraft:sleep_in_bed", kDefault},
    {"minecraft:open_shulker_box", kDefault},
    {"minecraft:open_barrel", kDefault},
    {"minecraft:interact_with_blast_furnace", kDefault},
    {"minecraft:interact_with_smoker", kDefault},
    {"minecraft:interact_with_lectern", kDefault},
    {"minecraft:interact_with_campfire", kDefault},
    {"minecraft:interact_with_cartography_table", kDefault},
    {"minecraft:interact_with_loom", kDefault},
    {"minecraft:interact_with_stonecutter", kDefault},
    {"minecraft:bell_ring", kDefault},
    {"minecraft:raid_trigger", kDefault},
    {"minecraft:raid_win", kDefault},
};

// Java StatFormatter.DECIMAL_FORMAT: "########0.00".
std::string decimal2(double value) {
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%.2f", value);
    return buffer;
}

// Java NumberFormat.getIntegerInstance(Locale.US)::format — thousands
// grouping with commas.
std::string grouped(int value) {
    std::string digits = std::to_string(value);
    bool negative = !digits.empty() && digits.front() == '-';
    if (negative) digits.erase(digits.begin());
    for (int i = static_cast<int>(digits.size()) - 3; i > 0; i -= 3) {
        digits.insert(static_cast<std::size_t>(i), ",");
    }
    return negative ? "-" + digits : digits;
}

std::string trimZeros(std::string value) {
    while (!value.empty() && value.back() == '0') value.pop_back();
    if (!value.empty() && value.back() == '.') value.pop_back();
    return value;
}

} // namespace

const std::vector<CustomStat>& customStats() { return kCustomStats; }

namespace {

// Java Stats.register(): every CUSTOM field is getOrCreateStat'd on the
// CUSTOM StatType at class-init, fixing its formatter up front.
const bool kCustomStatsRegistered = [] {
    for (const CustomStat& stat : kCustomStats) {
        customType().getOrCreateStat(stat.id, stat.format);
    }
    return true;
}();

} // namespace

std::string formatValue(Format format, int value) {
    switch (format) {
    case Format::DivideByTen:
        return decimal2(value * 0.1);
    case Format::Distance: {
        const double meters = value / 100.0;
        const double km = meters / 1000.0;
        if (km > 0.5) return decimal2(km) + " km";
        if (meters > 0.5) return decimal2(meters) + " m";
        return std::to_string(value) + " cm";
    }
    case Format::Time: {
        const double seconds = value / 20.0;
        const double minutes = seconds / 60.0;
        const double hours = minutes / 60.0;
        const double days = hours / 24.0;
        const double years = days / 365.0;
        if (years > 0.5) return decimal2(years) + " y";
        if (days > 0.5) return decimal2(days) + " d";
        if (hours > 0.5) return decimal2(hours) + " h";
        if (minutes > 0.5) return decimal2(minutes) + " m";
        char buffer[32];
        std::snprintf(buffer, sizeof(buffer), "%.2f", seconds);
        return trimZeros(buffer) + " s";
    }
    case Format::Default:
    default:
        return grouped(value);
    }
}

int StatHandler::get(const std::string& type, const std::string& value) const {
    std::string normalized = value;
    if (type == "custom" && normalized.find(':') == std::string::npos) {
        normalized = "minecraft:" + normalized;
    }
    const auto it = stats_.find(key(type, normalized));
    return it == stats_.end() ? 0 : it->second;
}

void StatHandler::add(const std::string& type, const std::string& value, int delta) {
    if (delta == 0) return;
    // Java StatHandler.increaseStat clamps at Integer.MAX_VALUE and funnels
    // through setStat — route through set() so ServerStatHandler sees adds.
    const long long next = static_cast<long long>(get(type, value)) + delta;
    set(type, value, static_cast<int>(next > 0x7fffffffLL ? 0x7fffffffLL : next));
}

void StatHandler::set(const std::string& type, const std::string& value, int count) {
    if (type == "custom") {
        const std::string namespaced = value.find(':') == std::string::npos
            ? "minecraft:" + value : value;
        stats_[key(type, namespaced)] = count;
        return;
    }
    stats_[key(type, value)] = count;
}

int StatHandler::getCustom(const std::string& id) const {
    const std::string namespaced = id.find(':') == std::string::npos
        ? "minecraft:" + id : id;
    return get("custom", namespaced);
}

void StatHandler::addCustom(const std::string& id, int delta) {
    const std::string namespaced = id.find(':') == std::string::npos
        ? "minecraft:" + id : id;
    add("custom", namespaced, delta);
}

namespace {

const char* kTypeNames[] = {
    "mined", "crafted", "used", "broken", "picked_up", "dropped",
    "killed", "killed_by", "custom",
};

std::string_view typeOfKey(std::string_view key) {
    const auto pos = key.find(':');
    return pos == std::string_view::npos ? key : key.substr(0, pos);
}
std::string_view valueOfKey(std::string_view key) {
    const auto pos = key.find(':');
    return pos == std::string_view::npos ? std::string_view{} : key.substr(pos + 1);
}

} // namespace

void StatHandler::load(const std::filesystem::path& path) {
    stats_.clear();
    std::ifstream file(path);
    if (!file.is_open()) return;
    std::ostringstream buffer;
    buffer << file.rdbuf();
    Texts::JsonValue json;
    try {
        json = Texts::JsonValue::parse(buffer.str());
    } catch (...) {
        return;
    }
    if (!json.isObject()) return;
    const auto& statsJson = json.at("stats");
    if (!statsJson.isObject()) return;
    // New format: {"stats":{"mined":{"minecraft:stone":5},...}}.
    for (const char* type : kTypeNames) {
        if (!statsJson.contains(type)) continue;
        const auto& byValue = statsJson.at(type);
        if (!byValue.isObject()) continue;
        for (const auto& [value, count] : byValue.asObject()) {
            if (count.isNumber()) stats_[key(type, value)] = static_cast<int>(count.asNumber());
        }
    }
    // Legacy flat format: {"stats":{"mined:minecraft:stone":5}}.
    for (const auto& [entryKey, count] : statsJson.asObject()) {
        if (!count.isNumber()) continue;
        const auto type = typeOfKey(entryKey);
        bool known = false;
        for (const char* t : kTypeNames) known = known || type == t;
        if (known && stats_.find(std::string(entryKey)) == stats_.end()) {
            stats_[std::string(entryKey)] = static_cast<int>(count.asNumber());
        }
    }
}

void StatHandler::save(const std::filesystem::path& path) const {
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    Texts::JsonValue::Object statsJson;
    for (const char* type : kTypeNames) {
        Texts::JsonValue::Object byValue;
        for (const auto& [entryKey, count] : stats_) {
            if (typeOfKey(entryKey) != type) continue;
            byValue[std::string(valueOfKey(entryKey))] = Texts::JsonValue(count);
        }
        if (!byValue.empty()) statsJson[type] = Texts::JsonValue(std::move(byValue));
    }
    Texts::JsonValue::Object root;
    root["stats"] = Texts::JsonValue(std::move(statsJson));
    root["dataVersion"] = Texts::JsonValue(1);
    std::ofstream file(path, std::ios::trunc);
    if (file.is_open()) file << Texts::JsonValue(std::move(root)).dump();
}

StatHandler& handler() {
    static StatHandler instance;
    return instance;
}

} // namespace stat
