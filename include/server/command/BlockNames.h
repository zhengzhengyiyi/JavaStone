#pragma once

#include "block/Blocks.h"
#include "server/command/CommandArgs.h"

#include <string>
#include <unordered_map>
#include <vector>

namespace server::command {

// Parses "name[prop=val,...]" into the block identifier and a property map.
// Names without a namespace get "minecraft:" prepended.
inline void parseBlockStateArg(const std::string& arg, std::string& outName,
                               std::unordered_map<std::string, std::string>& outProps) {
    outName = arg;
    outProps.clear();
    const auto lb = arg.find('[');
    if (lb == std::string::npos) {
        if (outName.find(':') == std::string::npos) outName = "minecraft:" + outName;
        return;
    }
    const auto rb = arg.rfind(']');
    outName = arg.substr(0, lb);
    if (outName.find(':') == std::string::npos) outName = "minecraft:" + outName;
    if (rb == std::string::npos || rb <= lb) return;
    const std::string props = arg.substr(lb + 1, rb - lb - 1);
    size_t start = 0;
    while (start <= props.size()) {
        const auto comma = props.find(',', start);
        const std::string pair = props.substr(
            start, comma == std::string::npos ? std::string::npos : comma - start);
        const auto eq = pair.find('=');
        if (eq != std::string::npos && eq > 0) {
            outProps[pair.substr(0, eq)] = pair.substr(eq + 1);
        }
        if (comma == std::string::npos) break;
        start = comma + 1;
    }
}

// Mode string -> int: 0=replace 1=destroy 2=keep. Returns -1 when invalid.
inline int parseFillMode(const std::string& mode) {
    if (mode.empty() || mode == "replace") return 0;
    if (mode == "destroy") return 1;
    if (mode == "keep") return 2;
    return -1;
}

// Prefix-filtered block identifiers from the server registry for chat
// suggestions ("sto" -> "minecraft:stone", ...).
inline std::vector<std::string> suggestBlockNames(const std::string& prefix) {
    std::vector<std::string> out;
    for (const auto& entry : block::Blocks::registry().entries()) {
        const std::string& id = entry.identifier;
        if (id.compare(0, prefix.size(), prefix) == 0) {
            out.push_back(id);
            if (out.size() >= 40) break;
        }
    }
    return out;
}

} // namespace server::command
