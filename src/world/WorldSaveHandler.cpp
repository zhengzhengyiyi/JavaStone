#include "world/WorldSaveHandler.h"
#include "util/Logger.h"

#include "network/Packets.h"
#include "world/ChunkSerializer.h"
#include "world/ChunkDistance.h"
#include "world/WorldGenProgress.h"
#include "world/level/LevelProperties.h"
#include "world/level/storage/LevelStorageException.h"
#include "server/command/GameRule.h"
#include "nbt/NbtIo.h"
#include "nbt/CompoundTag.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <cmath>
#include <fstream>
#include <filesystem>
#include <iostream>
#include <iterator>
#include <map>
#include <set>
#include <tuple>
#include <utility>
#include <vector>

#include <zlib.h>

// Placeholder forward declarations for missing types
class DataFixer;
class PlayerEntity;
class CompoundTag;
class MinecraftServer;
class StructureManager;

namespace world {
namespace {

constexpr std::size_t REGION_HEADER_SIZE = 8192;
constexpr std::size_t REGION_SECTOR_SIZE = 4096;
constexpr std::size_t REGION_CHUNK_COUNT = 1024;
constexpr std::int32_t JAVA_1_14_4_DATA_VERSION = 1976;

class NbtWriter {
public:
    void tag(std::uint8_t type, const std::string& name) {
        bytes_.push_back(type);
        string(name);
    }
    void string(const std::string& value) {
        putU16(static_cast<std::uint16_t>(value.size()));
        bytes_.insert(bytes_.end(), value.begin(), value.end());
    }
    void byte(std::uint8_t value) { bytes_.push_back(value); }
    void shortValue(std::int16_t value) { putU16(static_cast<std::uint16_t>(value)); }
    void intValue(std::int32_t value) { putU32(static_cast<std::uint32_t>(value)); }
    void longValue(std::int64_t value) { putU64(static_cast<std::uint64_t>(value)); }
    void floatValue(float value) {
        std::uint32_t bits = 0;
        std::memcpy(&bits, &value, sizeof(bits));
        putU32(bits);
    }
    void doubleValue(double value) {
        std::uint64_t bits = 0;
        std::memcpy(&bits, &value, sizeof(bits));
        putU64(bits);
    }
    void endCompound() { bytes_.push_back(0); }
    void list(std::uint8_t elementType, const std::vector<double>& values) {
        byte(elementType);
        intValue(static_cast<std::int32_t>(values.size()));
        for (double value : values) doubleValue(value);
    }
    void floatList(const std::vector<float>& values) {
        byte(5);
        intValue(static_cast<std::int32_t>(values.size()));
        for (float value : values) floatValue(value);
    }
    void stringList(const std::vector<std::string>& values) {
        byte(8);
        intValue(static_cast<std::int32_t>(values.size()));
        for (const std::string& value : values) string(value);
    }
    void emptyCompound(const std::string& name) {
        tag(10, name);
        endCompound();
    }
    const std::vector<std::uint8_t>& data() const { return bytes_; }

private:
    void putU16(std::uint16_t value) {
        bytes_.push_back(static_cast<std::uint8_t>(value >> 8));
        bytes_.push_back(static_cast<std::uint8_t>(value));
    }
    void putU32(std::uint32_t value) {
        bytes_.push_back(static_cast<std::uint8_t>(value >> 24));
        bytes_.push_back(static_cast<std::uint8_t>(value >> 16));
        bytes_.push_back(static_cast<std::uint8_t>(value >> 8));
        bytes_.push_back(static_cast<std::uint8_t>(value));
    }
    void putU64(std::uint64_t value) {
        putU32(static_cast<std::uint32_t>(value >> 32));
        putU32(static_cast<std::uint32_t>(value));
    }
    std::vector<std::uint8_t> bytes_;
};

// Java FlatChunkGeneratorConfig.toDynamic(NbtOps) — the generatorOptions
// compound stored in level.dat for flat worlds.
void writeFlatGeneratorOptions(NbtWriter& writer, const FlatWorldOptions& flat) {
    writer.tag(10, "generatorOptions");
    writer.tag(9, "layers");
    writer.byte(10);
    writer.intValue(static_cast<std::int32_t>(flat.layers.size()));
    for (const FlatLayer& layer : flat.layers) {
        writer.byte(3);
        writer.string("height");
        writer.intValue(layer.height);
        writer.byte(8);
        writer.string("block");
        writer.string(layer.block);
        writer.byte(0);
    }
    writer.tag(8, "biome");
    writer.string(flat.biome);
    if (!flat.structures.empty()) {
        writer.tag(10, "structures");
        for (const auto& entry : flat.structures) {
            writer.tag(10, entry.first);
            for (const auto& kv : entry.second) {
                writer.tag(8, kv.first);
                writer.string(kv.second);
            }
            writer.endCompound();
        }
        writer.endCompound();
    }
    writer.endCompound();
}

// Java CustomizeBuffetLevelScreen.getGeneratorTag — biome_source +
// chunk_generator compounds under generatorOptions.
void writeBuffetGeneratorOptions(NbtWriter& writer, const BuffetWorldOptions& buffet) {
    writer.tag(10, "generatorOptions");
    writer.tag(10, "biome_source");
    writer.tag(8, "type");
    writer.string("minecraft:" + buffet.biomeSourceType);
    writer.tag(10, "options");
    writer.tag(9, "biomes");
    writer.byte(8);
    writer.intValue(static_cast<std::int32_t>(buffet.biomes.size()));
    for (const std::string& biome : buffet.biomes) writer.string(biome);
    if (buffet.biomeSourceType == "checkerboard") {
        writer.tag(3, "size");
        writer.intValue(buffet.biomeSize);
    }
    writer.endCompound();
    writer.endCompound();
    writer.tag(10, "chunk_generator");
    writer.tag(8, "type");
    writer.string("minecraft:" + buffet.generatorType);
    writer.tag(10, "options");
    writer.tag(8, "default_block");
    writer.string(buffet.defaultBlock);
    writer.tag(8, "default_fluid");
    writer.string(buffet.defaultFluid);
    writer.endCompound();
    writer.endCompound();
    writer.endCompound();
}

// Java LevelProperties.updateProperties — serialize a LevelProperties model
// into the level.dat "Data" compound (the root "" compound is opened by the
// caller). Player data is not part of this tag; it goes through
// savePlayerData like vanilla's playerdata/*.dat.
void writeLevelPropertiesData(NbtWriter& writer, const level::LevelProperties& props) {
    writer.tag(10, "Data");
    writer.tag(1, "WasModded");
    writer.byte(props.modded ? 1 : 0);
    writer.tag(10, "Version");
    writer.tag(8, "Name");
    writer.string("1.14.4");
    writer.tag(3, "Id");
    writer.intValue(JAVA_1_14_4_DATA_VERSION);
    writer.tag(1, "Snapshot");
    writer.byte(0);
    writer.endCompound();
    writer.tag(3, "DataVersion");
    writer.intValue(props.dataVersion >= 0 ? props.dataVersion : JAVA_1_14_4_DATA_VERSION);
    writer.tag(4, "RandomSeed");
    writer.longValue(static_cast<std::uint64_t>(props.seed));
    writer.tag(8, "generatorName");
    writer.string(generatorTypeStoredName(props.generatorType));
    writer.tag(3, "generatorVersion");
    writer.intValue(props.generatorVersion);
    if (props.generatorType == WorldGeneratorType::Flat &&
        !props.flatOptions.layers.empty()) {
        writeFlatGeneratorOptions(writer, props.flatOptions);
    } else if (isBuffetGeneratorType(props.generatorType)) {
        writeBuffetGeneratorOptions(writer, props.buffetOptions);
    }
    writer.tag(9, "ServerBrands");
    writer.stringList(props.serverBrands.empty()
                          ? std::vector<std::string>{"vanilla"}
                          : props.serverBrands);
    const level::LevelInfo& info = props.levelInfo();
    writer.tag(3, "GameType");
    writer.intValue(info.gameMode);
    writer.tag(1, "MapFeatures");
    writer.byte(info.structures ? 1 : 0);
    writer.tag(3, "SpawnX");
    writer.intValue(props.spawnX);
    writer.tag(3, "SpawnY");
    writer.intValue(props.spawnY);
    writer.tag(3, "SpawnZ");
    writer.intValue(props.spawnZ);
    writer.tag(4, "Time");
    writer.longValue(static_cast<std::uint64_t>(props.time));
    writer.tag(4, "DayTime");
    writer.longValue(static_cast<std::uint64_t>(props.timeOfDay));
    writer.tag(4, "LastPlayed");
    writer.longValue(std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count());
    writer.tag(8, "LevelName");
    writer.string(info.levelName);
    writer.tag(3, "version");
    writer.intValue(props.version);
    writer.tag(3, "clearWeatherTime");
    writer.intValue(props.clearWeatherTime);
    writer.tag(3, "rainTime");
    writer.intValue(props.rainTime);
    writer.tag(1, "raining");
    writer.byte(props.raining ? 1 : 0);
    writer.tag(3, "thunderTime");
    writer.intValue(props.thunderTime);
    writer.tag(1, "thundering");
    writer.byte(props.thundering ? 1 : 0);
    writer.tag(1, "hardcore");
    writer.byte(info.hardcore ? 1 : 0);
    writer.tag(1, "allowCommands");
    writer.byte(info.allowCommands ? 1 : 0);
    writer.tag(1, "bonusChest");
    writer.byte(props.bonusChest ? 1 : 0);
    writer.tag(1, "initialized");
    writer.byte(props.initialized ? 1 : 0);
    const level::WorldBorderProperties& border = props.worldBorder;
    writer.tag(6, "BorderCenterX");
    writer.doubleValue(border.centerX);
    writer.tag(6, "BorderCenterZ");
    writer.doubleValue(border.centerZ);
    writer.tag(6, "BorderSize");
    writer.doubleValue(border.size);
    writer.tag(4, "BorderSizeLerpTime");
    writer.longValue(static_cast<std::uint64_t>(border.sizeLerpTime));
    writer.tag(6, "BorderSafeZone");
    writer.doubleValue(border.safeZone);
    writer.tag(6, "BorderDamagePerBlock");
    writer.doubleValue(border.damagePerBlock);
    writer.tag(6, "BorderSizeLerpTarget");
    writer.doubleValue(border.sizeLerpTarget);
    writer.tag(6, "BorderWarningBlocks");
    writer.doubleValue(border.warningBlocks);
    writer.tag(6, "BorderWarningTime");
    writer.doubleValue(border.warningTime);
    writer.tag(1, "Difficulty");
    writer.byte(static_cast<std::uint8_t>(std::clamp(info.difficulty, 0, 3)));
    writer.tag(1, "DifficultyLocked");
    writer.byte(props.difficultyLocked ? 1 : 0);
    writer.tag(10, "GameRules");
    for (const auto& [ruleName, ruleValue] : info.gameRules) {
        writer.tag(8, ruleName);
        writer.string(ruleValue);
    }
    writer.endCompound();
    writer.tag(10, "DataPacks");
    writer.tag(9, "Enabled");
    writer.stringList(info.enabledDataPacks.empty()
                          ? std::vector<std::string>{"vanilla"}
                          : info.enabledDataPacks);
    writer.tag(9, "Disabled");
    writer.stringList(info.disabledDataPacks);
    writer.endCompound();
    writer.tag(9, "ScheduledEvents");
    writer.byte(10);
    writer.intValue(0);
    writer.tag(3, "WanderingTraderSpawnDelay");
    writer.intValue(props.wanderingTraderSpawnDelay);
    writer.tag(3, "WanderingTraderSpawnChance");
    writer.intValue(props.wanderingTraderSpawnChance);
    writer.emptyCompound("DimensionData");
    writer.endCompound();
}

std::vector<std::uint8_t> gzipCompress(const std::vector<std::uint8_t>& input) {
    z_stream stream{};
    if (deflateInit2(&stream, Z_DEFAULT_COMPRESSION, Z_DEFLATED, MAX_WBITS + 16,
                     8, Z_DEFAULT_STRATEGY) != Z_OK) return {};
    std::vector<std::uint8_t> output(compressBound(static_cast<uLong>(input.size())) + 32);
    stream.next_in = const_cast<Bytef*>(reinterpret_cast<const Bytef*>(input.data()));
    stream.avail_in = static_cast<uInt>(input.size());
    stream.next_out = output.data();
    stream.avail_out = static_cast<uInt>(output.size());
    const int result = deflate(&stream, Z_FINISH);
    if (result != Z_STREAM_END) {
        deflateEnd(&stream);
        return {};
    }
    output.resize(stream.total_out);
    deflateEnd(&stream);
    return output;
}

bool gzipDecompress(const std::vector<std::uint8_t>& input, std::vector<std::uint8_t>& output) {
    z_stream stream{};
    if (inflateInit2(&stream, MAX_WBITS + 16) != Z_OK) return false;
    stream.next_in = const_cast<Bytef*>(reinterpret_cast<const Bytef*>(input.data()));
    stream.avail_in = static_cast<uInt>(input.size());
    std::array<std::uint8_t, 4096> buffer{};
    int result = Z_OK;
    while (result == Z_OK) {
        stream.next_out = buffer.data();
        stream.avail_out = static_cast<uInt>(buffer.size());
        result = inflate(&stream, Z_NO_FLUSH);
        output.insert(output.end(), buffer.begin(), buffer.begin() + (buffer.size() - stream.avail_out));
    }
    inflateEnd(&stream);
    return result == Z_STREAM_END;
}

class NbtReader {
public:
    explicit NbtReader(const std::vector<std::uint8_t>& bytes) : bytes_(bytes) {}
    bool readWorldMetadata(SavedWorldMetadata& metadata) {
        std::uint8_t type = 0;
        std::string rootName;
        if (!readByte(type) || type != 10 || !readString(rootName)) return false;
        while (readByte(type) && type != 0) {
            std::string name;
            if (!readString(name)) return false;
            if (type == 10 && name == "Data") return readLevelData(metadata);
            if (!skipPayload(type)) return false;
        }
        return false;
    }

    // Java LevelStorage.readLevelProperties: the gzip NBT document's
    // "Data" compound into a LevelProperties model.
    bool readLevelPropertiesDocument(level::LevelProperties& props) {
        std::uint8_t type = 0;
        std::string rootName;
        if (!readByte(type) || type != 10 || !readString(rootName)) return false;
        while (readByte(type) && type != 0) {
            std::string name;
            if (!readString(name)) return false;
            if (type == 10 && name == "Data") return readLevelProperties(props);
            if (!skipPayload(type)) return false;
        }
        return false;
    }

    bool readRootCompound(SavedPlayerPosition& position) {
        std::uint8_t type = 0;
        std::string rootName;
        if (!readByte(type) || type != 10 || !readString(rootName)) return false;
        bool hasPosition = false;
        while (readByte(type) && type != 0) {
            std::string name;
            if (!readString(name)) return false;
            if (type == 9 && (name == "Pos" || name == "Rotation")) {
                std::uint8_t elementType = 0;
                std::int32_t count = 0;
                if (!readByte(elementType) || !readInt(count) || count < 0 || count > 16) return false;
                if (name == "Pos" && elementType == 6 && count >= 3) {
                    if (!readDouble(position.x) || !readDouble(position.y) || !readDouble(position.z)) return false;
                    for (int i = 3; i < count; ++i) if (!skipPayload(elementType)) return false;
                    hasPosition = true;
                } else if (name == "Rotation" && elementType == 5 && count >= 2) {
                    if (!readFloat(position.yaw) || !readFloat(position.pitch)) return false;
                    for (int i = 2; i < count; ++i) if (!skipPayload(elementType)) return false;
                } else {
                    for (int i = 0; i < count; ++i) if (!skipPayload(elementType)) return false;
                }
            } else if (type == 1 && name == "OnGround") {
                std::uint8_t value = 0;
                if (!readByte(value)) return false;
                position.onGround = value != 0;
            } else if (type == 3 && name == "SelectedItemSlot") {
                std::int32_t value = 0;
                if (!readInt(value)) return false;
                position.selectedSlot = value;
            } else if (type == 5 && name == "XpP") {
                if (!readFloat(position.experienceProgress)) return false;
            } else if (type == 3 && name == "XpLevel") {
                if (!readInt(position.experienceLevel)) return false;
            } else if (type == 3 && name == "XpTotal") {
                if (!readInt(position.totalExperience)) return false;
            } else if (type == 3 && name == "Dimension") {
                std::int32_t value = 0;
                if (!readInt(value)) return false;
                position.dimension = value;
            } else if (type == 9 && name == "Inventory") {
                if (!readInventory(position.inventory)) return false;
            } else if (type == 9 && name == "ActiveEffects") {
                if (!readActiveEffects(position.activeEffects)) return false;
            } else if (type == 5 && name == "Health") {
                if (!readFloat(position.health)) return false;
            } else if (type == 2 && name == "Air") {
                std::int16_t value = 0;
                if (!readShort(value)) return false;
                position.air = value;
            } else if (type == 2 && name == "Fire") {
                std::int16_t value = 0;
                if (!readShort(value)) return false;
                position.fireTicks = value;
            } else if (type == 5 && name == "AbsorptionAmount") {
                if (!readFloat(position.absorptionAmount)) return false;
            } else if (type == 1 && name == "foodLevel") {
                std::uint8_t value = 0;
                if (!readByte(value)) return false;
                position.foodLevel = value;
            } else if (type == 5 && (name == "foodSaturationLevel" ||
                                     name == "Saturation")) {
                // Java HungerManager writes foodSaturationLevel; "Saturation"
                // is the legacy pre-flattened name kept for old saves.
                if (!readFloat(position.saturation)) return false;
            } else if (type == 5 && name == "foodExhaustionLevel") {
                if (!readFloat(position.foodExhaustionLevel)) return false;
            } else if (type == 3 && name == "foodTickTimer") {
                if (!readInt(position.foodTickTimer)) return false;
            } else if (type == 10 && name == "abilities") {
                if (!readAbilities(position)) return false;
            } else if (type == 1 && name == "seenCredits") {
                std::uint8_t value = 0;
                if (!readByte(value)) return false;
                position.seenCredits = value != 0;
            } else if (!skipPayload(type)) {
                return false;
            }
        }
        return hasPosition;
    }

