#include "world/ChunkSerializer.h"

#include "block/Blocks.h"
#include "network/Packets.h"
#include "world/gen/BiomeRegistry.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>

namespace world {
namespace {

class NbtWriter {
public:
    std::vector<std::uint8_t> data;

    void byte(std::uint8_t value) { data.push_back(value); }

    void shortValue(std::uint16_t value) {
        byte(static_cast<std::uint8_t>(value >> 8));
        byte(static_cast<std::uint8_t>(value));
    }

    void intValue(std::uint32_t value) {
        byte(static_cast<std::uint8_t>(value >> 24));
        byte(static_cast<std::uint8_t>(value >> 16));
        byte(static_cast<std::uint8_t>(value >> 8));
        byte(static_cast<std::uint8_t>(value));
    }

    void longValue(std::uint64_t value) {
        intValue(static_cast<std::uint32_t>(value >> 32));
        intValue(static_cast<std::uint32_t>(value));
    }

    void stringValue(const std::string& value) {
        if (value.size() > 65535) throw std::runtime_error("NBT string is too long");
        shortValue(static_cast<std::uint16_t>(value.size()));
        data.insert(data.end(), value.begin(), value.end());
    }

    void header(std::uint8_t type, const std::string& name) {
        byte(type);
        stringValue(name);
    }

    void endCompound() { byte(0); }

    void intTag(const std::string& name, std::int32_t value) {
        header(3, name);
        intValue(static_cast<std::uint32_t>(value));
    }

    void longTag(const std::string& name, std::int64_t value) {
        header(4, name);
        longValue(static_cast<std::uint64_t>(value));
    }

    void byteTag(const std::string& name, std::uint8_t value) {
        header(1, name);
        byte(value);
    }

    void stringTag(const std::string& name, const std::string& value) {
        header(8, name);
        stringValue(value);
    }

    void emptyList(const std::string& name, std::uint8_t elementType = 10) {
        header(9, name);
        byte(elementType);
        intValue(0);
    }

    void emptyCompound(const std::string& name) {
        header(10, name);
        endCompound();
    }
};

struct NbtTag {
    std::uint8_t type = 0;
    std::int64_t number = 0;
    std::string string;
    std::vector<std::uint8_t> bytes;
    std::vector<std::int32_t> ints;
    std::vector<std::uint64_t> longs;
    std::vector<NbtTag> list;
    std::unordered_map<std::string, NbtTag> compound;
};

class NbtReader {
public:
    explicit NbtReader(const std::vector<std::uint8_t>& bytes) : bytes_(bytes) {}

    NbtTag readRoot() {
        const std::uint8_t type = byte();
        if (type != 10) throw std::runtime_error("Chunk NBT root is not a compound");
        readString();
        return readPayload(type);
    }

private:
    std::uint8_t byte() {
        require(1);
        return bytes_[position_++];
    }

    std::uint16_t unsignedShort() {
        return static_cast<std::uint16_t>((static_cast<std::uint16_t>(byte()) << 8) | byte());
    }

    std::uint32_t unsignedInt() {
        return (static_cast<std::uint32_t>(byte()) << 24) |
               (static_cast<std::uint32_t>(byte()) << 16) |
               (static_cast<std::uint32_t>(byte()) << 8) | byte();
    }

    std::uint64_t unsignedLong() {
        return (static_cast<std::uint64_t>(unsignedInt()) << 32) | unsignedInt();
    }

    std::string readString() {
        const std::size_t length = unsignedShort();
        require(length);
        std::string value(bytes_.begin() + position_, bytes_.begin() + position_ + length);
        position_ += length;
        return value;
    }

    void require(std::size_t count) const {
        if (count > bytes_.size() - std::min(position_, bytes_.size())) {
            throw std::runtime_error("Truncated chunk NBT");
        }
    }

