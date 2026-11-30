#pragma once

#include <filesystem>
#include <initializer_list>
#include <string>
#include <string_view>

namespace item {

// Loads data/minecraft/tags/blocks (the same datapack resource root used by
// recipes/loot tables) so tool behaviour can be driven by vanilla tag data
// instead of duplicating every block list in C++.
class ToolData {
public:
    static void initialize(const std::filesystem::path& assetRoot);
    static void reset();

    // True when the namespaced block name is a member of any requested block
    // tag after expanding nested "#tag" references.
    static bool matchesAnyTag(const std::string& blockName,
                              std::initializer_list<std::string_view> tags);

private:
    ToolData() = delete;
};

} // namespace item