    // Locates the payload byte range [begin, end) of a string entry inside a
    // named root-level compound (e.g. "Data" -> "LevelName" in level.dat).
    bool findNamedStringPayload(const std::string& compound, const std::string& entry,
                                std::size_t& begin, std::size_t& end) {
        std::uint8_t type = 0;
        std::string rootName;
        if (!readByte(type) || type != 10 || !readString(rootName)) return false;
        while (readByte(type) && type != 0) {
            std::string name;
            if (!readString(name)) return false;
            if (type == 10 && name == compound) {
                while (readByte(type) && type != 0) {
                    std::string childName;
                    if (!readString(childName)) return false;
                    if (type == 8 && childName == entry) {
                        begin = offset_;
                        std::string ignored;
                        if (!readString(ignored)) return false;
                        end = offset_;
                        return true;
                    }
                    if (!skipPayload(type)) return false;
                }
                return false;
            }
            if (!skipPayload(type)) return false;
        }
        return false;
    }

    // Parses one entities-region chunk record: root compound "" containing
    // an "Entities" list of compounds (Java's entity chunk format).
    bool readEntitiesChunk(std::vector<SavedEntity>& entities) {
        std::uint8_t type = 0;
        std::string rootName;
        if (!readByte(type) || type != 10 || !readString(rootName)) return false;
        while (readByte(type) && type != 0) {
            std::string name;
            if (!readString(name)) return false;
            if (type == 9 && name == "Entities") {
                std::uint8_t elementType = 0;
                std::int32_t length = 0;
                if (!readByte(elementType) || !readInt(length) ||
                    elementType != 10 || length < 0 || length > 100000) return false;
                for (int i = 0; i < length; ++i) {
                    SavedEntity entity;
                    std::uint8_t childType = 0;
                    while (readByte(childType) && childType != 0) {
                        std::string field;
                        if (!readString(field)) return false;
                        if (childType == 8 && field == "id") {
                            if (!readString(entity.identifier)) return false;
                        } else if (childType == 8 && field == "EntityVariant") {
                            if (!readString(entity.entityVariant)) return false;
                        } else if (childType == 3 && field == "EntityId") {
                            if (!readInt(entity.id)) return false;
                        } else if (childType == 5 && field == "Health") {
                            if (!readFloat(entity.health)) return false;
                        } else if (childType == 1 && field == "OnGround") {
                            std::uint8_t v = 0;
                            if (!readByte(v)) return false;
                            entity.onGround = v != 0;
                        } else if (childType == 9 && field == "Pos") {
                            std::uint8_t elem = 0;
                            std::int32_t len = 0;
                            if (!readByte(elem) || !readInt(len) || elem != 6 || len != 3)
                                return false;
                            if (!readDouble(entity.x) || !readDouble(entity.y) ||
                                !readDouble(entity.z)) return false;
                        } else if (childType == 9 && field == "Rotation") {
                            std::uint8_t elem = 0;
                            std::int32_t len = 0;
                            if (!readByte(elem) || !readInt(len) || elem != 5 || len != 2)
                                return false;
                            if (!readFloat(entity.yaw) || !readFloat(entity.pitch)) return false;
                        } else if (childType == 10 && field == "Item") {
                            std::uint8_t itemType = 0;
                            while (readByte(itemType) && itemType != 0) {
                                std::string itemField;
                                if (!readString(itemField)) return false;
                                if (itemType == 2 && itemField == "id") {
                                    std::int16_t v = 0;
                                    if (!readShort(v)) return false;
                                    entity.itemId = v;
                                } else if (itemType == 1 && itemField == "Count") {
                                    std::uint8_t v = 0;
                                    if (!readByte(v)) return false;
                                    entity.count = v;
                                } else if (itemType == 8 && itemField == "item") {
                                    if (!readString(entity.itemIdentifier)) return false;
                                } else if (itemType == 8 && itemField == "enchants") {
                                    if (!readString(entity.itemEnchants)) return false;
                                } else if (!skipPayload(itemType)) {
                                    return false;
                                }
                            }
                            if (itemType != 0) return false;
                            entity.item = true;
                        } else if (childType == 10 && field == "VillagerData") {
                            entity.villager = true;
                            std::uint8_t vType = 0;
                            while (readByte(vType) && vType != 0) {
                                std::string vField;
                                if (!readString(vField)) return false;
                                if (vType == 3 && vField == "Type") {
                                    if (!readInt(entity.villagerType)) return false;
                                } else if (vType == 3 && vField == "Profession") {
                                    if (!readInt(entity.villagerProfession)) return false;
                                } else if (vType == 3 && vField == "Level") {
                                    if (!readInt(entity.villagerLevel)) return false;
                                } else if (vType == 3 && vField == "Xp") {
                                    if (!readInt(entity.villagerExperience)) return false;
                                } else if (vType == 9 && vField == "Uses") {
                                    std::uint8_t elem = 0;
                                    std::int32_t len = 0;
                                    if (!readByte(elem) || !readInt(len) ||
                                        elem != 3 || len < 0 || len > 1000)
                                        return false;
                                    entity.villagerOfferUses.resize(len);
                                    for (int i = 0; i < len; ++i)
                                        if (!readInt(entity.villagerOfferUses[i]))
                                            return false;
                                } else if (!skipPayload(vType)) {
                                    return false;
                                }
                            }
                            if (vType != 0) return false;
                        } else if (childType == 10 && field == "Boat") {
                            std::uint8_t bType = 0;
                            while (readByte(bType) && bType != 0) {
                                std::string bField;
                                if (!readString(bField)) return false;
                                if (bType == 8 && bField == "Type") {
                                    if (!readString(entity.boatType)) return false;
                                } else if (!skipPayload(bType)) {
                                    return false;
                                }
                            }
                            if (bType != 0) return false;
                        } else if (childType == 10 && field == "ItemFrame") {
                            std::uint8_t fType = 0;
                            while (readByte(fType) && fType != 0) {
                                std::string fField;
                                if (!readString(fField)) return false;
                                if (fType == 3 && fField == "Facing") {
                                    if (!readInt(entity.frameFacing)) return false;
                                } else if (fType == 3 &&
                                           fField == "ItemRotation") {
                                    if (!readInt(entity.frameRotation))
                                        return false;
                                } else if (fType == 10 && fField == "Item") {
                                    std::uint8_t itemType = 0;
                                    while (readByte(itemType) &&
                                           itemType != 0) {
                                        std::string itemField;
                                        if (!readString(itemField))
                                            return false;
                                        if (itemType == 8 &&
                                            itemField == "item") {
                                            if (!readString(entity.frameItem))
                                                return false;
                                        } else if (itemType == 3 &&
                                                   itemField == "Count") {
                                            if (!readInt(entity.frameItemCount))
                                                return false;
                                        } else if (!skipPayload(itemType)) {
                                            return false;
                                        }
                                    }
                                    if (itemType != 0) return false;
                                } else if (!skipPayload(fType)) {
                                    return false;
                                }
                            }
                            if (fType != 0) return false;
                        } else if (childType == 10 && field == "EndCrystal") {
                            entity.crystalShowBottom = 1;   // Java default true
                            std::uint8_t cType = 0;
                            while (readByte(cType) && cType != 0) {
                                std::string cField;
                                if (!readString(cField)) return false;
                                if (cType == 1 && cField == "ShowBottom") {
                                    std::uint8_t v = 0;
                                    if (!readByte(v)) return false;
                                    entity.crystalShowBottom = v != 0 ? 1 : 0;
                                } else if (cType == 1 &&
                                           cField == "Invulnerable") {
                                    std::uint8_t v = 0;
                                    if (!readByte(v)) return false;
                                    entity.crystalInvulnerable = v != 0;
                                } else if (cType == 10 &&
                                           cField == "BeamTarget") {
                                    std::uint8_t bType = 0;
                                    while (readByte(bType) && bType != 0) {
                                        std::string bField;
                                        if (!readString(bField)) return false;
                                        if (bType == 3 && bField == "X") {
                                            if (!readInt(entity.crystalBeamX))
                                                return false;
                                        } else if (bType == 3 &&
                                                   bField == "Y") {
                                            if (!readInt(entity.crystalBeamY))
                                                return false;
                                        } else if (bType == 3 &&
                                                   bField == "Z") {
                                            if (!readInt(entity.crystalBeamZ))
                                                return false;
                                        } else if (!skipPayload(bType)) {
                                            return false;
                                        }
                                    }
                                    if (bType != 0) return false;
                                    entity.crystalHasBeam = true;
                                } else if (!skipPayload(cType)) {
                                    return false;
                                }
                            }
                            if (cType != 0) return false;
                        } else if (!skipPayload(childType)) {
                            return false;
                        }
                    }
                    if (childType != 0) return false;
                    if (!entity.identifier.empty()) entities.push_back(std::move(entity));
                }
            } else if (!skipPayload(type)) {
                return false;
            }
        }
        return type == 0;
    }

    // Vanilla 1.14 block-region chunk entities: root "" compound ->
    // "Level" compound -> "Entities" list. JavaStone writes its own
    // entities to entities/*.mca and leaves this list empty, so this
    // parser only ever sees foreign (vanilla) saves.
    bool readChunkEntities(std::vector<SavedEntity>& entities) {
        std::uint8_t type = 0;
        std::string rootName;
        if (!readByte(type) || type != 10 || !readString(rootName)) return false;
        while (readByte(type) && type != 0) {
            std::string name;
            if (!readString(name)) return false;
            if (type == 10 && name == "Level") {
                std::uint8_t levelType = 0;
                while (readByte(levelType) && levelType != 0) {
                    std::string levelName;
                    if (!readString(levelName)) return false;
                    if (levelType == 9 && levelName == "Entities") {
                        return readVanillaEntitiesList(entities);
                    }
                    if (!skipPayload(levelType)) return false;
                }
                return levelType == 0;
            }
            if (!skipPayload(type)) return false;
        }
        return false;
    }

    bool readVanillaEntitiesList(std::vector<SavedEntity>& entities) {
        std::uint8_t elementType = 0;
        std::int32_t length = 0;
        if (!readByte(elementType) || !readInt(length) ||
            elementType != 10 || length < 0 || length > 100000) return false;
        for (int i = 0; i < length; ++i) {
            SavedEntity entity;
            std::uint8_t childType = 0;
            while (readByte(childType) && childType != 0) {
                std::string field;
                if (!readString(field)) return false;
                if (childType == 8 && field == "id") {
                    if (!readString(entity.identifier)) return false;
                } else if (childType == 9 && field == "Pos") {
                    std::uint8_t elem = 0;
                    std::int32_t len = 0;
                    if (!readByte(elem) || !readInt(len) || elem != 6 || len != 3)
                        return false;
                    if (!readDouble(entity.x) || !readDouble(entity.y) ||
                        !readDouble(entity.z)) return false;
                } else if (childType == 9 && field == "Rotation") {
                    std::uint8_t elem = 0;
                    std::int32_t len = 0;
                    if (!readByte(elem) || !readInt(len) || elem != 5 || len != 2)
                        return false;
                    if (!readFloat(entity.yaw) || !readFloat(entity.pitch)) return false;
                } else if (childType == 5 && field == "Health") {
                    if (!readFloat(entity.health)) return false;
                } else if (childType == 1 && field == "OnGround") {
                    std::uint8_t v = 0;
                    if (!readByte(v)) return false;
                    entity.onGround = v != 0;
                } else if (childType == 10 && field == "Item") {
                    if (!readVanillaItemCompound(entity)) return false;
                } else if (childType == 10 && field == "VillagerData") {
                    if (!readVanillaVillagerData(entity)) return false;
                } else if (!skipPayload(childType)) {
                    return false;
                }
            }
            if (childType != 0) return false;
            if (!entity.identifier.empty()) entities.push_back(std::move(entity));
        }
        return true;
    }

    // Vanilla ItemStack compound: string "id", byte "Count", optional
    // "tag" compound (enchantments/damage — not consumed on load).
    bool readVanillaItemCompound(SavedEntity& entity) {
        std::uint8_t itemType = 0;
        while (readByte(itemType) && itemType != 0) {
            std::string itemField;
            if (!readString(itemField)) return false;
            if (itemType == 8 && itemField == "id") {
                if (!readString(entity.itemIdentifier)) return false;
            } else if (itemType == 1 && itemField == "Count") {
                std::uint8_t v = 0;
                if (!readByte(v)) return false;
                entity.count = v;
            } else if (!skipPayload(itemType)) {
                return false;
            }
        }
        if (itemType != 0) return false;
        // Only real dropped-item entities take the ItemEntity path;
        // item frames also carry an Item compound but spawn differently.
        entity.item = entity.identifier == "minecraft:item";
        return true;
    }

    // Vanilla VillagerData: string "type"/"profession" (registry names),
    // int "level"/"XP" — unlike JavaStone's int-typed fields.
    bool readVanillaVillagerData(SavedEntity& entity) {
        entity.villager = true;
        std::uint8_t vType = 0;
        while (readByte(vType) && vType != 0) {
            std::string vField;
            if (!readString(vField)) return false;
            if (vType == 8 && vField == "type") {
                std::string name;
                if (!readString(name)) return false;
                entity.villagerType = villagerTypeFromName(name);
            } else if (vType == 8 && vField == "profession") {
                std::string name;
                if (!readString(name)) return false;
                entity.villagerProfession = villagerProfessionFromName(name);
            } else if (vType == 3 && vField == "level") {
                if (!readInt(entity.villagerLevel)) return false;
            } else if (vType == 3 && vField == "XP") {
                if (!readInt(entity.villagerExperience)) return false;
            } else if (!skipPayload(vType)) {
                return false;
            }
        }
        return vType == 0;
    }

    // Java VillagerType registry names -> JavaStone enum values.
    static int villagerTypeFromName(const std::string& name) {
        static const std::map<std::string, int> types = {
            {"minecraft:plains", 0}, {"minecraft:desert", 1},
            {"minecraft:savanna", 2}, {"minecraft:taiga", 3},
            {"minecraft:snow", 4}, {"minecraft:jungle", 5},
            {"minecraft:swamp", 6},
        };
        const auto it = types.find(name);
        return it != types.end() ? it->second : 0;
    }

    // Java VillagerProfession registry names -> JavaStone enum values.
    static int villagerProfessionFromName(const std::string& name) {
        static const std::map<std::string, int> professions = {
            {"minecraft:none", 0}, {"minecraft:nitwit", 1},
            {"minecraft:armorer", 2}, {"minecraft:butcher", 3},
            {"minecraft:cartographer", 4}, {"minecraft:cleric", 5},
            {"minecraft:farmer", 6}, {"minecraft:fisherman", 7},
            {"minecraft:fletcher", 8}, {"minecraft:leatherworker", 9},
            {"minecraft:librarian", 10}, {"minecraft:mason", 11},
            {"minecraft:shepherd", 12}, {"minecraft:toolsmith", 13},
            {"minecraft:weaponsmith", 14},
        };
        const auto it = professions.find(name);
        return it != professions.end() ? it->second : 0;
    }

    // Parses chests.dat: root compound with a "Chests" list.
    bool readChestsFile(std::vector<SavedChest>& chests) {
        std::uint8_t type = 0;
        std::string rootName;
        if (!readByte(type) || type != 10 || !readString(rootName)) return false;
        while (readByte(type) && type != 0) {
            std::string name;
            if (!readString(name)) return false;
            if (type == 9 && name == "Chests") {
                std::uint8_t elementType = 0;
                std::int32_t length = 0;
                if (!readByte(elementType) || !readInt(length) ||
                    elementType != 10 || length < 0 || length > 100000)
                    return false;
                for (int i = 0; i < length; ++i) {
                    SavedChest chest;
                    std::uint8_t childType = 0;
                    while (readByte(childType) && childType != 0) {
                        std::string field;
                        if (!readString(field)) return false;
                        if (childType == 3 && field == "x") {
                            if (!readInt(chest.x)) return false;
                        } else if (childType == 3 && field == "y") {
                            if (!readInt(chest.y)) return false;
                        } else if (childType == 3 && field == "z") {
                            if (!readInt(chest.z)) return false;
                        } else if (childType == 8 && field == "LootTable") {
                            if (!readString(chest.lootTable)) return false;
                        } else if (childType == 4 && field == "LootTableSeed") {
                            std::uint64_t v = 0;
                            if (!readLong(v)) return false;
                            chest.lootSeed = static_cast<std::int64_t>(v);
                        } else if (childType == 1 && field == "LootRolled") {
                            std::uint8_t v = 0;
                            if (!readByte(v)) return false;
                            chest.lootRolled = v != 0;
                        } else if (childType == 9 && field == "Items") {
                            if (!readChestItems(chest.items)) return false;
                        } else if (!skipPayload(childType)) {
                            return false;
                        }
                    }
                    if (childType != 0) return false;
                    chests.push_back(std::move(chest));
                }
            } else if (!skipPayload(type)) {
                return false;
            }
        }
        return type == 0;
    }

    // Parses furnaces.dat: root compound with a "Furnaces" list of
    // {x,y,z,Type,LitTime,LitTotal,CookTime,CookTotal,Items}.
    bool readFurnacesFile(std::vector<SavedFurnace>& furnaces) {
        std::uint8_t type = 0;
        std::string rootName;
        if (!readByte(type) || type != 10 || !readString(rootName)) return false;
        while (readByte(type) && type != 0) {
            std::string name;
            if (!readString(name)) return false;
            if (type == 9 && name == "Furnaces") {
                std::uint8_t elementType = 0;
                std::int32_t length = 0;
                if (!readByte(elementType) || !readInt(length) ||
                    elementType != 10 || length < 0 || length > 100000)
                    return false;
                for (int i = 0; i < length; ++i) {
                    SavedFurnace furnace;
                    std::uint8_t childType = 0;
                    while (readByte(childType) && childType != 0) {
                        std::string field;
                        if (!readString(field)) return false;
                        if (childType == 3 && field == "x") {
                            if (!readInt(furnace.x)) return false;
                        } else if (childType == 3 && field == "y") {
                            if (!readInt(furnace.y)) return false;
                        } else if (childType == 3 && field == "z") {
                            if (!readInt(furnace.z)) return false;
                        } else if (childType == 3 && field == "Type") {
                            if (!readInt(furnace.type)) return false;
                        } else if (childType == 3 && field == "LitTime") {
                            if (!readInt(furnace.litTimeRemaining)) return false;
                        } else if (childType == 3 && field == "LitTotal") {
                            if (!readInt(furnace.litTotalTime)) return false;
                        } else if (childType == 3 && field == "CookTime") {
                            if (!readInt(furnace.cookTime)) return false;
                        } else if (childType == 3 && field == "CookTotal") {
                            if (!readInt(furnace.cookTimeTotal)) return false;
                        } else if (childType == 9 && field == "Items") {
                            if (!readChestItems(furnace.items)) return false;
                        } else if (!skipPayload(childType)) {
                            return false;
                        }
                    }
                    if (childType != 0) return false;
                    furnaces.push_back(std::move(furnace));
                }
            } else if (!skipPayload(type)) {
                return false;
            }
        }
        return type == 0;
    }