    NbtTag readPayload(std::uint8_t type) {
        NbtTag tag;
        tag.type = type;
        switch (type) {
            case 1:
                tag.number = static_cast<std::int8_t>(byte());
                break;
            case 2:
                tag.number = static_cast<std::int16_t>(unsignedShort());
                break;
            case 3:
                tag.number = static_cast<std::int32_t>(unsignedInt());
                break;
            case 4:
                tag.number = static_cast<std::int64_t>(unsignedLong());
                break;
            case 5:
                require(4);
                position_ += 4;
                break;
            case 6:
                require(8);
                position_ += 8;
                break;
            case 7: {
                const std::uint32_t length = unsignedInt();
                require(length);
                tag.bytes.assign(bytes_.begin() + position_, bytes_.begin() + position_ + length);
                position_ += length;
                break;
            }
            case 8:
                tag.string = readString();
                break;
            case 9: {
                const std::uint8_t elementType = byte();
                const std::uint32_t length = unsignedInt();
                if (length > bytes_.size()) throw std::runtime_error("Invalid NBT list length");
                tag.list.reserve(length);
                for (std::uint32_t i = 0; i < length; ++i) tag.list.push_back(readPayload(elementType));
                break;
            }
            case 10:
                while (true) {
                    const std::uint8_t childType = byte();
                    if (childType == 0) break;
                    const std::string name = readString();
                    tag.compound.emplace(name, readPayload(childType));
                }
                break;
            case 11: {
                const std::uint32_t length = unsignedInt();
                if (length > bytes_.size() / 4) throw std::runtime_error("Invalid NBT int array length");
                tag.ints.reserve(length);
                for (std::uint32_t i = 0; i < length; ++i) tag.ints.push_back(static_cast<std::int32_t>(unsignedInt()));
                break;
            }
            case 12: {
                const std::uint32_t length = unsignedInt();
                if (length > bytes_.size() / 8) throw std::runtime_error("Invalid NBT long array length");
                tag.longs.reserve(length);
                for (std::uint32_t i = 0; i < length; ++i) tag.longs.push_back(unsignedLong());
                break;
            }
            default:
                throw std::runtime_error("Unsupported NBT tag type");
        }
        return tag;
    }