    // Parses brewing_stands.dat: root compound with a "BrewingStands"
    // list of {x,y,z,BrewTime,Fuel,Items}.
    bool readBrewingFile(std::vector<SavedBrewingStand>& stands) {
        std::uint8_t type = 0;
        std::string rootName;
        if (!readByte(type) || type != 10 || !readString(rootName)) return false;
        while (readByte(type) && type != 0) {
            std::string name;
            if (!readString(name)) return false;
            if (type == 9 && name == "BrewingStands") {
                std::uint8_t elementType = 0;
                std::int32_t length = 0;
                if (!readByte(elementType) || !readInt(length) ||
                    elementType != 10 || length < 0 || length > 100000)
                    return false;
                for (int i = 0; i < length; ++i) {
                    SavedBrewingStand stand;
                    std::uint8_t childType = 0;
                    while (readByte(childType) && childType != 0) {
                        std::string field;
                        if (!readString(field)) return false;
                        if (childType == 3 && field == "x") {
                            if (!readInt(stand.x)) return false;
                        } else if (childType == 3 && field == "y") {
                            if (!readInt(stand.y)) return false;
                        } else if (childType == 3 && field == "z") {
                            if (!readInt(stand.z)) return false;
                        } else if (childType == 3 && field == "BrewTime") {
                            if (!readInt(stand.brewTime)) return false;
                        } else if (childType == 3 && field == "Fuel") {
                            if (!readInt(stand.fuel)) return false;
                        } else if (childType == 9 && field == "Items") {
                            std::vector<SavedChestItem> items;
                            if (!readChestItems(items)) return false;
                            stand.items = std::move(items);
                        } else if (!skipPayload(childType)) {
                            return false;
                        }
                    }
                    if (childType != 0) return false;
                    stands.push_back(std::move(stand));
                }
            } else if (!skipPayload(type)) {
                return false;
            }
        }
        return type == 0;
    }

private:
    bool readChestItems(std::vector<SavedChestItem>& items) {
        std::uint8_t elementType = 0;
        std::int32_t length = 0;
        if (!readByte(elementType) || !readInt(length) || length < 0 ||
            length > 100000)
            return false;
        for (int i = 0; i < length; ++i) {
            if (elementType != 10) {
                if (!skipPayload(elementType)) return false;
                continue;
            }
            SavedChestItem item;
            std::uint8_t childType = 0;
            while (readByte(childType) && childType != 0) {
                std::string field;
                if (!readString(field)) return false;
                if (childType == 1 && field == "Slot") {
                    std::uint8_t v = 0;
                    if (!readByte(v)) return false;
                    item.slot = v;
                } else if (childType == 3 && field == "item") {
                    if (!readInt(item.item)) return false;
                } else if (childType == 3 && field == "count") {
                    if (!readInt(item.count)) return false;
                } else if (childType == 3 && field == "damage") {
                    if (!readInt(item.damage)) return false;
                } else if (childType == 8 && field == "customName") {
                    if (!readString(item.customName)) return false;
                } else if (childType == 8 && field == "enchants") {
                    if (!readString(item.enchants)) return false;
                } else if (childType == 8 && field == "bookPages") {
                    if (!readString(item.bookPages)) return false;
                } else if (childType == 8 && field == "bookTitle") {
                    if (!readString(item.bookTitle)) return false;
                } else if (childType == 8 && field == "bookAuthor") {
                    if (!readString(item.bookAuthor)) return false;
                } else if (childType == 3 && field == "bookGeneration") {
                    if (!readInt(item.bookGeneration)) return false;
                } else if (childType == 8 && field == "potionType") {
                    if (!readString(item.potionType)) return false;
                } else if (childType == 3 && field == "customPotionColor") {
                    if (!readInt(item.customPotionColor)) return false;
                } else if (childType == 8 && field == "customPotionEffects") {
                    if (!readString(item.customPotionEffects)) return false;
                } else if (childType == 3 && field == "fireworkFlight") {
                    if (!readInt(item.fireworkFlight)) return false;
                } else if (childType == 8 && field == "fireworkExplosions") {
                    if (!readString(item.fireworkExplosions)) return false;
                } else if (!skipPayload(childType)) {
                    return false;
                }
            }
            if (childType != 0) return false;
            if (item.slot >= 0 && item.slot < 27 && item.count > 0)
                items.push_back(item);
        }
        return true;
    }

    bool readShort(std::int16_t& value) {
        std::uint16_t raw = 0;
        if (!readU16(raw)) return false;
        value = static_cast<std::int16_t>(raw);
        return true;
    }

    bool readInventory(std::vector<SavedInventoryItem>& items) {
        std::uint8_t elementType = 0;
        std::int32_t length = 0;
        if (!readByte(elementType) || !readInt(length) || length < 0 || length > 100000) {
            return false;
        }
        for (int i = 0; i < length; ++i) {
            if (elementType != 10) {
                if (!skipPayload(elementType)) return false;
                continue;
            }
            SavedInventoryItem item;
            std::uint8_t childType = 0;
            while (readByte(childType) && childType != 0) {
                std::string field;
                if (!readString(field)) return false;
                if (childType == 1 && field == "Slot") {
                    std::uint8_t value = 0;
                    if (!readByte(value)) return false;
                    item.slot = value;
                } else if (childType == 1 && field == "Count") {
                    std::uint8_t value = 0;
                    if (!readByte(value)) return false;
                    item.count = value;
                } else if (childType == 2 && field == "id") {
                    std::int16_t value = 0;
                    if (!readShort(value)) return false;
                    item.itemId = value;
                } else if (childType == 2 && field == "Damage") {
                    std::int16_t value = 0;
                    if (!readShort(value)) return false;
                    item.damage = value;
                } else if (childType == 8 && field == "item") {
                    if (!readString(item.identifier)) return false;
                } else if (childType == 8 && field == "customName") {
                    if (!readString(item.customName)) return false;
                } else if (childType == 8 && field == "enchants") {
                    if (!readString(item.enchants)) return false;
                } else if (childType == 8 && field == "bookPages") {
                    if (!readString(item.bookPages)) return false;
                } else if (childType == 8 && field == "bookTitle") {
                    if (!readString(item.bookTitle)) return false;
                } else if (childType == 8 && field == "bookAuthor") {
                    if (!readString(item.bookAuthor)) return false;
                } else if (childType == 3 && field == "bookGeneration") {
                    if (!readInt(item.bookGeneration)) return false;
                } else if (childType == 8 && field == "potionType") {
                    if (!readString(item.potionType)) return false;
                } else if (childType == 3 && field == "customPotionColor") {
                    if (!readInt(item.customPotionColor)) return false;
                } else if (childType == 8 && field == "customPotionEffects") {
                    if (!readString(item.customPotionEffects)) return false;
                } else if (childType == 3 && field == "fireworkFlight") {
                    if (!readInt(item.fireworkFlight)) return false;
                } else if (childType == 8 && field == "fireworkExplosions") {
                    if (!readString(item.fireworkExplosions)) return false;
                } else if (!skipPayload(childType)) {
                    return false;
                }
            }
            if (childType != 0) return false;
            if (item.slot >= 0 && item.count > 0) items.push_back(item);
        }
        return true;
    }

    // Java player NBT "ActiveEffects": list of compounds {Id,Amplifier,
    // Duration,ShowParticles,ShowIcon}.
    // Java PlayerAbilities.deserialize: the "abilities" compound carries
    // invulnerable/flying/mayfly/instabuild/mayBuild bytes and
    // flySpeed/walkSpeed floats (speeds load together, only when
    // flySpeed is present).
    bool readAbilities(::world::SavedPlayerPosition& position) {
        std::uint8_t childType = 0;
        bool hasFlySpeed = false;
        float walkSpeed = 0.1f;
        while (readByte(childType) && childType != 0) {
            std::string field;
            if (!readString(field)) return false;
            if (childType == 1) {
                std::uint8_t value = 0;
                if (!readByte(value)) return false;
                if (field == "invulnerable")
                    position.abilitiesInvulnerable = value != 0;
                else if (field == "flying")
                    position.abilitiesFlying = value != 0;
                else if (field == "mayfly")
                    position.abilitiesAllowFlying = value != 0;
                else if (field == "instabuild")
                    position.abilitiesCreativeMode = value != 0;
                else if (field == "mayBuild")
                    position.abilitiesAllowModifyWorld = value != 0;
            } else if (childType == 5 && field == "flySpeed") {
                if (!readFloat(position.abilitiesFlySpeed)) return false;
                hasFlySpeed = true;
            } else if (childType == 5 && field == "walkSpeed") {
                if (!readFloat(walkSpeed)) return false;
            } else if (!skipPayload(childType)) {
                return false;
            }
        }
        if (childType != 0) return false;
        // Java: walkSpeed only applies together with flySpeed.
        if (hasFlySpeed) position.abilitiesWalkSpeed = walkSpeed;
        return true;
    }

    bool readActiveEffects(std::vector<SavedStatusEffect>& effects) {
        std::uint8_t elementType = 0;
        std::int32_t length = 0;
        if (!readByte(elementType) || !readInt(length) ||
            length < 0 || length > 256) {
            return false;
        }
        for (int i = 0; i < length; ++i) {
            if (elementType != 10) {
                if (!skipPayload(elementType)) return false;
                continue;
            }
            SavedStatusEffect effect;
            std::uint8_t childType = 0;
            while (readByte(childType) && childType != 0) {
                std::string field;
                if (!readString(field)) return false;
                if (childType == 1 && field == "Id") {
                    std::uint8_t value = 0;
                    if (!readByte(value)) return false;
                    effect.id = value;
                } else if (childType == 1 && field == "Amplifier") {
                    std::uint8_t value = 0;
                    if (!readByte(value)) return false;
                    effect.amplifier = value;
                } else if (childType == 3 && field == "Duration") {
                    if (!readInt(effect.durationTicks)) return false;
                } else if (!skipPayload(childType)) {
                    return false;
                }
            }
            if (childType != 0) return false;
            effects.push_back(effect);
        }
        return true;
    }

    bool readLevelData(SavedWorldMetadata& metadata) {
        bool hasSeed = false;
        std::uint8_t type = 0;
        while (readByte(type) && type != 0) {
            std::string name;
            if (!readString(name)) return false;
            if (type == 4 && name == "RandomSeed") {
                std::uint64_t value = 0;
                if (!readLong(value)) return false;
                metadata.seed = static_cast<std::int64_t>(value);
                hasSeed = true;
            } else if (type == 4 && name == "NetherSeed") {
                std::uint64_t value = 0;
                if (!readLong(value)) return false;
                metadata.netherSeed = static_cast<std::int64_t>(value);
            } else if (type == 3 && name == "GameType") {
                std::int32_t gameType = 0;
                if (!readInt(gameType)) return false;
                metadata.gameMode = gameType == 1 ? "creative" : gameType == 2 ? "adventure" :
                                    gameType == 3 ? "spectator" : "survival";
            } else if (type == 3 && (name == "SpawnX" || name == "SpawnY" || name == "SpawnZ" || name == "DataVersion")) {
                std::int32_t value = 0;
                if (!readInt(value)) return false;
                if (name == "SpawnX") metadata.spawnX = value;
                else if (name == "SpawnY") metadata.spawnY = value;
                else if (name == "SpawnZ") metadata.spawnZ = value;
                else metadata.dataVersion = value;
            } else if (type == 4 && name == "LastPlayed") {
                std::uint64_t value = 0;
                if (!readLong(value)) return false;
                metadata.lastPlayed = static_cast<long long>(value);
            } else if (type == 4 && (name == "Time" || name == "DayTime")) {
                std::uint64_t value = 0;
                if (!readLong(value)) return false;
                if (name == "Time") metadata.worldAge = static_cast<std::int64_t>(value);
                else metadata.dayTime = static_cast<std::int64_t>(value);
            } else if (type == 3 && (name == "clearWeatherTime" ||
                                     name == "rainTime" || name == "thunderTime")) {
                std::int32_t value = 0;
                if (!readInt(value)) return false;
                if (name == "clearWeatherTime") metadata.clearWeatherTime = value;
                else if (name == "rainTime") metadata.rainTime = value;
                else metadata.thunderTime = value;
            } else if (type == 1 && (name == "raining" || name == "thundering" ||
                                     name == "DifficultyLocked" || name == "initialized" ||
                                     name == "WasModded")) {
                std::uint8_t value = 0;
                if (!readByte(value)) return false;
                if (name == "raining") metadata.raining = value != 0;
                else if (name == "thundering") metadata.thundering = value != 0;
                else if (name == "DifficultyLocked") metadata.difficultyLocked = value != 0;
                else if (name == "initialized") metadata.initialized = value != 0;
                // WasModded is informational only; skip storing it.
            } else if (type == 10 && name == "GameRules") {
                if (!readCompoundStringMap(metadata.gameRules)) return false;
            } else if (type == 9 && name == "ServerBrands") {
                if (!readStringList(metadata.serverBrands)) return false;
            } else if (type == 8 && name == "LevelName") {
                if (!readString(metadata.levelName)) return false;
            } else if (type == 1 && name == "hardcore") {
                std::uint8_t value = 0;
                if (!readByte(value)) return false;
                metadata.hardcore = value != 0;
            } else if (type == 1 && name == "allowCommands") {
                std::uint8_t value = 0;
                if (!readByte(value)) return false;
                metadata.allowCommands = value != 0;
            } else if (type == 1 && name == "bonusChest") {
                std::uint8_t value = 0;
                if (!readByte(value)) return false;
                metadata.bonusChest = value != 0;
            } else if (type == 1 && name == "Difficulty") {
                std::uint8_t value = 0;
                if (!readByte(value)) return false;
                metadata.difficulty = std::clamp<int>(value, 0, 3);
            } else if (type == 8 && name == "generatorName") {
                std::string genName;
                if (!readString(genName)) return false;
                // Java LevelProperties: getTypeFromName(storedName) on `name`;
                // unknown -> DEFAULT. Also accept stored names so worlds
                // written with e.g. "normal" resolve like vanilla's read.
                metadata.generatorType = generatorTypeFromName(genName);
                if (metadata.generatorType == WorldGeneratorType::Default) {
                    metadata.generatorType = generatorTypeFromStoredName(genName);
                }
            } else if (type == 3 && name == "generatorVersion") {
                if (!readInt(metadata.generatorVersion)) return false;
            } else if (type == 1 && name == "MapFeatures") {
                std::uint8_t value = 0;
                if (!readByte(value)) return false;
                metadata.structures = value != 0;
            } else if (type == 10 && name == "generatorOptions") {
                if (!readGeneratorOptions(metadata.flatOptions, metadata.buffetOptions))
                    return false;
            } else if (!skipPayload(type)) {
                return false;
            }
        }
        // Java LevelGeneratorType.getTypeForVersion: DEFAULT with version 0
        // is the pre-1.13 "default_1_1" generator.
        if (metadata.generatorType == WorldGeneratorType::Default &&
            metadata.generatorVersion == 0) {
            metadata.generatorType = WorldGeneratorType::Default11;
        }
        return hasSeed;
    }

    // Java FlatChunkGeneratorConfig NBT: {layers:[{height,block}...],
    // biome, structures:{name:{key:value}}} plus buffet's
    // {biome_source,chunk_generator} compounds.
    bool readGeneratorOptions(FlatWorldOptions& flat, BuffetWorldOptions& buffet) {
        std::uint8_t type = 0;
        while (readByte(type) && type != 0) {
            std::string name;
            if (!readString(name)) return false;
            if (type == 9 && name == "layers") {
                if (!readFlatLayers(flat.layers)) return false;
            } else if (type == 8 && name == "biome") {
                if (!readString(flat.biome)) return false;
            } else if (type == 10 && name == "structures") {
                if (!readCompoundStringMapMap(flat.structures)) return false;
            } else if (type == 10 && name == "biome_source") {
                if (!readBuffetSection(buffet, true)) return false;
            } else if (type == 10 && name == "chunk_generator") {
                if (!readBuffetSection(buffet, false)) return false;
            } else if (!skipPayload(type)) {
                return false;
            }
        }
        return true;
    }

    // Java LevelProperties.method_29029 — the full level.dat "Data"
    // compound into a LevelProperties model (LevelStorage.readLevelProperties).
    bool readLevelProperties(level::LevelProperties& props) {
        bool hasSeed = false;
        std::uint8_t type = 0;
        while (readByte(type) && type != 0) {
            std::string name;
            if (!readString(name)) return false;
            if (type == 4 && name == "RandomSeed") {
                std::uint64_t value = 0;
                if (!readLong(value)) return false;
                props.seed = static_cast<std::int64_t>(value);
                hasSeed = true;
            } else if (type == 3 && (name == "SpawnX" || name == "SpawnY" ||
                                     name == "SpawnZ" || name == "GameType" ||
                                     name == "Difficulty" || name == "DataVersion" ||
                                     name == "version" || name == "generatorVersion" ||
                                     name == "clearWeatherTime" || name == "rainTime" ||
                                     name == "thunderTime" ||
                                     name == "WanderingTraderSpawnDelay" ||
                                     name == "WanderingTraderSpawnChance")) {
                std::int32_t value = 0;
                if (!readInt(value)) return false;
                if (name == "SpawnX") props.spawnX = value;
                else if (name == "SpawnY") props.spawnY = value;
                else if (name == "SpawnZ") props.spawnZ = value;
                else if (name == "GameType") props.levelInfo().gameMode = value;
                else if (name == "Difficulty") props.levelInfo().difficulty = std::clamp(value, 0, 3);
                else if (name == "DataVersion") props.dataVersion = value;
                else if (name == "version") props.version = value;
                else if (name == "generatorVersion") props.generatorVersion = value;
                else if (name == "clearWeatherTime") props.clearWeatherTime = value;
                else if (name == "rainTime") props.rainTime = value;
                else if (name == "thunderTime") props.thunderTime = value;
                else if (name == "WanderingTraderSpawnDelay") props.wanderingTraderSpawnDelay = value;
                else props.wanderingTraderSpawnChance = value;
            } else if (type == 4 && (name == "Time" || name == "DayTime" ||
                                     name == "LastPlayed" ||
                                     name == "BorderSizeLerpTime")) {
                std::uint64_t value = 0;
                if (!readLong(value)) return false;
                if (name == "Time") props.time = static_cast<std::int64_t>(value);
                else if (name == "DayTime") props.timeOfDay = static_cast<std::int64_t>(value);
                else if (name == "BorderSizeLerpTime") props.worldBorder.sizeLerpTime = static_cast<std::int64_t>(value);
                // LastPlayed is display-only metadata.
            } else if (type == 6 && (name == "BorderCenterX" || name == "BorderCenterZ" ||
                                     name == "BorderSize" || name == "BorderSizeLerpTarget" ||
                                     name == "BorderSafeZone" || name == "BorderDamagePerBlock" ||
                                     name == "BorderWarningBlocks" || name == "BorderWarningTime")) {
                double value = 0.0;
                if (!readDouble(value)) return false;
                if (name == "BorderCenterX") props.worldBorder.centerX = value;
                else if (name == "BorderCenterZ") props.worldBorder.centerZ = value;
                else if (name == "BorderSize") props.worldBorder.size = value;
                else if (name == "BorderSizeLerpTarget") props.worldBorder.sizeLerpTarget = value;
                else if (name == "BorderSafeZone") props.worldBorder.safeZone = value;
                else if (name == "BorderDamagePerBlock") props.worldBorder.damagePerBlock = value;
                else if (name == "BorderWarningBlocks") props.worldBorder.warningBlocks = value;
                else props.worldBorder.warningTime = value;
            } else if (type == 1 && (name == "hardcore" || name == "allowCommands" ||
                                     name == "MapFeatures" || name == "raining" ||
                                     name == "thundering" || name == "initialized" ||
                                     name == "DifficultyLocked" || name == "WasModded" ||
                                     name == "bonusChest" || name == "Difficulty")) {
                std::uint8_t value = 0;
                if (!readByte(value)) return false;
                if (name == "hardcore") props.levelInfo().hardcore = value != 0;
                else if (name == "allowCommands") props.levelInfo().allowCommands = value != 0;
                else if (name == "bonusChest") props.bonusChest = value != 0;
                else if (name == "Difficulty") props.levelInfo().difficulty = std::clamp<int>(value, 0, 3);
                else if (name == "MapFeatures") props.levelInfo().structures = value != 0;
                else if (name == "raining") props.raining = value != 0;
                else if (name == "thundering") props.thundering = value != 0;
                else if (name == "initialized") props.initialized = value != 0;
                else if (name == "DifficultyLocked") props.difficultyLocked = value != 0;
                else props.modded = value != 0;
            } else if (type == 8 && name == "LevelName") {
                if (!readString(props.levelInfo().levelName)) return false;
            } else if (type == 8 && name == "generatorName") {
                std::string genName;
                if (!readString(genName)) return false;
                props.generatorType = generatorTypeFromName(genName);
                if (props.generatorType == WorldGeneratorType::Default) {
                    props.generatorType = generatorTypeFromStoredName(genName);
                }
            } else if (type == 10 && name == "generatorOptions") {
                if (!readGeneratorOptions(props.flatOptions, props.buffetOptions))
                    return false;
            } else if (type == 10 && name == "GameRules") {
                if (!readCompoundStringMap(props.levelInfo().gameRules)) return false;
            } else if (type == 10 && name == "DataPacks") {
                if (!readDataPacks(props.levelInfo())) return false;
            } else if (type == 9 && name == "ServerBrands") {
                if (!readStringList(props.serverBrands)) return false;
            } else if (!skipPayload(type)) {
                return false;
            }
        }
        if (props.generatorType == WorldGeneratorType::Default &&
            props.generatorVersion == 0) {
            props.generatorType = WorldGeneratorType::Default11;
        }
        // Java LevelGeneratorType.getTypeForVersion equivalent: an
        // unrecognized stored name already fell back to Default above.
        return hasSeed;
    }

    bool readDataPacks(level::LevelInfo& info) {
        std::uint8_t type = 0;
        while (readByte(type) && type != 0) {
            std::string name;
            if (!readString(name)) return false;
            if (type == 9 && name == "Enabled") {
                if (!readStringList(info.enabledDataPacks)) return false;
            } else if (type == 9 && name == "Disabled") {
                if (!readStringList(info.disabledDataPacks)) return false;
            } else if (!skipPayload(type)) {
                return false;
            }
        }
        return true;
    }

    bool readStringList(std::vector<std::string>& out) {
        std::uint8_t elementType = 0;
        std::int32_t length = 0;
        if (!readByte(elementType) || !readInt(length) ||
            elementType != 8 || length < 0 || length > 4096) return false;
        out.clear();
        out.reserve(static_cast<std::size_t>(length));
        for (int i = 0; i < length; ++i) {
            std::string value;
            if (!readString(value)) return false;
            out.push_back(std::move(value));
        }
        return true;
    }

    bool readFlatLayers(std::vector<FlatLayer>& out) {
        std::uint8_t elementType = 0;
        std::int32_t length = 0;
        if (!readByte(elementType) || !readInt(length) ||
            elementType != 10 || length < 0 || length > 4096) return false;
        out.clear();
        for (int i = 0; i < length; ++i) {
            FlatLayer layer;
            std::uint8_t type = 0;
            while (readByte(type) && type != 0) {
                std::string field;
                if (!readString(field)) return false;
                if (type == 3 && field == "height") {
                    if (!readInt(layer.height)) return false;
                } else if (type == 8 && field == "block") {
                    if (!readString(layer.block)) return false;
                } else if (!skipPayload(type)) {
                    return false;
                }
            }
            if (type != 0) return false;
            out.push_back(layer);
        }
        return true;
    }

    bool readCompoundStringMap(std::map<std::string, std::string>& out) {
        std::uint8_t type = 0;
        while (readByte(type) && type != 0) {
            std::string key;
            if (!readString(key)) return false;
            if (type == 8) {
                std::string value;
                if (!readString(value)) return false;
                out[key] = value;
            } else if (!skipPayload(type)) {
                return false;
            }
        }
        return true;
    }

    bool readCompoundStringMapMap(
            std::map<std::string, std::map<std::string, std::string>>& out) {
        std::uint8_t type = 0;
        while (readByte(type) && type != 0) {
            std::string key;
            if (!readString(key)) return false;
            if (type == 10) {
                std::map<std::string, std::string> inner;
                if (!readCompoundStringMap(inner)) return false;
                out[key] = std::move(inner);
            } else if (!skipPayload(type)) {
                return false;
            }
        }
        return true;
    }

    // Buffet generatorOptions sections share the shape
    // {type:string, options:{...}}; isBiomeSource selects which fields apply.
    bool readBuffetSection(BuffetWorldOptions& options, bool isBiomeSource) {
        std::uint8_t type = 0;
        while (readByte(type) && type != 0) {
            std::string field;
            if (!readString(field)) return false;
            if (type == 8 && field == "type") {
                std::string value;
                if (!readString(value)) return false;
                if (isBiomeSource) options.biomeSourceType = value;
                else options.generatorType = value;
            } else if (type == 10 && field == "options") {
                if (!readBuffetOptions(options, isBiomeSource)) return false;
            } else if (!skipPayload(type)) {
                return false;
            }
        }
        return true;
    }

    bool readBuffetOptions(BuffetWorldOptions& options, bool isBiomeSource) {
        std::uint8_t type = 0;
        while (readByte(type) && type != 0) {
            std::string field;
            if (!readString(field)) return false;
            if (type == 9 && field == "biomes" && isBiomeSource) {
                std::uint8_t elementType = 0;
                std::int32_t length = 0;
                if (!readByte(elementType) || !readInt(length) ||
                    elementType != 8 || length < 0 || length > 4096) return false;
                options.biomes.clear();
                for (int i = 0; i < length; ++i) {
                    std::string biome;
                    if (!readString(biome)) return false;
                    options.biomes.push_back(biome);
                }
            } else if (type == 3 && field == "size" && isBiomeSource) {
                if (!readInt(options.biomeSize)) return false;
            } else if (type == 8 && field == "default_block") {
                if (!readString(options.defaultBlock)) return false;
            } else if (type == 8 && field == "default_fluid") {
                if (!readString(options.defaultFluid)) return false;
            } else if (!skipPayload(type)) {
                return false;
            }
        }
        return true;
    }

    bool readByte(std::uint8_t& value) {
        if (offset_ >= bytes_.size()) return false;
        value = bytes_[offset_++];
        return true;
    }
    bool readU16(std::uint16_t& value) {
        if (offset_ + 2 > bytes_.size()) return false;
        value = (static_cast<std::uint16_t>(bytes_[offset_]) << 8) | bytes_[offset_ + 1];
        offset_ += 2;
        return true;
    }
    bool readInt(std::int32_t& value) {
        if (offset_ + 4 > bytes_.size()) return false;
        value = static_cast<std::int32_t>((static_cast<std::uint32_t>(bytes_[offset_]) << 24) |
                (static_cast<std::uint32_t>(bytes_[offset_ + 1]) << 16) |
                (static_cast<std::uint32_t>(bytes_[offset_ + 2]) << 8) | bytes_[offset_ + 3]);
        offset_ += 4;
        return true;
    }
    bool readLong(std::uint64_t& value) {
        std::int32_t high = 0;
        std::int32_t low = 0;
        if (!readInt(high) || !readInt(low)) return false;
        value = (static_cast<std::uint64_t>(static_cast<std::uint32_t>(high)) << 32) |
                static_cast<std::uint32_t>(low);
        return true;
    }
    bool readFloat(float& value) {
        std::int32_t bits = 0;
        if (!readInt(bits)) return false;
        const std::uint32_t raw = static_cast<std::uint32_t>(bits);
        std::memcpy(&value, &raw, sizeof(value));
        return true;
    }
    bool readDouble(double& value) {
        std::uint64_t bits = 0;
        if (!readLong(bits)) return false;
        std::memcpy(&value, &bits, sizeof(value));
        return true;
    }
    bool readString(std::string& value) {
        std::uint16_t length = 0;
        if (!readU16(length) || offset_ + length > bytes_.size()) return false;
        value.assign(reinterpret_cast<const char*>(bytes_.data() + offset_), length);
        offset_ += length;
        return true;
    }
    bool skipPayload(std::uint8_t type) {
        std::uint16_t shortValue = 0;
        std::string ignored;
        switch (type) {
        case 1: return offset_ < bytes_.size() ? (++offset_, true) : false;
        case 2: return readU16(shortValue);
        case 3: case 5: return skipBytes(4);
        case 4: case 6: return skipBytes(8);
        case 7: {
            std::int32_t length = 0;
            if (!readInt(length) || length < 0) return false;
            return skipBytes(static_cast<std::size_t>(length));
        }
        case 8: return readString(ignored);
        case 9: {
            std::uint8_t elementType = 0;
            std::int32_t length = 0;
            if (!readByte(elementType) || !readInt(length) || length < 0 || length > 1000000) return false;
            for (int i = 0; i < length; ++i) if (!skipPayload(elementType)) return false;
            return true;
        }
        case 10: {
            std::uint8_t childType = 0;
            while (readByte(childType) && childType != 0) {
                if (!readString(ignored) || !skipPayload(childType)) return false;
            }
            return childType == 0;
        }
        case 11: case 12: {
            std::int32_t length = 0;
            if (!readInt(length) || length < 0 || length > 1000000) return false;
            return skipBytes(static_cast<std::size_t>(length) * (type == 11 ? 4 : 8));
        }
        default: return false;
        }
    }
    bool skipBytes(std::size_t count) {
        if (offset_ + count > bytes_.size()) return false;
        offset_ += count;
        return true;
    }

    const std::vector<std::uint8_t>& bytes_;
    std::size_t offset_ = 0;
};

std::uint32_t readBigEndian(const std::uint8_t* bytes) {
    return (static_cast<std::uint32_t>(bytes[0]) << 24) |
           (static_cast<std::uint32_t>(bytes[1]) << 16) |
           (static_cast<std::uint32_t>(bytes[2]) << 8) |
           static_cast<std::uint32_t>(bytes[3]);
}

void writeBigEndian(std::uint8_t* bytes, std::uint32_t value) {
    bytes[0] = static_cast<std::uint8_t>(value >> 24);
    bytes[1] = static_cast<std::uint8_t>(value >> 16);
    bytes[2] = static_cast<std::uint8_t>(value >> 8);
    bytes[3] = static_cast<std::uint8_t>(value);
}

int floorDiv(int value, int divisor) {
    int quotient = value / divisor;
    if (value % divisor < 0) --quotient;
    return quotient;
}

bool decompressChunk(const std::uint8_t* compressed, std::size_t size,
                     std::uint8_t compression, std::vector<std::uint8_t>& output) {
    int windowBits = MAX_WBITS;
    if (compression == 1) windowBits += 16;
    else if (compression == 3) windowBits = -MAX_WBITS;
    else if (compression != 2) return false;

    z_stream stream{};
    stream.next_in = const_cast<Bytef*>(reinterpret_cast<const Bytef*>(compressed));
    stream.avail_in = static_cast<uInt>(size);
    if (inflateInit2(&stream, windowBits) != Z_OK) return false;

    std::array<std::uint8_t, 16384> buffer{};
    int result = Z_OK;
    while (result == Z_OK) {
        stream.next_out = buffer.data();
        stream.avail_out = static_cast<uInt>(buffer.size());
        result = inflate(&stream, Z_NO_FLUSH);
        const std::size_t produced = buffer.size() - stream.avail_out;
        output.insert(output.end(), buffer.begin(), buffer.begin() + produced);
    }
    inflateEnd(&stream);
    return result == Z_STREAM_END;
}

bool readChunkNbt(const std::vector<std::uint8_t>& bytes, std::size_t index,
                  std::vector<std::uint8_t>& nbt) {
    if (bytes.size() < REGION_HEADER_SIZE || index >= REGION_CHUNK_COUNT) return false;
    const std::size_t header = index * 4;
    const std::uint32_t sectorOffset = (static_cast<std::uint32_t>(bytes[header]) << 16) |
                                       (static_cast<std::uint32_t>(bytes[header + 1]) << 8) |
                                       bytes[header + 2];
    const std::uint32_t sectorCount = bytes[header + 3];
    const std::size_t start = static_cast<std::size_t>(sectorOffset) * REGION_SECTOR_SIZE;
    if (sectorOffset < 2 || sectorCount == 0 || start + 5 > bytes.size()) return false;
    const std::uint32_t length = readBigEndian(bytes.data() + start);
    if (length < 2 || length > static_cast<std::size_t>(sectorCount) * REGION_SECTOR_SIZE - 4 ||
        start + 4 + length > bytes.size()) return false;
    return decompressChunk(bytes.data() + start + 5, length - 1, bytes[start + 4], nbt);
}

struct RegionData {
    std::array<std::vector<std::uint8_t>, REGION_CHUNK_COUNT> chunks;
    std::array<std::uint32_t, REGION_CHUNK_COUNT> timestamps{};
};

void readRegion(const std::filesystem::path& path, RegionData& region) {
    std::ifstream input(path, std::ios::binary);
    if (!input) return;
    std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(input)),
                                   std::istreambuf_iterator<char>());
    if (bytes.size() < REGION_HEADER_SIZE) return;

    for (std::size_t index = 0; index < REGION_CHUNK_COUNT; ++index) {
        const std::size_t header = index * 4;
        const std::uint32_t sectorOffset = (static_cast<std::uint32_t>(bytes[header]) << 16) |
                                           (static_cast<std::uint32_t>(bytes[header + 1]) << 8) |
                                           bytes[header + 2];
        const std::uint32_t sectorCount = bytes[header + 3];
        const std::size_t start = static_cast<std::size_t>(sectorOffset) * REGION_SECTOR_SIZE;
        if (sectorOffset < 2 || sectorCount == 0 || start + 5 > bytes.size()) continue;
        const std::uint32_t length = readBigEndian(bytes.data() + start);
        if (length == 0 || length > static_cast<std::size_t>(sectorCount) * REGION_SECTOR_SIZE - 4 ||
            start + 4 + length > bytes.size()) continue;
        region.chunks[index].assign(bytes.begin() + start, bytes.begin() + start + 4 + length);
        region.timestamps[index] = readBigEndian(bytes.data() + REGION_SECTOR_SIZE + header);
    }
}

bool writeRegion(const std::filesystem::path& path, const RegionData& region,
                 std::uint32_t currentTimestamp) {
    std::vector<std::uint8_t> bytes(REGION_HEADER_SIZE, 0);
    std::uint32_t nextSector = 2;
    for (std::size_t index = 0; index < REGION_CHUNK_COUNT; ++index) {
        const auto& record = region.chunks[index];
        if (record.empty()) continue;
        const std::size_t sectorCount = (record.size() + REGION_SECTOR_SIZE - 1) / REGION_SECTOR_SIZE;
        if (sectorCount == 0 || sectorCount > 255 || nextSector > 0xFFFFFF) return false;

        const std::size_t header = index * 4;
        bytes[header] = static_cast<std::uint8_t>(nextSector >> 16);
        bytes[header + 1] = static_cast<std::uint8_t>(nextSector >> 8);
        bytes[header + 2] = static_cast<std::uint8_t>(nextSector);
        bytes[header + 3] = static_cast<std::uint8_t>(sectorCount);
        writeBigEndian(bytes.data() + REGION_SECTOR_SIZE + header,
                       region.timestamps[index] == 0 ? currentTimestamp : region.timestamps[index]);

        const std::size_t destination = static_cast<std::size_t>(nextSector) * REGION_SECTOR_SIZE;
        bytes.resize(destination + sectorCount * REGION_SECTOR_SIZE, 0);
        std::copy(record.begin(), record.end(), bytes.begin() + destination);
        nextSector += static_cast<std::uint32_t>(sectorCount);
    }

    const std::filesystem::path temporary = path.string() + ".tmp";
    {
        std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
        if (!output) return false;
        output.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        if (!output) return false;
    }
    std::error_code error;
    std::filesystem::rename(temporary, path, error);
    if (error) {
        std::filesystem::remove(path, error);
        error.clear();
        std::filesystem::rename(temporary, path, error);
    }
    if (error) {
        std::filesystem::remove(temporary);
        return false;
    }
    return true;
}