    const std::vector<std::uint8_t>& bytes_;
    std::size_t position_ = 0;
};

const NbtTag* findTag(const NbtTag& compound, const std::string& name, std::uint8_t type) {
    const auto found = compound.compound.find(name);
    return found != compound.compound.end() && found->second.type == type ? &found->second : nullptr;
}

std::int32_t biomeRegistryId(const std::string& name) {
    static const std::unordered_map<std::string, std::int32_t> ids = {
        {"ocean", 0}, {"plains", 1}, {"desert", 2}, {"mountains", 3},
        {"forest", 4}, {"taiga", 5}, {"swamp", 6}, {"river", 7},
        {"nether", 8}, {"the_end", 9}, {"frozen_ocean", 10},
        {"frozen_river", 11}, {"snowy_tundra", 12}, {"snowy_mountains", 13},
        {"mushroom_fields", 14}, {"mushroom_field_shore", 15}, {"beach", 16},
        {"desert_hills", 17}, {"wooded_hills", 18}, {"taiga_hills", 19},
        {"mountain_edge", 20}, {"jungle", 21}, {"jungle_hills", 22},
        {"jungle_edge", 23}, {"deep_ocean", 24}, {"stone_shore", 25},
        {"snowy_beach", 26}, {"birch_forest", 27}, {"birch_forest_hills", 28},
        {"dark_forest", 29}, {"snowy_taiga", 30}, {"snowy_taiga_hills", 31},
        {"giant_tree_taiga", 32}, {"giant_tree_taiga_hills", 33},
        {"wooded_mountains", 34}, {"savanna", 35}, {"savanna_plateau", 36},
        {"badlands", 37}, {"wooded_badlands_plateau", 38}, {"badlands_plateau", 39},
        {"small_end_islands", 40}, {"end_midlands", 41}, {"end_highlands", 42},
        {"end_barrens", 43}, {"warm_ocean", 44}, {"lukewarm_ocean", 45},
        {"cold_ocean", 46}, {"deep_warm_ocean", 47}, {"deep_lukewarm_ocean", 48},
        {"deep_cold_ocean", 49}, {"deep_frozen_ocean", 50}, {"the_void", 127},
        {"sunflower_plains", 129}, {"desert_lakes", 130}, {"gravelly_mountains", 131},
        {"flower_forest", 132}, {"taiga_mountains", 133}, {"swamp_hills", 134},
        {"ice_spikes", 140}, {"modified_jungle", 149}, {"modified_jungle_edge", 151},
        {"tall_birch_forest", 155}, {"tall_birch_hills", 156}, {"dark_forest_hills", 157},
        {"snowy_taiga_mountains", 158}, {"giant_spruce_taiga", 160},
        {"giant_spruce_taiga_hills", 161}, {"modified_gravelly_mountains", 162},
        {"shattered_savanna", 163}, {"shattered_savanna_plateau", 164},
        {"eroded_badlands", 165}, {"modified_wooded_badlands_plateau", 166},
        {"modified_badlands_plateau", 167}, {"bamboo_jungle", 168},
        {"bamboo_jungle_hills", 169}
    };
    const auto found = ids.find(name);
    return found == ids.end() ? 1 : found->second;
}

std::uint8_t biomeRawId(std::int32_t registryId) {
    for (const gen::BiomeDefinition& biome : gen::BiomeRegistry::all()) {
        if (biomeRegistryId(biome.name) == registryId) return biome.id;
    }
    return 1;
}

// "k=v;k=v" (Blocks::stateKeyOf form) -> property map for NBT Properties.
std::unordered_map<std::string, std::string>
propsFromStateKey(const std::string& key) {
    std::unordered_map<std::string, std::string> props;
    std::size_t start = 0;
    while (start <= key.size()) {
        const std::size_t sep = key.find(';', start);
        const std::string token = key.substr(
            start, sep == std::string::npos ? std::string::npos : sep - start);
        const std::size_t eq = token.find('=');
        if (eq != std::string::npos)
            props[token.substr(0, eq)] = token.substr(eq + 1);
        if (sep == std::string::npos) break;
        start = sep + 1;
    }
    return props;
}

std::vector<std::uint64_t> packPaletteIndices(const std::array<std::uint16_t, 4096>& indices,
                                               std::size_t paletteSize) {
    const int bits = std::max(4, static_cast<int>(std::ceil(std::log2(static_cast<double>(paletteSize)))));
    const int valuesPerLong = 64 / bits;
    const std::uint64_t mask = (std::uint64_t{1} << bits) - 1;
    std::vector<std::uint64_t> packed((indices.size() + valuesPerLong - 1) / valuesPerLong, 0);
    for (std::size_t i = 0; i < indices.size(); ++i) {
        packed[i / valuesPerLong] |= (static_cast<std::uint64_t>(indices[i]) & mask)
                                     << ((i % valuesPerLong) * bits);
    }
    return packed;
}

bool writeSection(NbtWriter& list, const network::WorldSnapshot& snapshot,
                  int chunkX, int chunkZ, int sectionY) {
    std::array<std::uint16_t, 4096> blockIds{};
    std::vector<std::uint16_t> palette{0};
    std::unordered_map<std::uint16_t, std::uint16_t> paletteIndices{{0, 0}};

    const int startX = chunkX * 16 - snapshot.originX;
    const int startZ = chunkZ * 16 - snapshot.originZ;
    for (int y = 0; y < 16; ++y) {
        for (int z = 0; z < 16; ++z) {
            for (int x = 0; x < 16; ++x) {
                const int worldY = sectionY * 16 + y;
                const std::uint16_t id = snapshot.getBlock(startX + x, worldY, startZ + z);
                if (id == 0) continue;
                auto inserted = paletteIndices.emplace(id, static_cast<std::uint16_t>(palette.size()));
                if (inserted.second) palette.push_back(id);
                blockIds[static_cast<std::size_t>((y << 8) | (z << 4) | x)] = inserted.first->second;
            }
        }
    }
    if (palette.size() == 1) return false;

    // NBT list elements are raw payloads: no per-element type/name header.
    // The section compound begins directly with its tags and ends with 0x00.
    list.byteTag("Y", static_cast<std::uint8_t>(sectionY));
    list.header(9, "Palette");
    list.byte(10);
    list.intValue(static_cast<std::uint32_t>(palette.size()));
    for (std::uint16_t id : palette) {
        list.stringTag("Name", block::Blocks::getName(static_cast<block::BlockId>(id)));
        // Java chunk palettes carry block-state Properties; write them for
        // state variants so stairs/logs/doors/etc. survive a reload.
        const std::string stateKey =
            block::Blocks::stateKeyOf(static_cast<block::BlockId>(id));
        if (!stateKey.empty()) {
            list.header(10, "Properties");
            for (const auto& [k, v] : propsFromStateKey(stateKey))
                list.stringTag(k, v);
            list.endCompound();
        }
        list.endCompound();
    }

    const auto packed = packPaletteIndices(blockIds, palette.size());
    list.header(12, "BlockStates");
    list.intValue(static_cast<std::uint32_t>(packed.size()));
    for (std::uint64_t value : packed) list.longValue(value);
    list.endCompound();
    return true;
}

} // namespace

std::vector<std::uint8_t> ChunkSerializer::serialize(const network::WorldSnapshot& snapshot,
                                                      int chunkX, int chunkZ,
                                                      std::int64_t lastUpdate) {
    if (!snapshot.isValid()) throw std::invalid_argument("Cannot serialize an invalid chunk snapshot");
    if (snapshot.minY != 0 || snapshot.height < 256) {
        throw std::invalid_argument("Java 1.14 chunk serialization requires world Y 0 through 255");
    }

    NbtWriter nbt;
    nbt.header(10, "");
    nbt.intTag("DataVersion", 1976);
    nbt.header(10, "Level");
    nbt.intTag("xPos", chunkX);
    nbt.intTag("zPos", chunkZ);
    nbt.longTag("LastUpdate", lastUpdate);
    nbt.longTag("InhabitedTime", 0);
    nbt.stringTag("Status", "full");

    nbt.header(9, "Sections");
    nbt.byte(10);
    const std::size_t listLengthOffset = nbt.data.size();
    nbt.intValue(0);
    std::uint32_t sectionCount = 0;
    for (int sectionY = 0; sectionY < 16; ++sectionY) {
        if (writeSection(nbt, snapshot, chunkX, chunkZ, sectionY)) ++sectionCount;
    }
    nbt.data[listLengthOffset] = static_cast<std::uint8_t>(sectionCount >> 24);
    nbt.data[listLengthOffset + 1] = static_cast<std::uint8_t>(sectionCount >> 16);
    nbt.data[listLengthOffset + 2] = static_cast<std::uint8_t>(sectionCount >> 8);
    nbt.data[listLengthOffset + 3] = static_cast<std::uint8_t>(sectionCount);

    nbt.header(11, "Biomes");
    nbt.intValue(256);
    const int chunkStartX = chunkX * 16 - snapshot.originX;
    const int chunkStartZ = chunkZ * 16 - snapshot.originZ;
    for (int z = 0; z < 16; ++z) {
        for (int x = 0; x < 16; ++x) {
            std::int32_t id = 1;
            const int localX = chunkStartX + x;
            const int localZ = chunkStartZ + z;
            if (localX >= 0 && localX < snapshot.width && localZ >= 0 && localZ < snapshot.depth &&
                !snapshot.biomes.empty()) {
                const std::uint8_t biomeId = snapshot.biomes[static_cast<std::size_t>(localZ) * snapshot.width + localX];
                id = biomeRegistryId(gen::BiomeRegistry::fromRawId(biomeId).name);
            }
            nbt.intValue(static_cast<std::uint32_t>(id));
        }
    }

    nbt.emptyList("TileEntities");
    nbt.emptyList("Entities");
    nbt.emptyList("TileTicks");
    nbt.emptyList("LiquidTicks");
    nbt.header(9, "PostProcessing");
    nbt.byte(9);
    nbt.intValue(16);
    for (int section = 0; section < 16; ++section) {
        nbt.byte(2);
        nbt.intValue(0);
    }
    nbt.emptyCompound("Heightmaps");
    nbt.header(10, "Structures");
    nbt.emptyCompound("Starts");
    nbt.emptyCompound("References");
    nbt.endCompound();
    nbt.endCompound();
    nbt.endCompound();
    return std::move(nbt.data);
}

bool ChunkSerializer::deserialize(const std::vector<std::uint8_t>& bytes,
                                  int chunkX, int chunkZ,
                                  network::WorldSnapshot& snapshot) {
    if (!snapshot.isValid() || snapshot.minY != 0 || snapshot.height < 256) return false;
    const int localStartX = chunkX * 16 - snapshot.originX;
    const int localStartZ = chunkZ * 16 - snapshot.originZ;
    if (localStartX < 0 || localStartZ < 0 || localStartX + 16 > snapshot.width ||
        localStartZ + 16 > snapshot.depth) return false;

    try {
        const NbtTag root = NbtReader(bytes).readRoot();
        const NbtTag* level = findTag(root, "Level", 10);
        if (!level) return false;
        const NbtTag* xPos = findTag(*level, "xPos", 3);
        const NbtTag* zPos = findTag(*level, "zPos", 3);
        const NbtTag* sections = findTag(*level, "Sections", 9);
        if (!xPos || !zPos || xPos->number != chunkX || zPos->number != chunkZ || !sections) return false;

        std::array<std::uint16_t, 65536> chunkBlocks{};
        for (const NbtTag& section : sections->list) {
            if (section.type != 10) continue;
            const NbtTag* yTag = findTag(section, "Y", 1);
            const NbtTag* paletteTag = findTag(section, "Palette", 9);
            // Vanilla omits BlockStates for single-entry palettes
            // (uniform sections) — only require it for multi-entry ones.
            const NbtTag* statesTag = findTag(section, "BlockStates", 12);
            if (!yTag || !paletteTag || paletteTag->list.empty()) continue;
            const int sectionY = static_cast<std::int8_t>(yTag->number);
            if (sectionY < 0 || sectionY >= 16) continue;

            std::vector<std::uint16_t> palette;
            palette.reserve(paletteTag->list.size());
            for (const NbtTag& paletteEntry : paletteTag->list) {
                const NbtTag* name = findTag(paletteEntry, "Name", 8);
                if (!name) {
                    palette.push_back(0);
                    continue;
                }
                std::unordered_map<std::string, std::string> props;
                if (const NbtTag* propsTag = findTag(paletteEntry, "Properties", 10)) {
                    for (const auto& [k, v] : propsTag->compound)
                        if (v.type == 8) props[k] = v.string;
                }
                palette.push_back(static_cast<std::uint16_t>(
                    block::Blocks::stateId(name->string, props)));
            }
            if (palette.size() == 1) {
                std::fill_n(chunkBlocks.begin() + sectionY * 4096, 4096, palette.front());
                continue;
            }
            // Multi-entry palette without BlockStates is malformed in
            // vanilla — leave the section as air rather than failing.
            if (!statesTag) continue;
            const int bits = std::max(4, static_cast<int>(std::ceil(std::log2(static_cast<double>(palette.size())))));
            const int valuesPerLong = 64 / bits;
            if (statesTag->longs.size() < static_cast<std::size_t>((4096 + valuesPerLong - 1) / valuesPerLong)) return false;
            const std::uint64_t mask = (std::uint64_t{1} << bits) - 1;
            for (std::size_t index = 0; index < 4096; ++index) {
                const std::uint64_t value = (statesTag->longs[index / valuesPerLong] >>
                    ((index % valuesPerLong) * bits)) & mask;
                if (value >= palette.size()) return false;
                chunkBlocks[static_cast<std::size_t>(sectionY) * 4096 + index] = palette[value];
            }
        }

        std::array<std::uint8_t, 256> chunkBiomes{};
        chunkBiomes.fill(1);
        if (const NbtTag* biomes = findTag(*level, "Biomes", 11)) {
            if (biomes->ints.size() == chunkBiomes.size()) {
                for (std::size_t i = 0; i < chunkBiomes.size(); ++i) chunkBiomes[i] = biomeRawId(biomes->ints[i]);
            }
        }

        for (int y = 0; y < 256; ++y) {
            for (int z = 0; z < 16; ++z) {
                for (int x = 0; x < 16; ++x) {
                    const std::size_t localIndex =
                        (static_cast<std::size_t>(y) * snapshot.depth + localStartZ + z) * snapshot.width + localStartX + x;
                    snapshot.blocks[localIndex] = chunkBlocks[static_cast<std::size_t>(y) * 256 + z * 16 + x];
                }
            }
        }
        if (!snapshot.biomes.empty()) {
            for (int z = 0; z < 16; ++z) {
                for (int x = 0; x < 16; ++x) {
                    const std::uint8_t biome = chunkBiomes[z * 16 + x];
                    const std::size_t index = static_cast<std::size_t>(localStartZ + z) * snapshot.width + localStartX + x;
                    snapshot.biomes[index] = biome;
                }
            }
        }
        return true;
    } catch (const std::exception&) {
        return false;
    }
}

} // namespace world