bool parseUuidBytes(const std::string& uuid, std::array<std::uint8_t, 16>& bytes) {
    std::string compact;
    for (char value : uuid) {
        if (value == '-') continue;
        if (!std::isxdigit(static_cast<unsigned char>(value))) return false;
        compact.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(value))));
    }
    if (compact.size() != 32) return false;
    for (std::size_t i = 0; i < bytes.size(); ++i) {
        bytes[i] = static_cast<std::uint8_t>(std::stoul(compact.substr(i * 2, 2), nullptr, 16));
    }
    return true;
}

std::string formatUuid(const std::array<std::uint8_t, 16>& bytes) {
    constexpr char digits[] = "0123456789abcdef";
    std::string value;
    value.reserve(36);
    for (std::size_t i = 0; i < bytes.size(); ++i) {
        if (i == 4 || i == 6 || i == 8 || i == 10) value.push_back('-');
        value.push_back(digits[bytes[i] >> 4]);
        value.push_back(digits[bytes[i] & 0x0f]);
    }
    return value;
}

std::array<std::uint8_t, 16> md5(const std::string& input) {
    constexpr std::array<std::uint32_t, 64> shifts = {
        7,12,17,22,7,12,17,22,7,12,17,22,7,12,17,22,
        5,9,14,20,5,9,14,20,5,9,14,20,5,9,14,20,
        4,11,16,23,4,11,16,23,4,11,16,23,4,11,16,23,
        6,10,15,21,6,10,15,21,6,10,15,21,6,10,15,21
    };
    static const std::array<std::uint32_t, 64> constants = [] {
        std::array<std::uint32_t, 64> values{};
        for (std::size_t i = 0; i < values.size(); ++i) {
            values[i] = static_cast<std::uint32_t>(std::floor(std::abs(std::sin(static_cast<double>(i + 1))) * 4294967296.0));
        }
        return values;
    }();

    std::vector<std::uint8_t> message(input.begin(), input.end());
    const std::uint64_t bitLength = static_cast<std::uint64_t>(message.size()) * 8;
    message.push_back(0x80);
    while (message.size() % 64 != 56) message.push_back(0);
    for (int i = 0; i < 8; ++i) message.push_back(static_cast<std::uint8_t>(bitLength >> (i * 8)));

    std::uint32_t a0 = 0x67452301;
    std::uint32_t b0 = 0xefcdab89;
    std::uint32_t c0 = 0x98badcfe;
    std::uint32_t d0 = 0x10325476;
    for (std::size_t offset = 0; offset < message.size(); offset += 64) {
        std::array<std::uint32_t, 16> words{};
        for (std::size_t i = 0; i < words.size(); ++i) {
            const std::size_t index = offset + i * 4;
            words[i] = static_cast<std::uint32_t>(message[index]) |
                       (static_cast<std::uint32_t>(message[index + 1]) << 8) |
                       (static_cast<std::uint32_t>(message[index + 2]) << 16) |
                       (static_cast<std::uint32_t>(message[index + 3]) << 24);
        }
        std::uint32_t a = a0;
        std::uint32_t b = b0;
        std::uint32_t c = c0;
        std::uint32_t d = d0;
        for (std::uint32_t i = 0; i < 64; ++i) {
            std::uint32_t function = 0;
            std::uint32_t wordIndex = 0;
            if (i < 16) {
                function = (b & c) | (~b & d);
                wordIndex = i;
            } else if (i < 32) {
                function = (d & b) | (~d & c);
                wordIndex = (5 * i + 1) % 16;
            } else if (i < 48) {
                function = b ^ c ^ d;
                wordIndex = (3 * i + 5) % 16;
            } else {
                function = c ^ (b | ~d);
                wordIndex = (7 * i) % 16;
            }
            const std::uint32_t sum = a + function + constants[i] + words[wordIndex];
            const std::uint32_t rotated = (sum << shifts[i]) | (sum >> (32 - shifts[i]));
            a = d;
            d = c;
            c = b;
            b += rotated;
        }
        a0 += a;
        b0 += b;
        c0 += c;
        d0 += d;
    }

    const std::array<std::uint32_t, 4> digestWords = {a0, b0, c0, d0};
    std::array<std::uint8_t, 16> digest{};
    for (std::size_t i = 0; i < digestWords.size(); ++i) {
        for (int byte = 0; byte < 4; ++byte) {
            digest[i * 4 + byte] = static_cast<std::uint8_t>(digestWords[i] >> (byte * 8));
        }
    }
    return digest;
}

std::array<std::int64_t, 2> uuidLongs(const std::string& uuid) {
    std::array<std::uint8_t, 16> bytes{};
    parseUuidBytes(uuid, bytes);
    std::array<std::int64_t, 2> values{};
    for (std::size_t i = 0; i < values.size(); ++i) {
        std::uint64_t value = 0;
        for (int byte = 0; byte < 8; ++byte) value = (value << 8) | bytes[i * 8 + byte];
        values[i] = static_cast<std::int64_t>(value);
    }
    return values;
}

bool writeCompressedNbt(const std::filesystem::path& destination,
                        const std::vector<std::uint8_t>& uncompressed) {
    const std::vector<std::uint8_t> compressed = gzipCompress(uncompressed);
    if (compressed.empty()) return false;
    const std::filesystem::path temporary = destination.string() + ".tmp";
    {
        std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
        if (!output) return false;
        output.write(reinterpret_cast<const char*>(compressed.data()),
                     static_cast<std::streamsize>(compressed.size()));
        if (!output) return false;
    }
    std::error_code error;
    std::filesystem::rename(temporary, destination, error);
    if (error) {
        std::filesystem::remove(destination, error);
        error.clear();
        std::filesystem::rename(temporary, destination, error);
    }
    if (error) std::filesystem::remove(temporary);
    return !error;
}

void writePlayerNbt(NbtWriter& writer, const std::string& playerUuid,
                    const SavedPlayerPosition& position, bool includeDataVersion) {
    if (includeDataVersion) {
        writer.tag(3, "DataVersion");
        writer.intValue(JAVA_1_14_4_DATA_VERSION);
    }
    const auto uuidParts = uuidLongs(playerUuid);
    writer.tag(4, "UUIDMost");
    writer.longValue(uuidParts[0]);
    writer.tag(4, "UUIDLeast");
    writer.longValue(uuidParts[1]);
    writer.tag(9, "Pos");
    writer.list(6, {position.x, position.y, position.z});
    writer.tag(9, "Motion");
    writer.list(6, {0.0, 0.0, 0.0});
    writer.tag(9, "Rotation");
    writer.floatList({position.yaw, position.pitch});
    writer.tag(5, "FallDistance");
    writer.floatValue(0.0f);
    writer.tag(2, "Fire");
    writer.shortValue(static_cast<std::int16_t>(position.fireTicks));
    writer.tag(2, "Air");
    writer.shortValue(static_cast<std::int16_t>(position.air));
    writer.tag(1, "OnGround");
    writer.byte(position.onGround ? 1 : 0);
    writer.tag(3, "Dimension");
    writer.intValue(position.dimension);
    writer.tag(1, "Invulnerable");
    writer.byte(0);
    writer.tag(3, "PortalCooldown");
    writer.intValue(0);
    writer.tag(5, "AbsorptionAmount");
    writer.floatValue(position.absorptionAmount);
    writer.tag(5, "Health");
    writer.floatValue(position.health);
    // Java food NBT (HungerManager.writeNbt): foodLevel byte,
    // foodSaturationLevel/foodExhaustionLevel floats, foodTickTimer int.
    writer.tag(1, "foodLevel");
    writer.byte(static_cast<std::uint8_t>(
        std::clamp(position.foodLevel, 0, 20)));
    writer.tag(5, "foodSaturationLevel");
    writer.floatValue(position.saturation);
    writer.tag(5, "foodExhaustionLevel");
    writer.floatValue(position.foodExhaustionLevel);
    writer.tag(3, "foodTickTimer");
    writer.intValue(position.foodTickTimer);
    // Java PlayerAbilities.serialize: "abilities" compound.
    writer.tag(10, "abilities");
    writer.tag(1, "invulnerable");
    writer.byte(position.abilitiesInvulnerable ? 1 : 0);
    writer.tag(1, "flying");
    writer.byte(position.abilitiesFlying ? 1 : 0);
    writer.tag(1, "mayfly");
    writer.byte(position.abilitiesAllowFlying ? 1 : 0);
    writer.tag(1, "instabuild");
    writer.byte(position.abilitiesCreativeMode ? 1 : 0);
    writer.tag(1, "mayBuild");
    writer.byte(position.abilitiesAllowModifyWorld ? 1 : 0);
    writer.tag(5, "flySpeed");
    writer.floatValue(position.abilitiesFlySpeed);
    writer.tag(5, "walkSpeed");
    writer.floatValue(position.abilitiesWalkSpeed);
    writer.endCompound();
    // Java ServerPlayerEntity.seenCredits NBT tag.
    writer.tag(1, "seenCredits");
    writer.byte(position.seenCredits ? 1 : 0);
    // Java ActiveEffects: list of compounds {Id,Amplifier,Duration,
    // ShowParticles,ShowIcon}.
    writer.tag(9, "ActiveEffects");
    writer.byte(10);
    writer.intValue(static_cast<std::int32_t>(position.activeEffects.size()));
    for (const SavedStatusEffect& e : position.activeEffects) {
        writer.tag(1, "Id");
        writer.byte(static_cast<std::uint8_t>(e.id));
        writer.tag(1, "Amplifier");
        writer.byte(static_cast<std::uint8_t>(e.amplifier));
        writer.tag(3, "Duration");
        writer.intValue(e.durationTicks);
        writer.tag(1, "ShowParticles");
        writer.byte(1);
        writer.tag(1, "ShowIcon");
        writer.byte(1);
        writer.endCompound();
    }
    writer.tag(2, "HurtTime");
    writer.shortValue(0);
    writer.tag(2, "DeathTime");
    writer.shortValue(0);
    writer.tag(3, "SelectedItemSlot");
    writer.intValue(position.selectedSlot);
    // Java player NBT experience fields.
    writer.tag(5, "XpP");
    writer.floatValue(position.experienceProgress);
    writer.tag(3, "XpLevel");
    writer.intValue(position.experienceLevel);
    writer.tag(3, "XpTotal");
    writer.intValue(position.totalExperience);
    // Java-style Inventory list: compounds with Slot/id/Count (+ our item tag).
    writer.tag(9, "Inventory");
    writer.byte(10);
    writer.intValue(static_cast<std::int32_t>(position.inventory.size()));
    for (const SavedInventoryItem& item : position.inventory) {
        writer.tag(1, "Slot");
        writer.byte(static_cast<std::uint8_t>(item.slot));
        writer.tag(2, "id");
        writer.shortValue(static_cast<std::int16_t>(item.itemId));
        writer.tag(1, "Count");
        writer.byte(static_cast<std::uint8_t>(item.count));
        if (item.damage > 0) {
            writer.tag(2, "Damage");
            writer.shortValue(static_cast<std::int16_t>(item.damage));
        }
        if (!item.identifier.empty()) {
            writer.tag(8, "item");
            writer.string(item.identifier);
        }
        if (!item.customName.empty()) {
            writer.tag(8, "customName");
            writer.string(item.customName);
        }
        if (!item.enchants.empty()) {
            writer.tag(8, "enchants");
            writer.string(item.enchants);
        }
        if (!item.bookPages.empty()) {
            writer.tag(8, "bookPages");
            writer.string(item.bookPages);
        }
        if (!item.bookTitle.empty()) {
            writer.tag(8, "bookTitle");
            writer.string(item.bookTitle);
        }
        if (!item.bookAuthor.empty()) {
            writer.tag(8, "bookAuthor");
            writer.string(item.bookAuthor);
        }
        if (item.bookGeneration != 0) {
            writer.tag(3, "bookGeneration");
            writer.intValue(item.bookGeneration);
        }
        if (!item.potionType.empty()) {
            writer.tag(8, "potionType");
            writer.string(item.potionType);
        }
        if (item.customPotionColor >= 0) {
            writer.tag(3, "customPotionColor");
            writer.intValue(item.customPotionColor);
        }
        if (!item.customPotionEffects.empty()) {
            writer.tag(8, "customPotionEffects");
            writer.string(item.customPotionEffects);
        }
        if (item.fireworkFlight != 0) {
            writer.tag(3, "fireworkFlight");
            writer.intValue(item.fireworkFlight);
        }
        if (!item.fireworkExplosions.empty()) {
            writer.tag(8, "fireworkExplosions");
            writer.string(item.fireworkExplosions);
        }
        writer.endCompound();
    }
}

} // namespace

std::string resolvePlayerUuid(const std::string& username, const std::string& suppliedUuid) {
    if (!suppliedUuid.empty()) {
        std::array<std::uint8_t, 16> suppliedBytes{};
        if (parseUuidBytes(suppliedUuid, suppliedBytes)) return formatUuid(suppliedBytes);
    }

    const std::string offlineName = "OfflinePlayer:" + username;
    std::array<std::uint8_t, 16> bytes = md5(offlineName);
    bytes[6] = static_cast<std::uint8_t>((bytes[6] & 0x0f) | 0x30);
    bytes[8] = static_cast<std::uint8_t>((bytes[8] & 0x3f) | 0x80);
    return formatUuid(bytes);
}

// Constructor
WorldSaveHandler::WorldSaveHandler(const std::string& worldName,
                                  MinecraftServer* server, DataFixer* dataFixer)
    : worldName_(worldName)
    , saveStartTime_(std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count())
    , structureManager_(nullptr)
    , dataFixer_(dataFixer) {
    // Create world directory (worldName_ is the full path)
    std::filesystem::path worldDir(worldName_);
    std::error_code directoryError;
    const bool directoryExisted = std::filesystem::exists(worldDir, directoryError);
    std::filesystem::create_directories(worldDir, directoryError);
    if (directoryError) {
        throw std::filesystem::filesystem_error("Could not create world directory", worldDir, directoryError);
    }
    if (!directoryExisted) {
        ::util::Logger::info("World", "WorldSaveHandler: Created directory: " + worldDir.string());
    }

    // Create playerdata directory if server is provided
    if (server != nullptr) {
        std::filesystem::path playerDataDir = worldDir / "playerdata";
        std::filesystem::create_directories(playerDataDir);
        // StructureManager would be created here if implemented
        // this.structureManager = new StructureManager(server, this.worldDir, dataFixer);
    }

    // Session lock: check any pre-existing lock before overwriting it —
    // Java LevelStorage.checkSessionLock runs before the lock is acquired.
    checkSessionLock();
    writeSessionLock();
}

// World save/load methods
namespace {
bool writeLevelDatFile(const std::filesystem::path& worldDir,
                       const std::vector<std::uint8_t>& nbtPayload);
} // namespace

void WorldSaveHandler::saveWorld(level::LevelProperties* levelProperties, CompoundTag* compoundTag) {
    if (!levelProperties) return;
    std::lock_guard<std::mutex> lock(ioMutex_);
    NbtWriter writer;
    writer.tag(10, "");
    writeLevelPropertiesData(writer, *levelProperties);
    writer.endCompound();
    writeLevelDatFile(std::filesystem::path(worldName_), writer.data());
    (void)compoundTag;  // player NBT goes through savePlayerData (playerdata/*.dat)
}

void WorldSaveHandler::saveWorld(level::LevelProperties* levelProperties) {
    saveWorld(levelProperties, nullptr);
}

namespace {

// Shared level.dat write used by both saveWorld overloads: atomic
// level.dat_new -> level.dat_old -> level.dat rename like Java's
// LevelStorage.writeLevelData.
bool writeLevelDatFile(const std::filesystem::path& worldDir,
                       const std::vector<std::uint8_t>& nbtPayload) {
    const std::filesystem::path levelDat = worldDir / "level.dat";
    const std::filesystem::path levelDatNew = worldDir / "level.dat_new";
    const std::filesystem::path levelDatOld = worldDir / "level.dat_old";
    if (!writeCompressedNbt(levelDatNew, nbtPayload)) return false;
    std::error_code error;
    if (std::filesystem::exists(levelDat)) {
        std::filesystem::remove(levelDatOld, error);
        error.clear();
        std::filesystem::rename(levelDat, levelDatOld, error);
        if (error) {
            std::filesystem::remove(levelDatNew);
            return false;
        }
    }
    std::filesystem::rename(levelDatNew, levelDat, error);
    if (error) {
        std::filesystem::remove(levelDatNew);
        return false;
    }
    return true;
}

} // namespace

bool WorldSaveHandler::saveWorld(std::int64_t worldSeed, const std::string& gameMode,
                                 const std::string& levelName, int spawnX, int spawnY, int spawnZ,
                                 const std::string& playerUuid, const SavedPlayerPosition* player,
                                 int difficulty, const SavedWorldRuntimeState* runtime) {
    std::lock_guard<std::mutex> lock(ioMutex_);
    // One level.dat read up front: difficulty, generator settings and the
    // runtime fields (time/weather/gamerules) all preserve whatever the
    // file already stores when the caller doesn't supply fresher values —
    // Java LevelProperties keeps them as mutable world state.
    SavedWorldMetadata existing;
    const bool hasExisting = loadWorldMetadata(existing);
    if (difficulty < 0 || difficulty > 3) {
        // Preserve the Difficulty already stored in level.dat (callers
        // that don't track it, e.g. the client's quit-save, shouldn't
        // reset a /difficulty change back to normal).
        difficulty = hasExisting ? existing.difficulty : 2;
    }
    // World-generation settings: pending creation values win for the first
    // save; afterwards keep whatever level.dat already stores so autosaves
    // don't reset the generator.
    SavedWorldMetadata genSettings;
    if (hasPendingWorldGen_) {
        genSettings = pendingWorldGen_;
        hasPendingWorldGen_ = false;
    } else if (hasExisting) {
        genSettings = existing;
    }
    // Runtime state: caller-supplied live values win; otherwise preserve
    // the file (or Java defaults for a brand-new world).
    SavedWorldRuntimeState resolved;
    if (runtime) {
        resolved = *runtime;
    } else if (hasExisting) {
        resolved.worldAge = existing.worldAge;
        resolved.dayTime = existing.dayTime;
        resolved.clearWeatherTime = existing.clearWeatherTime;
        resolved.rainTime = existing.rainTime;
        resolved.raining = existing.raining;
        resolved.thunderTime = existing.thunderTime;
        resolved.thundering = existing.thundering;
        resolved.difficultyLocked = existing.difficultyLocked;
        resolved.initialized = existing.initialized;
        resolved.gameRules = existing.gameRules;
    } else {
        // New world: Java writes every registered rule at its default.
        for (const auto& [name, value, type] : ::server::command::GameRule::defaults()) {
            resolved.gameRules[name] = value;
        }
        resolved.initialized = true;
    }
    NbtWriter writer;
    writer.tag(10, "");
    writer.tag(10, "Data");
    writer.tag(3, "DataVersion");
    writer.intValue(JAVA_1_14_4_DATA_VERSION);
    writer.tag(10, "Version");
    writer.tag(8, "Name");
    writer.string("1.14.4");
    writer.tag(3, "Id");
    writer.intValue(JAVA_1_14_4_DATA_VERSION);
    writer.tag(1, "Snapshot");
    writer.byte(0);
    writer.endCompound();
    writer.tag(4, "RandomSeed");
    writer.longValue(worldSeed);
    // Custom extension: Nether-only seed when the world was created with
    // separate dimension seeds. Abjava level.dat has no such field; the
    // tag is ignored by vanilla and absent when Nether follows Overworld.
    if (genSettings.netherSeed) {
        writer.tag(4, "NetherSeed");
        writer.longValue(*genSettings.netherSeed);
    }
    writer.tag(8, "generatorName");
    writer.string(generatorTypeStoredName(genSettings.generatorType));
    writer.tag(3, "generatorVersion");
    writer.intValue(generatorTypeInfo(genSettings.generatorType).version);
    // Java writes generatorOptions only when non-empty (flat/buffet).
    if (genSettings.generatorType == WorldGeneratorType::Flat &&
        !genSettings.flatOptions.layers.empty()) {
        writeFlatGeneratorOptions(writer, genSettings.flatOptions);
    } else if (isBuffetGeneratorType(genSettings.generatorType)) {
        writeBuffetGeneratorOptions(writer, genSettings.buffetOptions);
    }
    writer.tag(3, "GameType");
    writer.intValue(gameMode == "creative" ? 1 : gameMode == "adventure" ? 2 : gameMode == "spectator" ? 3 : 0);
    writer.tag(1, "MapFeatures");
    writer.byte(genSettings.structures ? 1 : 0);
    writer.tag(3, "SpawnX");
    writer.intValue(spawnX);
    writer.tag(3, "SpawnY");
    writer.intValue(spawnY);
    writer.tag(3, "SpawnZ");
    writer.intValue(spawnZ);
    writer.tag(4, "Time");
    writer.longValue(static_cast<std::uint64_t>(resolved.worldAge));
    writer.tag(4, "DayTime");
    writer.longValue(static_cast<std::uint64_t>(resolved.dayTime));
    writer.tag(4, "SizeOnDisk");
    writer.longValue(0);
    writer.tag(4, "LastPlayed");
    writer.longValue(std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count());
    writer.tag(8, "LevelName");
    writer.string(levelName);
    writer.tag(3, "version");
    writer.intValue(19133);
    writer.tag(1, "WasModded");
    writer.byte(0);
    writer.tag(9, "ServerBrands");
    if (genSettings.serverBrands.empty()) {
        writer.stringList({"vanilla"});
    } else {
        writer.stringList(genSettings.serverBrands);
    }
    writer.tag(3, "clearWeatherTime");
    writer.intValue(resolved.clearWeatherTime);
    writer.tag(3, "rainTime");
    writer.intValue(resolved.rainTime);
    writer.tag(1, "raining");
    writer.byte(resolved.raining ? 1 : 0);
    writer.tag(3, "thunderTime");
    writer.intValue(resolved.thunderTime);
    writer.tag(1, "thundering");
    writer.byte(resolved.thundering ? 1 : 0);
    // Java LevelInfo: hardcore + allowCommands are creation options stored
    // in level.dat (not derived from the game mode).
    writer.tag(1, "hardcore");
    writer.byte(genSettings.hardcore ? 1 : 0);
    writer.tag(1, "allowCommands");
    writer.byte(genSettings.allowCommands ? 1 : 0);
    writer.tag(1, "bonusChest");
    writer.byte(genSettings.bonusChest ? 1 : 0);
    writer.tag(1, "initialized");
    writer.byte(resolved.initialized ? 1 : 0);
    writer.tag(6, "BorderCenterX");
    writer.doubleValue(0.0);
    writer.tag(6, "BorderCenterZ");
    writer.doubleValue(0.0);
    writer.tag(6, "BorderSize");
    writer.doubleValue(5.9999968e7);
    writer.tag(4, "BorderSizeLerpTime");
    writer.longValue(0);
    writer.tag(6, "BorderSafeZone");
    writer.doubleValue(5.0);
    writer.tag(6, "BorderDamagePerBlock");
    writer.doubleValue(0.2);
    writer.tag(6, "BorderSizeLerpTarget");
    writer.doubleValue(5.9999968e7);
    writer.tag(6, "BorderWarningBlocks");
    writer.doubleValue(5.0);
    writer.tag(6, "BorderWarningTime");
    writer.doubleValue(15.0);
    writer.tag(1, "Difficulty");
    writer.byte(static_cast<std::uint8_t>(std::clamp(difficulty, 0, 3)));
    writer.tag(1, "DifficultyLocked");
    writer.byte(resolved.difficultyLocked ? 1 : 0);
    // Java GameRules.toNbt: every rule serialized as a string value.
    writer.tag(10, "GameRules");
    for (const auto& [ruleName, ruleValue] : resolved.gameRules) {
        writer.tag(8, ruleName);
        writer.string(ruleValue);
    }
    writer.endCompound();
    writer.emptyCompound("DimensionData");
    writer.tag(10, "DataPacks");
    writer.tag(9, "Enabled");
    writer.stringList({"vanilla"});
    writer.tag(9, "Disabled");
    writer.stringList({});
    writer.endCompound();
    writer.tag(9, "ScheduledEvents");
    writer.byte(10);
    writer.intValue(0);
    writer.tag(3, "WanderingTraderSpawnDelay");
    writer.intValue(0);
    writer.tag(3, "WanderingTraderSpawnChance");
    writer.intValue(0);
    if (player && !playerUuid.empty()) {
        writer.tag(10, "Player");
        writePlayerNbt(writer, playerUuid, *player, false);
        writer.endCompound();
    }
    writer.endCompound();
    writer.endCompound();

    const std::filesystem::path worldDir(worldName_);
    const std::filesystem::path levelDat = worldDir / "level.dat";
    const std::filesystem::path levelDatNew = worldDir / "level.dat_new";
    const std::filesystem::path levelDatOld = worldDir / "level.dat_old";
    if (!writeCompressedNbt(levelDatNew, writer.data())) return false;
    std::error_code error;
    if (std::filesystem::exists(levelDat)) {
        std::filesystem::remove(levelDatOld, error);
        error.clear();
        std::filesystem::rename(levelDat, levelDatOld, error);
        if (error) {
            std::filesystem::remove(levelDatNew);
            return false;
        }
    }
    std::filesystem::rename(levelDatNew, levelDat, error);
    if (error) {
        std::filesystem::remove(levelDatNew);
        return false;
    }
    return true;
}

std::filesystem::path WorldSaveHandler::dimensionDirectory(
        const std::string& worldDir, ::world::Dimension dimension) {
    switch (dimension) {
        case ::world::Dimension::Nether: return std::filesystem::path(worldDir) / "DIM-1";
        case ::world::Dimension::End:   return std::filesystem::path(worldDir) / "DIM1";
        default:                        return std::filesystem::path(worldDir);
    }
}

bool WorldSaveHandler::saveChunks(const network::WorldSnapshot& snapshot, std::int64_t lastUpdate,
                                  ::world::Dimension dimension) {
    std::lock_guard<std::mutex> lock(ioMutex_);
    if (!snapshot.isValid() || snapshot.minY != 0 || snapshot.height < 256) return false;

    const std::filesystem::path regionDirectory =
        dimensionDirectory(worldName_, dimension) / "region";
    std::error_code error;
    std::filesystem::create_directories(regionDirectory, error);
    if (error) return false;

    std::map<std::pair<int, int>, RegionData> regions;
    const int minChunkX = floorDiv(snapshot.originX, 16);
    const int minChunkZ = floorDiv(snapshot.originZ, 16);
    const int maxChunkX = floorDiv(static_cast<int>(static_cast<std::int64_t>(snapshot.originX) + snapshot.width - 1), 16);
    const int maxChunkZ = floorDiv(static_cast<int>(static_cast<std::int64_t>(snapshot.originZ) + snapshot.depth - 1), 16);
    for (int chunkZ = minChunkZ; chunkZ <= maxChunkZ; ++chunkZ) {
        for (int chunkX = minChunkX; chunkX <= maxChunkX; ++chunkX) {
            const std::size_t snapshotChunkIndex = static_cast<std::size_t>(chunkX - minChunkX) +
                static_cast<std::size_t>(chunkZ - minChunkZ) * (snapshot.width / 16);
            if (!snapshot.loadedChunks.empty() &&
                (snapshotChunkIndex >= snapshot.loadedChunks.size() || !snapshot.loadedChunks[snapshotChunkIndex])) continue;
            const int regionX = floorDiv(chunkX, 32);
            const int regionZ = floorDiv(chunkZ, 32);
            const auto key = std::make_pair(regionX, regionZ);
            auto found = regions.find(key);
            if (found == regions.end()) {
                RegionData data;
                const std::filesystem::path path = regionDirectory /
                    ("r." + std::to_string(regionX) + "." + std::to_string(regionZ) + ".mca");
                readRegion(path, data);
                found = regions.emplace(key, std::move(data)).first;
            }

            const std::size_t localIndex = static_cast<std::size_t>(chunkX - regionX * 32) +
                                           static_cast<std::size_t>(chunkZ - regionZ * 32) * 32;
            const auto nbt = ChunkSerializer::serialize(snapshot, chunkX, chunkZ, lastUpdate);
            std::vector<std::uint8_t>& record = found->second.chunks[localIndex];
            uLongf compressedSize = compressBound(static_cast<uLong>(nbt.size()));
            std::vector<std::uint8_t> compressed(compressedSize);
            if (compress2(compressed.data(), &compressedSize, nbt.data(),
                          static_cast<uLong>(nbt.size()), Z_DEFAULT_COMPRESSION) != Z_OK) return false;
            compressed.resize(compressedSize);
            record.resize(compressed.size() + 5);
            writeBigEndian(record.data(), static_cast<std::uint32_t>(compressed.size() + 1));
            record[4] = 2;
            std::copy(compressed.begin(), compressed.end(), record.begin() + 5);
            found->second.timestamps[localIndex] = 0;
        }
    }

    const auto now = std::chrono::system_clock::now().time_since_epoch();
    const auto timestamp = static_cast<std::uint32_t>(
        std::chrono::duration_cast<std::chrono::seconds>(now).count());
    for (const auto& entry : regions) {
        const auto& [regionX, regionZ] = entry.first;
        const std::filesystem::path path = regionDirectory /
            ("r." + std::to_string(regionX) + "." + std::to_string(regionZ) + ".mca");
        if (!writeRegion(path, entry.second, timestamp)) return false;
        regionCache_.erase({::world::dimensionName(dimension), regionX, regionZ});
    }
    return true;
}

namespace {

// Java entity-region chunk payload: root "" compound with an "Entities"
// list of compounds plus a "Position" int list (chunk coords).
std::vector<std::uint8_t> writeEntityChunkNbt(int chunkX, int chunkZ,
                                              const std::vector<SavedEntity>& entities) {
    NbtWriter nbt;
    nbt.tag(10, "");
    nbt.tag(3, "DataVersion");
    nbt.intValue(JAVA_1_14_4_DATA_VERSION);
    nbt.tag(9, "Entities");
    nbt.byte(10);
    nbt.intValue(static_cast<std::int32_t>(entities.size()));
    for (const SavedEntity& e : entities) {
        nbt.tag(8, "id");
        nbt.string(e.identifier);
        nbt.tag(9, "Pos");
        nbt.byte(6);
        nbt.intValue(3);
        nbt.doubleValue(e.x);
        nbt.doubleValue(e.y);
        nbt.doubleValue(e.z);
        nbt.tag(9, "Motion");
        nbt.byte(6);
        nbt.intValue(3);
        nbt.doubleValue(0.0);
        nbt.doubleValue(0.0);
        nbt.doubleValue(0.0);
        nbt.tag(9, "Rotation");
        nbt.byte(5);
        nbt.intValue(2);
        nbt.floatValue(e.yaw);
        nbt.floatValue(e.pitch);
        if (e.health >= 0.0f) {
            nbt.tag(5, "Health");
            nbt.floatValue(e.health);
        }
        nbt.tag(1, "OnGround");
        nbt.byte(e.onGround ? 1 : 0);
        nbt.tag(3, "EntityId");
        nbt.intValue(e.id);
        if (e.villager) {
            // Java VillagerData + TraderOfferList.Uses, flattened to ints.
            nbt.tag(10, "VillagerData");
            nbt.tag(3, "Type"); nbt.intValue(e.villagerType);
            nbt.tag(3, "Profession"); nbt.intValue(e.villagerProfession);
            nbt.tag(3, "Level"); nbt.intValue(e.villagerLevel);
            nbt.tag(3, "Xp"); nbt.intValue(e.villagerExperience);
            nbt.tag(9, "Uses");
            nbt.byte(3);
            nbt.intValue(static_cast<std::int32_t>(e.villagerOfferUses.size()));
            for (int uses : e.villagerOfferUses) nbt.intValue(uses);
            nbt.endCompound();
        }
        if (!e.boatType.empty()) {
            // BoatEntity's wood type ("oak" ... "dark_oak") under a
            // "Boat" compound — Java writes the same tag shape.
            nbt.tag(10, "Boat");
            nbt.tag(8, "Type");
            nbt.string(e.boatType);
            nbt.endCompound();
        }
        if (e.frameFacing >= 0) {
            // ItemFrameEntity: Facing (Direction id), Item compound
            // (held stack) and ItemRotation (0-7) — Java's own tag
            // names so the shape stays recognisable.
            nbt.tag(10, "ItemFrame");
            nbt.tag(3, "Facing");
            nbt.intValue(e.frameFacing);
            if (!e.frameItem.empty()) {
                nbt.tag(10, "Item");
                nbt.tag(8, "item");
                nbt.string(e.frameItem);
                nbt.tag(3, "Count");
                nbt.intValue(e.frameItemCount);
                nbt.endCompound();
            }
            nbt.tag(3, "ItemRotation");
            nbt.intValue(e.frameRotation);
            nbt.endCompound();
        }
        if (!e.entityVariant.empty()) {
            // HorseEntity's packed variant string — see SavedEntity.
            nbt.tag(8, "EntityVariant");
            nbt.string(e.entityVariant);
        }
        if (e.crystalShowBottom >= 0) {
            // EndCrystalEntity: ShowBottom + Invulnerable + BeamTarget —
            // Java's own tag names inside an "EndCrystal" compound.
            nbt.tag(10, "EndCrystal");
            nbt.tag(1, "ShowBottom");
            nbt.byte(e.crystalShowBottom != 0 ? 1 : 0);
            nbt.tag(1, "Invulnerable");
            nbt.byte(e.crystalInvulnerable ? 1 : 0);
            if (e.crystalHasBeam) {
                nbt.tag(10, "BeamTarget");
                nbt.tag(3, "X"); nbt.intValue(e.crystalBeamX);
                nbt.tag(3, "Y"); nbt.intValue(e.crystalBeamY);
                nbt.tag(3, "Z"); nbt.intValue(e.crystalBeamZ);
                nbt.endCompound();
            }
            nbt.endCompound();
        }
        if (e.item) {
            nbt.tag(10, "Item");
            nbt.tag(2, "id");
            nbt.shortValue(static_cast<std::int16_t>(e.itemId));
            nbt.tag(1, "Count");
            nbt.byte(static_cast<std::uint8_t>(e.count));
            if (!e.itemIdentifier.empty()) {
                nbt.tag(8, "item");
                nbt.string(e.itemIdentifier);
            }
            if (!e.itemEnchants.empty()) {
                nbt.tag(8, "enchants");
                nbt.string(e.itemEnchants);
            }
            nbt.endCompound();
        }
        nbt.endCompound();
    }
    nbt.tag(9, "Position");
    nbt.byte(3);
    nbt.intValue(2);
    nbt.intValue(chunkX);
    nbt.intValue(chunkZ);
    nbt.endCompound();
    return nbt.data();
}

// chests.dat payload: root compound with a "Chests" list of compounds —
// {x,y,z ints, LootTable string, LootRolled byte, Items list of
// {Slot, item, count, damage}}.
std::vector<std::uint8_t> writeChestsNbt(const std::vector<SavedChest>& chests) {
    NbtWriter nbt;
    nbt.tag(10, "");
    nbt.tag(9, "Chests");
    nbt.byte(10);
    nbt.intValue(static_cast<std::int32_t>(chests.size()));
    for (const SavedChest& c : chests) {
        nbt.tag(3, "x"); nbt.intValue(c.x);
        nbt.tag(3, "y"); nbt.intValue(c.y);
        nbt.tag(3, "z"); nbt.intValue(c.z);
        nbt.tag(8, "LootTable"); nbt.string(c.lootTable);
        nbt.tag(4, "LootTableSeed"); nbt.longValue(c.lootSeed);
        nbt.tag(1, "LootRolled"); nbt.byte(c.lootRolled ? 1 : 0);
        nbt.tag(9, "Items");
        nbt.byte(10);
        nbt.intValue(static_cast<std::int32_t>(c.items.size()));
        for (const SavedChestItem& item : c.items) {
            nbt.tag(1, "Slot"); nbt.byte(static_cast<std::uint8_t>(item.slot));
            nbt.tag(3, "item"); nbt.intValue(item.item);
            nbt.tag(3, "count"); nbt.intValue(item.count);
            nbt.tag(3, "damage"); nbt.intValue(item.damage);
            if (!item.customName.empty()) {
                nbt.tag(8, "customName"); nbt.string(item.customName);
            }
            if (!item.enchants.empty()) {
                nbt.tag(8, "enchants"); nbt.string(item.enchants);
            }
            if (!item.bookPages.empty()) {
                nbt.tag(8, "bookPages"); nbt.string(item.bookPages);
            }
            if (!item.bookTitle.empty()) {
                nbt.tag(8, "bookTitle"); nbt.string(item.bookTitle);
            }
            if (!item.bookAuthor.empty()) {
                nbt.tag(8, "bookAuthor"); nbt.string(item.bookAuthor);
            }
            if (item.bookGeneration != 0) {
                nbt.tag(3, "bookGeneration"); nbt.intValue(item.bookGeneration);
            }
            if (!item.potionType.empty()) {
                nbt.tag(8, "potionType"); nbt.string(item.potionType);
            }
            if (item.customPotionColor >= 0) {
                nbt.tag(3, "customPotionColor"); nbt.intValue(item.customPotionColor);
            }
            if (!item.customPotionEffects.empty()) {
                nbt.tag(8, "customPotionEffects"); nbt.string(item.customPotionEffects);
            }
            if (item.fireworkFlight != 0) {
                nbt.tag(3, "fireworkFlight"); nbt.intValue(item.fireworkFlight);
            }
            if (!item.fireworkExplosions.empty()) {
                nbt.tag(8, "fireworkExplosions"); nbt.string(item.fireworkExplosions);
            }
            nbt.endCompound();
        }
        nbt.endCompound();
    }
    nbt.endCompound();
    return nbt.data();
}

// furnaces.dat payload: root compound with a "Furnaces" list of compounds
// — {x,y,z,Type ints, LitTime, LitTotal, CookTime, CookTotal ints,
// Items list of {Slot,item,count,damage}}.
std::vector<std::uint8_t> writeFurnacesNbt(const std::vector<SavedFurnace>& furnaces) {
    NbtWriter nbt;
    nbt.tag(10, "");
    nbt.tag(9, "Furnaces");
    nbt.byte(10);
    nbt.intValue(static_cast<std::int32_t>(furnaces.size()));
    for (const SavedFurnace& f : furnaces) {
        nbt.tag(3, "x"); nbt.intValue(f.x);
        nbt.tag(3, "y"); nbt.intValue(f.y);
        nbt.tag(3, "z"); nbt.intValue(f.z);
        nbt.tag(3, "Type"); nbt.intValue(f.type);
        nbt.tag(3, "LitTime"); nbt.intValue(f.litTimeRemaining);
        nbt.tag(3, "LitTotal"); nbt.intValue(f.litTotalTime);
        nbt.tag(3, "CookTime"); nbt.intValue(f.cookTime);
        nbt.tag(3, "CookTotal"); nbt.intValue(f.cookTimeTotal);
        nbt.tag(9, "Items");
        nbt.byte(10);
        nbt.intValue(static_cast<std::int32_t>(f.items.size()));
        for (const SavedChestItem& item : f.items) {
            nbt.tag(1, "Slot"); nbt.byte(static_cast<std::uint8_t>(item.slot));
            nbt.tag(3, "item"); nbt.intValue(item.item);
            nbt.tag(3, "count"); nbt.intValue(item.count);
            nbt.tag(3, "damage"); nbt.intValue(item.damage);
            if (!item.customName.empty()) {
                nbt.tag(8, "customName"); nbt.string(item.customName);
            }
            if (!item.enchants.empty()) {
                nbt.tag(8, "enchants"); nbt.string(item.enchants);
            }
            if (!item.bookPages.empty()) {
                nbt.tag(8, "bookPages"); nbt.string(item.bookPages);
            }
            if (!item.bookTitle.empty()) {
                nbt.tag(8, "bookTitle"); nbt.string(item.bookTitle);
            }
            if (!item.bookAuthor.empty()) {
                nbt.tag(8, "bookAuthor"); nbt.string(item.bookAuthor);
            }
            if (item.bookGeneration != 0) {
                nbt.tag(3, "bookGeneration"); nbt.intValue(item.bookGeneration);
            }
            if (!item.potionType.empty()) {
                nbt.tag(8, "potionType"); nbt.string(item.potionType);
            }
            if (item.customPotionColor >= 0) {
                nbt.tag(3, "customPotionColor"); nbt.intValue(item.customPotionColor);
            }
            if (!item.customPotionEffects.empty()) {
                nbt.tag(8, "customPotionEffects"); nbt.string(item.customPotionEffects);
            }
            if (item.fireworkFlight != 0) {
                nbt.tag(3, "fireworkFlight"); nbt.intValue(item.fireworkFlight);
            }
            if (!item.fireworkExplosions.empty()) {
                nbt.tag(8, "fireworkExplosions"); nbt.string(item.fireworkExplosions);
            }
            nbt.endCompound();
        }
        nbt.endCompound();
    }
    nbt.endCompound();
    return nbt.data();
}

// brewing_stands.dat payload: same shape as furnaces.dat minus the
// furnace progress fields — {x,y,z,BrewTime,Fuel,Items}.
std::vector<std::uint8_t> writeBrewingNbt(const std::vector<SavedBrewingStand>& stands) {
    NbtWriter nbt;
    nbt.tag(10, "");
    nbt.tag(9, "BrewingStands");
    nbt.byte(10);
    nbt.intValue(static_cast<std::int32_t>(stands.size()));
    for (const SavedBrewingStand& s : stands) {
        nbt.tag(3, "x"); nbt.intValue(s.x);
        nbt.tag(3, "y"); nbt.intValue(s.y);
        nbt.tag(3, "z"); nbt.intValue(s.z);
        nbt.tag(3, "BrewTime"); nbt.intValue(s.brewTime);
        nbt.tag(3, "Fuel"); nbt.intValue(s.fuel);
        nbt.tag(9, "Items");
        nbt.byte(10);
        nbt.intValue(static_cast<std::int32_t>(s.items.size()));
        for (const SavedChestItem& item : s.items) {
            nbt.tag(1, "Slot"); nbt.byte(static_cast<std::uint8_t>(item.slot));
            nbt.tag(3, "item"); nbt.intValue(item.item);
            nbt.tag(3, "count"); nbt.intValue(item.count);
            nbt.tag(3, "damage"); nbt.intValue(item.damage);
            if (!item.customName.empty()) {
                nbt.tag(8, "customName"); nbt.string(item.customName);
            }
            if (!item.enchants.empty()) {
                nbt.tag(8, "enchants"); nbt.string(item.enchants);
            }
            if (!item.bookPages.empty()) {
                nbt.tag(8, "bookPages"); nbt.string(item.bookPages);
            }
            if (!item.bookTitle.empty()) {
                nbt.tag(8, "bookTitle"); nbt.string(item.bookTitle);
            }
            if (!item.bookAuthor.empty()) {
                nbt.tag(8, "bookAuthor"); nbt.string(item.bookAuthor);
            }
            if (item.bookGeneration != 0) {
                nbt.tag(3, "bookGeneration"); nbt.intValue(item.bookGeneration);
            }
            if (!item.potionType.empty()) {
                nbt.tag(8, "potionType"); nbt.string(item.potionType);
            }
            if (item.customPotionColor >= 0) {
                nbt.tag(3, "customPotionColor"); nbt.intValue(item.customPotionColor);
            }
            if (!item.customPotionEffects.empty()) {
                nbt.tag(8, "customPotionEffects"); nbt.string(item.customPotionEffects);
            }
            if (item.fireworkFlight != 0) {
                nbt.tag(3, "fireworkFlight"); nbt.intValue(item.fireworkFlight);
            }
            if (!item.fireworkExplosions.empty()) {
                nbt.tag(8, "fireworkExplosions"); nbt.string(item.fireworkExplosions);
            }
            nbt.endCompound();
        }
        nbt.endCompound();
    }
    nbt.endCompound();
    return nbt.data();
}

} // namespace

bool WorldSaveHandler::saveEntities(::world::Dimension dimension,
                                    const std::vector<SavedEntity>& entities) {
    std::lock_guard<std::mutex> lock(ioMutex_);
    const std::filesystem::path entityDirectory =
        dimensionDirectory(worldName_, dimension) / "entities";
    std::error_code error;
    std::filesystem::create_directories(entityDirectory, error);
    if (error) return false;

    // Group entities by chunk, then by 32x32-chunk region like Java.
    std::map<std::pair<int, int>,
             std::map<int, std::vector<SavedEntity>>> regions;
    for (const SavedEntity& entity : entities) {
        const int chunkX = floorDiv(static_cast<int>(std::floor(entity.x)), 16);
        const int chunkZ = floorDiv(static_cast<int>(std::floor(entity.z)), 16);
        const auto region = std::make_pair(floorDiv(chunkX, 32), floorDiv(chunkZ, 32));
        const int localIndex = (chunkX - region.first * 32) +
                               (chunkZ - region.second * 32) * 32;
        regions[region][localIndex].push_back(entity);
    }

    const auto now = std::chrono::system_clock::now().time_since_epoch();
    const auto timestamp = static_cast<std::uint32_t>(
        std::chrono::duration_cast<std::chrono::seconds>(now).count());
    std::set<std::string> written;
    for (const auto& [regionKey, chunks] : regions) {
        RegionData data;
        for (const auto& [localIndex, chunkEntities] : chunks) {
            // Recover chunk coords from the local slot for the Position tag.
            const int localX = localIndex % 32;
            const int localZ = localIndex / 32;
            const int chunkX = regionKey.first * 32 + localX;
            const int chunkZ = regionKey.second * 32 + localZ;
            const auto nbt = writeEntityChunkNbt(chunkX, chunkZ, chunkEntities);
            std::vector<std::uint8_t>& record = data.chunks[localIndex];
            uLongf compressedSize = compressBound(static_cast<uLong>(nbt.size()));
            std::vector<std::uint8_t> compressed(compressedSize);
            if (compress2(compressed.data(), &compressedSize, nbt.data(),
                          static_cast<uLong>(nbt.size()), Z_DEFAULT_COMPRESSION) != Z_OK)
                return false;
            compressed.resize(compressedSize);
            record.resize(compressed.size() + 5);
            writeBigEndian(record.data(),
                           static_cast<std::uint32_t>(compressed.size() + 1));
            record[4] = 2;
            std::copy(compressed.begin(), compressed.end(), record.begin() + 5);
            data.timestamps[localIndex] = 0;
        }
        const std::string filename =
            "r." + std::to_string(regionKey.first) + "." +
            std::to_string(regionKey.second) + ".mca";
        if (!writeRegion(entityDirectory / filename, data, timestamp)) return false;
        written.insert(filename);
    }

    // Remove entity region files whose chunks no longer have entities.
    for (const auto& entry : std::filesystem::directory_iterator(entityDirectory, error)) {
        if (error) break;
        if (entry.path().extension() != ".mca") continue;
        if (written.find(entry.path().filename().string()) == written.end()) {
            std::filesystem::remove(entry.path(), error);
            if (error) return false;
        }
    }
    return true;
}

std::vector<SavedEntity> WorldSaveHandler::loadEntities(
        ::world::Dimension dimension) const {
    std::lock_guard<std::mutex> lock(ioMutex_);
    std::vector<SavedEntity> entities;
    const std::filesystem::path entityDirectory =
        dimensionDirectory(worldName_, dimension) / "entities";
    std::error_code error;
    if (!std::filesystem::exists(entityDirectory, error) || error) return entities;
    for (const auto& entry : std::filesystem::directory_iterator(entityDirectory, error)) {
        if (error) break;
        if (entry.path().extension() != ".mca") continue;
        RegionData region;
        readRegion(entry.path(), region);
        for (const auto& record : region.chunks) {
            if (record.size() < 6 || record[4] != 2) continue;
            std::vector<std::uint8_t> nbt;
            if (!decompressChunk(record.data() + 5, record.size() - 5, 2, nbt)) continue;
            NbtReader reader(nbt);
            reader.readEntitiesChunk(entities);
        }
    }
    return entities;
}

bool WorldSaveHandler::saveChests(::world::Dimension dimension,
                                  const std::vector<SavedChest>& chests) {
    std::lock_guard<std::mutex> lock(ioMutex_);
    const std::filesystem::path path =
        dimensionDirectory(worldName_, dimension) / "chests.dat";
    return writeCompressedNbt(path, writeChestsNbt(chests));
}

std::vector<SavedChest> WorldSaveHandler::loadChests(
        ::world::Dimension dimension) const {
    std::lock_guard<std::mutex> lock(ioMutex_);
    std::vector<SavedChest> chests;
    const std::filesystem::path path =
        dimensionDirectory(worldName_, dimension) / "chests.dat";
    std::ifstream input(path, std::ios::binary);
    if (!input) return chests;
    const std::vector<std::uint8_t> compressed(
        (std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
    std::vector<std::uint8_t> uncompressed;
    if (!gzipDecompress(compressed, uncompressed)) return chests;
    NbtReader reader(uncompressed);
    reader.readChestsFile(chests);
    return chests;
}

bool WorldSaveHandler::saveFurnaces(::world::Dimension dimension,
                                    const std::vector<SavedFurnace>& furnaces) {
    std::lock_guard<std::mutex> lock(ioMutex_);
    const std::filesystem::path path =
        dimensionDirectory(worldName_, dimension) / "furnaces.dat";
    return writeCompressedNbt(path, writeFurnacesNbt(furnaces));
}

std::vector<SavedFurnace> WorldSaveHandler::loadFurnaces(
        ::world::Dimension dimension) const {
    std::lock_guard<std::mutex> lock(ioMutex_);
    std::vector<SavedFurnace> furnaces;
    const std::filesystem::path path =
        dimensionDirectory(worldName_, dimension) / "furnaces.dat";
    std::ifstream input(path, std::ios::binary);
    if (!input) return furnaces;
    const std::vector<std::uint8_t> compressed(
        (std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
    std::vector<std::uint8_t> uncompressed;
    if (!gzipDecompress(compressed, uncompressed)) return furnaces;
    NbtReader reader(uncompressed);
    reader.readFurnacesFile(furnaces);
    return furnaces;
}

bool WorldSaveHandler::saveBrewingStands(
        ::world::Dimension dimension,
        const std::vector<SavedBrewingStand>& stands) {
    std::lock_guard<std::mutex> lock(ioMutex_);
    const std::filesystem::path path =
        dimensionDirectory(worldName_, dimension) / "brewing_stands.dat";
    return writeCompressedNbt(path, writeBrewingNbt(stands));
}

std::vector<SavedBrewingStand> WorldSaveHandler::loadBrewingStands(
        ::world::Dimension dimension) const {
    std::lock_guard<std::mutex> lock(ioMutex_);
    std::vector<SavedBrewingStand> stands;
    const std::filesystem::path path =
        dimensionDirectory(worldName_, dimension) / "brewing_stands.dat";
    std::ifstream input(path, std::ios::binary);
    if (!input) return stands;
    const std::vector<std::uint8_t> compressed(
        (std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
    std::vector<std::uint8_t> uncompressed;
    if (!gzipDecompress(compressed, uncompressed)) return stands;
    NbtReader reader(uncompressed);
    reader.readBrewingFile(stands);
    return stands;
}

// Java LevelStorage data/end_dragon_fight.dat — the EnderDragonFight
// SavedData compound, gzipped NBT like every other .dat in the save.
bool WorldSaveHandler::saveDragonFight(const SavedDragonFight& fight) {
    std::lock_guard<std::mutex> lock(ioMutex_);
    const std::filesystem::path dir =
        std::filesystem::path(worldName_) / "data";
    std::error_code error;
    std::filesystem::create_directories(dir, error);
    if (error) return false;
    auto tag = std::make_shared<nbt::CompoundTag>();
    tag->putBoolean("DragonKilled", fight.dragonKilled);
    tag->putBoolean("PreviouslyKilled", fight.previouslyKilled);
    if (fight.exitPortalY >= 0) {
        auto pos = std::make_shared<nbt::CompoundTag>();
        pos->putInt("Y", fight.exitPortalY);
        tag->putCompound("ExitPortalLocation", pos);
    }
    tag->putIntArray("Gateways", fight.gateways);
    tag->putBoolean("CrystalsSeeded", fight.crystalsSeeded);
    try {
        nbt::NbtIo::writeCompressed(dir / "end_dragon_fight.dat", tag);
        return true;
    } catch (const std::exception& e) {
        ::util::Logger::error("WorldSave",
            "saveDragonFight failed: " + std::string(e.what()));
        return false;
    }
}

bool WorldSaveHandler::loadDragonFight(SavedDragonFight& fight) const {
    std::lock_guard<std::mutex> lock(ioMutex_);
    const std::filesystem::path path =
        std::filesystem::path(worldName_) / "data" / "end_dragon_fight.dat";
    std::error_code error;
    if (!std::filesystem::exists(path, error) || error) return false;
    try {
        auto tag = nbt::NbtIo::readCompressed(path);
        if (!tag) return false;
        // Java readFromNbt: without DragonKilled the fight defaults to
        // killed+previouslyKilled (legacy world without the data file is
        // handled by the caller's portal scan instead).
        if (!tag->contains("DragonKilled", 99)) return false;
        fight.dragonKilled = tag->getBoolean("DragonKilled");
        fight.previouslyKilled = tag->getBoolean("PreviouslyKilled");
        fight.exitPortalY = -1;
        if (auto pos = tag->getCompound("ExitPortalLocation"))
            fight.exitPortalY = pos->getInt("Y");
        fight.gateways = tag->getIntArray("Gateways");
        fight.crystalsSeeded = tag->getBoolean("CrystalsSeeded");
        return true;
    } catch (const std::exception&) {
        return false;
    }
}

std::vector<std::uint8_t> WorldSaveHandler::emptyRegionBytes_;

const std::vector<std::uint8_t>& WorldSaveHandler::regionBytes(
        int regionX, int regionZ, ::world::Dimension dimension) const {
    const auto key = std::make_tuple(::world::dimensionName(dimension), regionX, regionZ);
    const std::filesystem::path path =
        dimensionDirectory(worldName_, dimension) / "region" /
        ("r." + std::to_string(regionX) + "." + std::to_string(regionZ) + ".mca");
    std::error_code error;
    const auto writeTime = std::filesystem::last_write_time(path, error);
    if (error) return emptyRegionBytes_;

    const auto cached = regionCache_.find(key);
    if (cached != regionCache_.end() && cached->second.first == writeTime) {
        return cached->second.second;
    }

    if (regionCache_.size() >= 32) regionCache_.clear();
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        regionCache_.erase(key);
        return emptyRegionBytes_;
    }
    std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(input)),
                                   std::istreambuf_iterator<char>());
    auto& entry = regionCache_[key];
    entry.first = writeTime;
    entry.second = std::move(bytes);
    return entry.second;
}

bool WorldSaveHandler::loadChunk(network::WorldSnapshot& snapshot, int chunkX, int chunkZ,
                                 ::world::Dimension dimension) const {
    return loadChunk(snapshot, chunkX, chunkZ, dimension, nullptr);
}

bool WorldSaveHandler::loadChunk(network::WorldSnapshot& snapshot, int chunkX, int chunkZ,
                                 ::world::Dimension dimension,
                                 std::vector<SavedEntity>* entities) const {
    std::lock_guard<std::mutex> lock(ioMutex_);
    const int regionX = floorDiv(chunkX, 32);
    const int regionZ = floorDiv(chunkZ, 32);
    const std::size_t localIndex = static_cast<std::size_t>(chunkX - regionX * 32) +
                                   static_cast<std::size_t>(chunkZ - regionZ * 32) * 32;
    std::vector<std::uint8_t> nbt;
    if (!readChunkNbt(regionBytes(regionX, regionZ, dimension), localIndex, nbt) ||
        !ChunkSerializer::deserialize(nbt, chunkX, chunkZ, snapshot)) {
        return false;
    }
    if (entities) {
        entities->clear();
        NbtReader reader(nbt);
        reader.readChunkEntities(*entities);
    }
    return true;
}

bool WorldSaveHandler::loadOrGenerateChunks(network::WorldSnapshot& snapshot, std::int64_t worldSeed,
                                            ::world::Dimension dimension) {
    const int centerChunkX = floorDiv(snapshot.originX + snapshot.width / 2, 16);
    const int centerChunkZ = floorDiv(snapshot.originZ + snapshot.depth / 2, 16);
    const int radius = std::max(snapshot.width, snapshot.depth) / 32;
    return loadOrGenerateChunks(snapshot, worldSeed, centerChunkX, centerChunkZ, radius, false,
                                {}, dimension);
}

bool WorldSaveHandler::loadOrGenerateChunks(network::WorldSnapshot& snapshot, std::int64_t worldSeed,
                                             int centerChunkX, int centerChunkZ, int radius,
                                             bool circular,
                                             const std::function<void(int, int, std::vector<std::uint16_t>,
                                                                      std::vector<std::uint8_t>)>& onChunkLoaded,
                                             ::world::Dimension dimension) {
    if (!snapshot.isValid() || snapshot.minY != 0 || snapshot.height < 256 ||
        snapshot.originX % 16 != 0 || snapshot.originZ % 16 != 0 ||
        snapshot.width % 16 != 0 || snapshot.depth % 16 != 0 || radius < 0) return false;

    snapshot.loadedChunks.assign(static_cast<std::size_t>(snapshot.width / 16) * (snapshot.depth / 16), 0);

    std::vector<std::pair<int, int>> chunkOffsets;
    chunkOffsets.reserve(static_cast<std::size_t>(snapshot.width / 16) * (snapshot.depth / 16));
    for (int offsetZ = 0; offsetZ < snapshot.depth; offsetZ += 16) {
        for (int offsetX = 0; offsetX < snapshot.width; offsetX += 16) {
            chunkOffsets.emplace_back(offsetX, offsetZ);
        }
    }
    std::sort(chunkOffsets.begin(), chunkOffsets.end(), [&](const auto& first, const auto& second) {
        const int firstX = snapshot.originX / 16 + first.first / 16 - centerChunkX;
        const int firstZ = snapshot.originZ / 16 + first.second / 16 - centerChunkZ;
        const int secondX = snapshot.originX / 16 + second.first / 16 - centerChunkX;
        const int secondZ = snapshot.originZ / 16 + second.second / 16 - centerChunkZ;
         return std::make_tuple(firstX * firstX + firstZ * firstZ, firstZ, firstX) <
             std::make_tuple(secondX * secondX + secondZ * secondZ, secondZ, secondX);
    });

    for (const auto& [offsetX, offsetZ] : chunkOffsets) {
            const int chunkX = snapshot.originX / 16 + offsetX / 16;
            const int chunkZ = snapshot.originZ / 16 + offsetZ / 16;
            const int distanceX = chunkX - centerChunkX;
            const int distanceZ = chunkZ - centerChunkZ;
            if (circular && !ChunkDistance::isWithinCircularViewDistance(distanceX, distanceZ, radius)) continue;

            // Java WorldGenerationProgressListener: the loading screen's
            // chunk map tracks each chunk from generation start to FULL.
            if (auto* progress = activeWorldGenProgress()) {
                progress->setChunkStatus(chunkX, chunkZ, WorldGenStatus::Noise);
            }
            if (auto* logger = activeWorldGenProgressLogger()) {
                logger->setChunkStatus(chunkX, chunkZ, WorldGenStatus::Noise);
            }

            const std::size_t snapshotChunkIndex = static_cast<std::size_t>(offsetX / 16) +
                static_cast<std::size_t>(offsetZ / 16) * (snapshot.width / 16);
            std::vector<std::uint16_t> chunkBlocks;
            std::vector<std::uint8_t> chunkBiomes;
            if (loadChunk(snapshot, chunkX, chunkZ, dimension)) {
                chunkBlocks.resize(16 * 16 * 256);
                for (int y = 0; y < 256; ++y) {
                    for (int z = 0; z < 16; ++z) {
                        for (int x = 0; x < 16; ++x) {
                            chunkBlocks[(static_cast<std::size_t>(y) * 16 + z) * 16 + x] =
                                snapshot.getBlock(offsetX + x, y, offsetZ + z);
                        }
                    }
                }
                chunkBiomes.resize(16 * 16, 1);
                if (!snapshot.biomes.empty()) {
                    for (int z = 0; z < 16; ++z) {
                        for (int x = 0; x < 16; ++x) {
                            chunkBiomes[z * 16 + x] = snapshot.biomes[
                                static_cast<std::size_t>(offsetZ + z) * snapshot.width + offsetX + x];
                        }
                    }
                }
            } else {
                if (dimension == ::world::Dimension::Nether) {
                    chunkBlocks = ChunkSerializer::generateNetherBlockVolume(
                        worldSeed, chunkX * 16, chunkZ * 16, 16, 16, 0, 256);
                    chunkBiomes = ChunkSerializer::generateNetherBiomeMap(
                        worldSeed, chunkX * 16, chunkZ * 16, 16, 16);
                } else if (dimension == ::world::Dimension::End) {
                    chunkBlocks = ChunkSerializer::generateEndBlockVolume(
                        worldSeed, chunkX * 16, chunkZ * 16, 16, 16, 0, 256);
                    chunkBiomes = ChunkSerializer::generateEndBiomeMap(
                        worldSeed, chunkX * 16, chunkZ * 16, 16, 16);
                } else {
                    chunkBlocks = ChunkSerializer::generateOverworldChunkBlocks(
                        worldSeed, chunkX, chunkZ);
                    chunkBiomes = ChunkSerializer::generateBiomeMap(
                        worldSeed, chunkX * 16, chunkZ * 16, 16, 16);
                }
                for (int z = 0; z < 16; ++z) {
                    for (int x = 0; x < 16; ++x) {
                        if (!snapshot.biomes.empty()) {
                            snapshot.biomes[static_cast<std::size_t>(offsetZ + z) * snapshot.width + offsetX + x] =
                                chunkBiomes[static_cast<std::size_t>(z) * 16 + x];
                        }
                    }
                }
                for (int y = 0; y < 256; ++y) {
                    for (int z = 0; z < 16; ++z) {
                        for (int x = 0; x < 16; ++x) {
                            const std::size_t snapshotIndex =
                                (static_cast<std::size_t>(offsetZ + z) * snapshot.width + offsetX + x) +
                                static_cast<std::size_t>(y) * snapshot.width * snapshot.depth;
                            snapshot.blocks[snapshotIndex] = chunkBlocks[
                                (static_cast<std::size_t>(y) * 16 + z) * 16 + x];
                        }
                    }
                }
            }
            snapshot.loadedChunks[snapshotChunkIndex] = 1;
            if (auto* progress = activeWorldGenProgress()) {
                progress->setChunkStatus(chunkX, chunkZ, WorldGenStatus::Full);
            }
            if (auto* logger = activeWorldGenProgressLogger()) {
                logger->setChunkStatus(chunkX, chunkZ, WorldGenStatus::Full);
            }
            if (onChunkLoaded) {
                onChunkLoaded(chunkX, chunkZ, std::move(chunkBlocks), std::move(chunkBiomes));
            }
    }
    return saveChunks(snapshot, 0, dimension);
}

// Session lock methods
void WorldSaveHandler::writeSessionLock() {
    std::filesystem::path worldDir(worldName_);
    std::filesystem::path sessionLock = worldDir / "session.lock";

    std::ofstream file(sessionLock, std::ios::binary);
    if (file.is_open()) {
        std::array<std::uint8_t, 8> bytes{};
        const std::uint64_t value = static_cast<std::uint64_t>(saveStartTime_);
        for (int i = 0; i < 8; ++i) bytes[i] = static_cast<std::uint8_t>(value >> (56 - i * 8));
        file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        file.close();
    } else {
        ::util::Logger::error("World", "Failed to write session lock for world: " + worldName_);
    }
}

void WorldSaveHandler::checkSessionLock() {
    std::filesystem::path worldDir(worldName_);
    std::filesystem::path sessionLock = worldDir / "session.lock";

    if (!std::filesystem::exists(sessionLock)) {
        // Java SessionLock.check: no lock file means the world is free.
        return;
    }

    std::ifstream file(sessionLock, std::ios::binary);
    if (file.is_open()) {
        std::array<std::uint8_t, 8> bytes{};
        file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        std::uint64_t raw = 0;
        for (std::uint8_t byte : bytes) raw = (raw << 8) | byte;
        const std::int64_t savedTime = static_cast<std::int64_t>(raw);
        file.close();

        if (savedTime != saveStartTime_) {
            ::util::Logger::warn("World", "Session lock mismatch for world: " + worldName_
                      + " (saved: " + std::to_string(savedTime) + ", current: " + std::to_string(saveStartTime_) + ")");
            // In Java, this throws SessionLockException
        }
    } else {
        ::util::Logger::error("World", "Failed to read session lock for world: " + worldName_);
    }
}

void WorldSaveHandler::releaseSessionLock() {
    std::error_code error;
    std::filesystem::remove(std::filesystem::path(worldName_) / "session.lock", error);
}

// Properties read — Java LevelStorage.readLevelProperties: level.dat with
// level.dat_old fallback; nullptr when neither exists, LevelStorageException
// on corrupt data.
level::LevelProperties* WorldSaveHandler::readProperties() {
    const std::filesystem::path worldDir(worldName_);
    const std::array<std::filesystem::path, 2> paths = {
        worldDir / "level.dat", worldDir / "level.dat_old"
    };
    for (const auto& path : paths) {
        std::ifstream input(path, std::ios::binary);
        if (!input) continue;
        const std::vector<std::uint8_t> compressed(
            (std::istreambuf_iterator<char>(input)),
            std::istreambuf_iterator<char>());
        std::vector<std::uint8_t> uncompressed;
        if (!gzipDecompress(compressed, uncompressed)) {
            throw level::storage::LevelStorageException(
                "Invalid level.dat (failed to decompress): " + path.string());
        }
        auto props = std::make_unique<level::LevelProperties>();
        NbtReader propsReader(uncompressed);
        if (!propsReader.readLevelPropertiesDocument(*props)) {
            throw level::storage::LevelStorageException(
                "Invalid level.dat (missing Data compound): " + path.string());
        }
        return props.release();
    }
    return nullptr;
}

// Player data methods
bool WorldSaveHandler::savePlayerData(const std::string& playerUuid,
                                      const SavedPlayerPosition& position) {
    std::lock_guard<std::mutex> lock(ioMutex_);
    std::array<std::uint8_t, 16> uuidBytes{};
    if (!parseUuidBytes(playerUuid, uuidBytes)) return false;

    NbtWriter writer;
    writer.tag(10, "");
    writePlayerNbt(writer, playerUuid, position, true);
    writer.endCompound();

    const std::filesystem::path playerDataDir = std::filesystem::path(worldName_) / "playerdata";
    std::error_code error;
    std::filesystem::create_directories(playerDataDir, error);
    if (error) return false;
    return writeCompressedNbt(playerDataDir / (formatUuid(uuidBytes) + ".dat"), writer.data());
}

bool WorldSaveHandler::loadPlayerData(const std::string& playerUuid,
                                     SavedPlayerPosition& position) const {
    std::array<std::uint8_t, 16> uuidBytes{};
    if (!parseUuidBytes(playerUuid, uuidBytes)) return false;
    const std::filesystem::path path = std::filesystem::path(worldName_) / "playerdata" /
                                       (formatUuid(uuidBytes) + ".dat");
    std::ifstream input(path, std::ios::binary);
    if (!input) return false;
    const std::vector<std::uint8_t> compressed((std::istreambuf_iterator<char>(input)),
                                               std::istreambuf_iterator<char>());
    std::vector<std::uint8_t> uncompressed;
    if (!gzipDecompress(compressed, uncompressed)) return false;
    NbtReader reader(uncompressed);
    return reader.readRootCompound(position);
}

bool WorldSaveHandler::loadWorldMetadata(SavedWorldMetadata& metadata) const {
    const std::filesystem::path worldDir(worldName_);
    const std::array<std::filesystem::path, 2> paths = {
        worldDir / "level.dat", worldDir / "level.dat_old"
    };
    for (const auto& path : paths) {
        if (readWorldMetadataFile(path, metadata)) return true;
    }
    return false;
}

void WorldSaveHandler::setPendingWorldGen(const SavedWorldMetadata& metadata) {
    std::lock_guard<std::mutex> lock(ioMutex_);
    pendingWorldGen_ = metadata;
    hasPendingWorldGen_ = true;
}

SavedWorldMetadata WorldSaveHandler::worldGenSettings() const {
    std::lock_guard<std::mutex> lock(ioMutex_);
    if (hasPendingWorldGen_) return pendingWorldGen_;
    SavedWorldMetadata metadata;
    loadWorldMetadata(metadata);
    return metadata;
}

bool WorldSaveHandler::readWorldMetadataFile(const std::filesystem::path& levelDatPath,
                                             SavedWorldMetadata& metadata) {
    std::ifstream input(levelDatPath, std::ios::binary);
    if (!input) return false;
    const std::vector<std::uint8_t> compressed((std::istreambuf_iterator<char>(input)),
                                              std::istreambuf_iterator<char>());
    std::vector<std::uint8_t> uncompressed;
    if (!gzipDecompress(compressed, uncompressed)) return false;
    NbtReader reader(uncompressed);
    return reader.readWorldMetadata(metadata);
}

bool WorldSaveHandler::renameLevelDisplayName(const std::filesystem::path& levelDatPath,
                                              const std::string& newName) {
    std::ifstream input(levelDatPath, std::ios::binary);
    if (!input) return false;
    const std::vector<std::uint8_t> compressed((std::istreambuf_iterator<char>(input)),
                                              std::istreambuf_iterator<char>());
    std::vector<std::uint8_t> nbt;
    if (!gzipDecompress(compressed, nbt)) return false;

    NbtReader reader(nbt);
    std::size_t begin = 0;
    std::size_t end = 0;
    if (!reader.findNamedStringPayload("Data", "LevelName", begin, end)) return false;
    if (newName.size() > 0xFFFF) return false;

    // Splice the new string payload (u16 length + utf8 bytes) over the old one.
    std::vector<std::uint8_t> patched;
    patched.reserve(nbt.size() + newName.size());
    patched.insert(patched.end(), nbt.begin(), nbt.begin() + static_cast<std::ptrdiff_t>(begin));
    patched.push_back(static_cast<std::uint8_t>(newName.size() >> 8));
    patched.push_back(static_cast<std::uint8_t>(newName.size() & 0xFF));
    patched.insert(patched.end(), newName.begin(), newName.end());
    patched.insert(patched.end(), nbt.begin() + static_cast<std::ptrdiff_t>(end), nbt.end());

    const std::vector<std::uint8_t> recompressed = gzipCompress(patched);
    if (recompressed.empty()) return false;

    const std::filesystem::path levelDatNew = levelDatPath.parent_path() / "level.dat_new";
    const std::filesystem::path levelDatOld = levelDatPath.parent_path() / "level.dat_old";
    {
        std::ofstream output(levelDatNew, std::ios::binary | std::ios::trunc);
        if (!output) return false;
        output.write(reinterpret_cast<const char*>(recompressed.data()),
                     static_cast<std::streamsize>(recompressed.size()));
        if (!output) return false;
    }
    std::error_code error;
    if (std::filesystem::exists(levelDatPath)) {
        std::filesystem::remove(levelDatOld, error);
        error.clear();
        std::filesystem::rename(levelDatPath, levelDatOld, error);
        if (error) {
            std::filesystem::remove(levelDatNew);
            return false;
        }
    }
    std::filesystem::rename(levelDatNew, levelDatPath, error);
    if (error) {
        std::filesystem::remove(levelDatNew);
        return false;
    }
    return true;
}

std::vector<std::string> WorldSaveHandler::getSavedPlayerIds() {
    std::vector<std::string> playerIds;

    std::filesystem::path worldDir(worldName_);
    std::filesystem::path playerDataDir = worldDir / "playerdata";

    if (!std::filesystem::exists(playerDataDir)) {
        return playerIds;
    }

    for (const auto& entry : std::filesystem::directory_iterator(playerDataDir)) {
        if (entry.path().extension() == ".dat") {
            std::string filename = entry.path().stem().string();
            playerIds.push_back(filename);
        }
    }

    return playerIds;
}

// Accessors
StructureManager* WorldSaveHandler::getStructureManager() {
    return structureManager_;
}

DataFixer* WorldSaveHandler::getDataFixer() {
    return dataFixer_;
}

} // namespace world
