#include "network/JavaClientTranslator.h"

#include "block/Blocks.h"
#include "entity/EntityType.h"
#include "inventory/ItemRegistry.h"
#include "inventory/ItemStack.h"
#include "network/JavaBiomeMap.h"
#include "network/JavaBlockMap.h"
#include "network/JavaBlockStateMap.h"
#include "network/JavaEntityMap.h"
#include "network/JavaItemMap.h"
#include "network/Packet.h"
#include "network/packet/BlockUpdateS2CPacket.h"
#include "network/packet/ChatMessageC2SPacket.h"
#include "network/packet/ChatMessageS2CPacket.h"
#include "network/packet/ChunkDataS2CPacket.h"
#include "network/packet/ClientCommandC2SPacket.h"
#include "network/packet/ClickWindowC2SPacket.h"
#include "network/packet/CloseContainerC2SPacket.h"
#include "network/packet/CloseContainerS2CPacket.h"
#include "network/packet/CommandTreeS2CPacket.h"
#include "network/packet/ConfirmGuiActionC2SPacket.h"
#include "network/packet/ConfirmGuiActionS2CPacket.h"
#include "network/packet/ContainerPropertyUpdateS2CPacket.h"
#include "network/packet/ClientSettingsC2SPacket.h"
#include "network/packet/CommandSuggestionsS2CPacket.h"
#include "network/packet/ContainerSlotUpdateS2CPacket.h"
#include "network/packet/DimensionChangeS2CPacket.h"
#include "network/packet/DisconnectS2CPacket.h"
#include "network/packet/DroppedItemSpawnS2CPacket.h"
#include "network/packet/EntitiesDestroyS2CPacket.h"
#include "network/packet/EntityEquipmentS2CPacket.h"
#include "network/packet/EntityVelocityS2CPacket.h"
#include "network/packet/ExplosionS2CPacket.h"
#include "network/packet/GameJoinS2CPacket.h"
#include "network/packet/GameStateChangeS2CPacket.h"
#include "network/packet/HeldItemChangeS2CPacket.h"
#include "network/packet/InventoryS2CPacket.h"
#include "network/packet/KeepAliveS2CPacket.h"
#include "network/packet/LoginSuccessS2CPacket.h"
#include "network/packet/PlayerInteractEntityC2SPacket.h"
#include "network/packet/PlayerPositionLookS2CPacket.h"
#include "network/packet/OpenChestS2CPacket.h"
#include "network/packet/PlayerListS2CPacket.h"
#include "network/packet/RequestCommandCompletionsC2SPacket.h"
#include "network/packet/EntitySetHeadYawS2CPacket.h"
#include "network/packet/EntityStatusS2CPacket.h"
#include "network/packet/RemotePlayerSpawnS2CPacket.h"
#include "network/packet/StatisticsS2CPacket.h"
#include "stat/Stats.h"
#include "network/packet/MapUpdateS2CPacket.h"
#include "network/packet/ResourcePackSendS2CPacket.h"
#include "network/JavaProtocolMapping.h"
#include "network/packet/SetInventorySlotC2SPacket.h"
#include "network/packet/SpawnEntityS2CPacket.h"
#include "network/packet/ItemFrameUpdateS2CPacket.h"
#include "network/packet/TeleportEntityS2CPacket.h"
#include "network/packet/UnloadChunkS2CPacket.h"
#include "network/packet/UpdateHealthS2CPacket.h"
#include "network/packet/ExperienceBarUpdateS2CPacket.h"
#include "network/packet/WorldTimeUpdateS2CPacket.h"
#include "network/packet/ScoreboardPackets.h"
#include "network/packet/AdvancementPackets.h"
#include "util/Logger.h"
#include "util/math/BlockPos.h"
#include "world/Dimension.h"
#include "world/gen/BiomeRegistry.h"

#include <zlib.h>

#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace network {
namespace {

constexpr std::int32_t kMaxPacketSize = 0x200000;
constexpr std::size_t kChunkBlockCount = 16 * 16 * 256;

std::string packetIdString(std::int32_t packetId) {
    char text[16];
    std::snprintf(text, sizeof(text), "0x%02X", packetId & 0xFF);
    return text;
}

std::vector<std::uint8_t> remainingBytes(PacketByteBuf& buf) {
    const auto& data = buf.getData();
    return {data.begin() + static_cast<std::ptrdiff_t>(buf.readerIndex()),
            data.begin() + static_cast<std::ptrdiff_t>(buf.writerIndex())};
}

void skipBytes(PacketByteBuf& buf, std::size_t count) {
    if (count > buf.readableBytes()) throw std::runtime_error("NBT skip past end");
    buf.readerIndex(buf.readerIndex() + count);
}

void skipUtf(PacketByteBuf& buf) {
    const std::uint32_t length = buf.readUnsignedShort();
    skipBytes(buf, length);
}

void skipNbtPayload(PacketByteBuf& buf, int type, int depth);

void skipNbtCompound(PacketByteBuf& buf, int depth) {
    if (depth > 64) throw std::runtime_error("NBT too deep");
    for (;;) {
        if (buf.readableBytes() < 1) throw std::runtime_error("NBT compound truncated");
        const int type = buf.readUnsignedByte();
        if (type == 0) return;
        if (type < 1 || type > 12) throw std::runtime_error("NBT bad tag type");
        skipUtf(buf);
        skipNbtPayload(buf, type, depth + 1);
    }
}

void skipNbtPayload(PacketByteBuf& buf, int type, int depth) {
    if (depth > 64) throw std::runtime_error("NBT too deep");
    switch (type) {
        case 1: skipBytes(buf, 1); break;
        case 2: skipBytes(buf, 2); break;
        case 3: skipBytes(buf, 4); break;
        case 4: skipBytes(buf, 8); break;
        case 5: skipBytes(buf, 4); break;
        case 6: skipBytes(buf, 8); break;
        case 7: {
            const std::int32_t n = buf.readInt();
            if (n < 0 || static_cast<std::uint64_t>(n) > buf.readableBytes())
                throw std::runtime_error("NBT byte array too large");
            skipBytes(buf, static_cast<std::size_t>(n));
            break;
        }
        case 8:
            skipUtf(buf);
            break;
        case 9: {
            const int elementType = buf.readUnsignedByte();
            const std::int32_t n = buf.readInt();
            if (n < 0 || n > 0x100000) throw std::runtime_error("NBT list too large");
            if (elementType == 0) break;
            if (elementType < 1 || elementType > 12) throw std::runtime_error("NBT bad list type");
            for (std::int32_t i = 0; i < n; ++i) skipNbtPayload(buf, elementType, depth + 1);
            break;
        }
        case 10:
            skipNbtCompound(buf, depth + 1);
            break;
        case 11: {
            const std::int32_t n = buf.readInt();
            if (n < 0 || static_cast<std::uint64_t>(n) * 4 > buf.readableBytes())
                throw std::runtime_error("NBT int array too large");
            skipBytes(buf, static_cast<std::size_t>(n) * 4);
            break;
        }
        case 12: {
            const std::int32_t n = buf.readInt();
            if (n < 0 || static_cast<std::uint64_t>(n) * 8 > buf.readableBytes())
                throw std::runtime_error("NBT long array too large");
            skipBytes(buf, static_cast<std::size_t>(n) * 8);
            break;
        }
        default:
            throw std::runtime_error("NBT unknown tag type");
    }
}

void skipNbtTag(PacketByteBuf& buf) {
    const int type = buf.readUnsignedByte();
    if (type == 0) return;
    if (type < 1 || type > 12) throw std::runtime_error("NBT bad tag type");
    skipUtf(buf);
    skipNbtPayload(buf, type, 1);
}

void skipCompoundTag(PacketByteBuf& buf);

std::string readNbtUtf(PacketByteBuf& buf) {
    const std::uint32_t length = buf.readUnsignedShort();
    if (length > buf.readableBytes()) throw std::runtime_error("NBT string past end");
    const auto& data = buf.getData();
    std::string out(reinterpret_cast<const char*>(data.data() + buf.readerIndex()), length);
    buf.readerIndex(buf.readerIndex() + length);
    return out;
}

// Walks a compound payload looking for display.Name (TAG_String). Everything
// is still consumed so the stream stays aligned; `out` keeps the first hit.
void scanCompoundDisplayName(PacketByteBuf& buf, int depth, bool inDisplay,
                             std::string& out, int* color, int* mapId) {
    if (depth > 64) throw std::runtime_error("NBT too deep");
    for (;;) {
        if (buf.readableBytes() < 1) throw std::runtime_error("NBT compound truncated");
        const int type = buf.readUnsignedByte();
        if (type == 0) return;
        if (type < 1 || type > 12) throw std::runtime_error("NBT bad tag type");
        const std::string name = readNbtUtf(buf);
        if (inDisplay && type == 8 && name == "Name" && out.empty()) {
            out = readNbtUtf(buf);
            continue;
        }
        if (inDisplay && type == 3 && name == "color" && color && *color < 0) {
            *color = buf.readInt(); // dye color for leather armor
            continue;
        }
        if (!inDisplay && type == 3 && name == "map" && mapId && *mapId < 0) {
            *mapId = buf.readInt(); // filled_map id
            continue;
        }
        if (!inDisplay && type == 10 && name == "display") {
            scanCompoundDisplayName(buf, depth + 1, true, out, color, mapId);
            continue;
        }
        skipNbtPayload(buf, type, depth + 1);
    }
}

// Parses the root compound tag of an item stack and returns the raw
// display.Name string ("" when absent or malformed).
std::string extractItemDisplayName(PacketByteBuf& buf, int* color = nullptr,
                                   int* mapId = nullptr) {
    if (buf.readableBytes() < 1) return {};
    const std::size_t mark = buf.readerIndex();
    const int type = buf.readUnsignedByte();
    if (type == 0) return {};
    if (type != 10) {
        buf.readerIndex(mark);
        skipCompoundTag(buf);
        return {};
    }
    (void)readNbtUtf(buf); // root tag name (empty for item NBT)
    std::string out;
    scanCompoundDisplayName(buf, 1, false, out, color, mapId);
    return out;
}

std::string renderItemDisplayName(std::string_view nbtName);

void skipCompoundTag(PacketByteBuf& buf) {
    if (buf.readableBytes() < 1) return;
    const std::size_t mark = buf.readerIndex();
    const int type = buf.readUnsignedByte();
    if (type == 0) return;
    buf.readerIndex(mark);
    skipNbtTag(buf);
}

std::vector<std::uint8_t> inflatePacket(const std::vector<std::uint8_t>& compressed,
                                        std::size_t expectedSize) {
    z_stream stream{};
    stream.next_in = const_cast<Bytef*>(compressed.data());
    stream.avail_in = static_cast<uInt>(compressed.size());
    if (inflateInit(&stream) != Z_OK) return {};

    std::vector<std::uint8_t> out(expectedSize);
    stream.next_out = out.data();
    stream.avail_out = static_cast<uInt>(out.size());
    int ret = inflate(&stream, Z_FINISH);
    const std::size_t produced = out.size() - stream.avail_out;
    inflateEnd(&stream);
    if (ret != Z_STREAM_END && ret != Z_OK) return {};
    if (produced != expectedSize) return {};
    return out;
}

std::vector<std::uint8_t> deflatePacket(const std::vector<std::uint8_t>& input) {
    z_stream stream{};
    if (deflateInit(&stream, Z_DEFAULT_COMPRESSION) != Z_OK) return {};
    const uLong bound = deflateBound(&stream, static_cast<uLong>(input.size()));
    std::vector<std::uint8_t> out(static_cast<std::size_t>(bound));
    stream.next_in = const_cast<Bytef*>(input.data());
    stream.avail_in = static_cast<uInt>(input.size());
    stream.next_out = out.data();
    stream.avail_out = static_cast<uInt>(out.size());
    const int ret = deflate(&stream, Z_FINISH);
    const std::size_t produced = out.size() - stream.avail_out;
    deflateEnd(&stream);
    if (ret != Z_STREAM_END) return {};
    out.resize(produced);
    return out;
}

std::unordered_map<std::string, std::string> parseProperties(std::string_view props) {
    std::unordered_map<std::string, std::string> out;
    std::size_t start = 0;
    while (start <= props.size()) {
        const std::size_t end = props.find(';', start);
        const std::string_view part = props.substr(start, end == std::string_view::npos ? end : end - start);
        const std::size_t eq = part.find('=');
        if (eq != std::string_view::npos) {
            out[std::string(part.substr(0, eq))] = std::string(part.substr(eq + 1));
        }
        if (end == std::string_view::npos) break;
        start = end + 1;
    }
    return out;
}

std::uint16_t javaStateToBlockId(std::uint32_t stateId) {
    static std::unordered_map<std::uint32_t, std::uint16_t> cache;
    const auto found = cache.find(stateId);
    if (found != cache.end()) return found->second;

    std::uint16_t local = 0;
    if (const auto* state = network::java::findJavaBlockState(stateId)) {
        local = static_cast<std::uint16_t>(
            block::Blocks::stateId(std::string(state->name), parseProperties(state->properties)));
    }
    cache.emplace(stateId, local);
    return local;
}

std::uint8_t javaBiomeToLocal(std::uint32_t biomeId) {
    return world::gen::BiomeRegistry::fromName(std::string(network::java::javaBiomeName(biomeId))).id;
}

inventory::ItemStack readJavaItemStack(PacketByteBuf& buf, int* colorOut = nullptr) {
    inventory::ItemStack stack;
    if (!buf.readBoolean()) return stack;

    const std::uint32_t rawItemId = static_cast<std::uint32_t>(buf.readVarInt());
    stack.count = buf.readByte();
    int mapId = -1;
    stack.customName = renderItemDisplayName(
        extractItemDisplayName(buf, colorOut, &mapId));
    stack.mapId = mapId;

    if (const auto* def = inventory::ItemRegistry::byIdentifier(
            std::string(network::java::javaItemName(rawItemId)))) {
        stack.item = def->id;
    } else {
        stack.item = 0;
        stack.count = 0;
    }
    return stack;
}

int javaRawIdForLocalItem(int localItemId) {
    const auto* def = inventory::ItemRegistry::byId(localItemId);
    if (!def) return -1;

    static const std::unordered_map<std::string, std::uint32_t> rawByName = [] {
        std::unordered_map<std::string, std::uint32_t> map;
        map.reserve(sizeof(network::java::kJavaItemNames) / sizeof(network::java::kJavaItemNames[0]));
        for (std::uint32_t i = 0;
             i < sizeof(network::java::kJavaItemNames) / sizeof(network::java::kJavaItemNames[0]); ++i) {
            map.emplace(std::string(network::java::kJavaItemNames[i]), i);
        }
        return map;
    }();

    std::string name = def->identifier;
    if (name.rfind("minecraft:", 0) != 0) name = "minecraft:" + name;
    const auto found = rawByName.find(name);
    return found == rawByName.end() ? -1 : static_cast<int>(found->second);
}

void writeJavaItemStack(PacketByteBuf& buf, const inventory::ItemStack& stack) {
    if (stack.isEmpty()) {
        buf.writeBoolean(false);
        return;
    }
    const int rawItemId = javaRawIdForLocalItem(stack.item);
    if (rawItemId < 0) {
        buf.writeBoolean(false);
        return;
    }
    buf.writeBoolean(true);
    buf.writeVarInt(rawItemId);
    buf.writeByte(static_cast<std::int8_t>(stack.count));
    buf.writeByte(0); // no NBT
}

// Java truncates chat by UTF-16 code units (String.substring), not by UTF-8
// bytes. Decode UTF-8 and stop before exceeding the unit limit so multibyte
// characters are never split.
std::string truncateUtf8ToUtf16Length(const std::string& value, std::size_t maxUnits) {
    std::size_t units = 0;
    std::size_t end = 0;
    while (end < value.size()) {
        const std::uint8_t lead = static_cast<std::uint8_t>(value[end]);
        std::size_t length = 1;
        std::size_t charUnits = 1;
        if (lead < 0x80) {
            length = 1;
        } else if ((lead & 0xE0) == 0xC0) {
            length = 2;
        } else if ((lead & 0xF0) == 0xE0) {
            length = 3;
        } else if ((lead & 0xF8) == 0xF0) {
            length = 4;
            charUnits = 2;
        } else {
            length = 1; // invalid UTF-8 lead; keep one byte as one unit
        }
        if (end + length > value.size()) break;
        if (units + charUnits > maxUnits) break;
        units += charUnits;
        end += length;
    }
    return value.substr(0, end);
}

int javaEntityTypeToLocal(std::uint32_t entityTypeId) {
    return entity::EntityTypes::idForIdentifier(
        std::string(network::java::javaEntityName(entityTypeId)));
}

float javaAngleToDegrees(std::int8_t angle) {
    return static_cast<float>(angle) * (360.0f / 256.0f);
}

void skipJavaString(PacketByteBuf& buf) {
    const std::int32_t length = buf.readVarInt();
    if (length < 0 || length > kMaxPacketSize) throw std::runtime_error("String too large");
    skipBytes(buf, static_cast<std::size_t>(length));
}

void skipTrackedDataValue(PacketByteBuf& buf, std::int32_t serializer) {
    switch (serializer) {
        case 0: skipBytes(buf, 1); break;                    // byte
        case 1: (void)buf.readVarInt(); break;               // int
        case 2: skipBytes(buf, 4); break;                    // float
        case 3: case 4: skipJavaString(buf); break;          // string / text component
        case 5:                                            // optional text component
            if (buf.readBoolean()) skipJavaString(buf);
            break;
        case 6: (void)readJavaItemStack(buf); break;         // item stack
        case 7: skipBytes(buf, 1); break;                    // boolean
        case 8: skipBytes(buf, 12); break;                   // rotation
        case 9: skipBytes(buf, 8); break;                    // block pos
        case 10:                                           // optional block pos
            if (buf.readBoolean()) skipBytes(buf, 8);
            break;
        case 11: case 13: case 17: case 18: (void)buf.readVarInt(); break;
        case 12:                                           // optional uuid
            if (buf.readBoolean()) skipBytes(buf, 16);
            break;
        case 14: skipCompoundTag(buf); break;               // compound tag
        case 16:                                           // villager data
            (void)buf.readVarInt();
            (void)buf.readVarInt();
            (void)buf.readVarInt();
            break;
        default:
            throw std::runtime_error("Unsupported entity metadata serializer");
    }
}

void skipTrackedData(PacketByteBuf& buf) {
    for (;;) {
        const std::int32_t id = buf.readUnsignedByte();
        if (id == 255) return;
        skipTrackedDataValue(buf, buf.readVarInt());
    }
}

std::uint64_t packedGet(const std::vector<std::uint64_t>& storage, std::size_t index, int bits) {
    const std::uint64_t mask = bits >= 64 ? ~std::uint64_t{0} : ((std::uint64_t{1} << bits) - 1);
    const std::size_t bitIndex = index * static_cast<std::size_t>(bits);
    const std::size_t word = bitIndex >> 6;
    const int offset = static_cast<int>(bitIndex & 63);
    if (word >= storage.size()) return 0;
    std::uint64_t value = storage[word] >> offset;
    if (offset + bits > 64 && word + 1 < storage.size()) {
        value |= storage[word + 1] << (64 - offset);
    }
    return value & mask;
}

void decodeChunkSection(PacketByteBuf& data, int sectionIndex,
                        std::vector<std::uint16_t>& blocks,
                        std::unordered_map<std::uint32_t, std::uint16_t>& stateCache) {
    data.readShort(); // non-empty block count, not needed client-side
    const int paletteBits = data.readUnsignedByte();
    if (paletteBits > 14) throw std::runtime_error("Chunk section bad palette size");
    const bool globalPalette = paletteBits >= 9;
    const int elementBits = paletteBits <= 4 ? 4 : (globalPalette ? 14 : paletteBits);

    std::vector<std::uint32_t> palette;
    if (!globalPalette) {
        const int paletteSize = data.readVarInt();
        if (paletteSize < 0 || paletteSize > (1 << elementBits)) {
            throw std::runtime_error("Chunk section bad palette count");
        }
        palette.reserve(static_cast<std::size_t>(paletteSize));
        for (int i = 0; i < paletteSize; ++i) palette.push_back(static_cast<std::uint32_t>(data.readVarInt()));
    }

    const int expectedLongs = static_cast<int>((4096 * elementBits + 63) / 64);
    const int longCount = data.readVarInt();
    if (longCount != expectedLongs) throw std::runtime_error("Chunk section bad long array");
    std::vector<std::uint64_t> storage(static_cast<std::size_t>(longCount));
    for (auto& value : storage) value = static_cast<std::uint64_t>(data.readLong());

    for (std::size_t i = 0; i < 4096; ++i) {
        const std::uint32_t packed = static_cast<std::uint32_t>(packedGet(storage, i, elementBits));
        std::uint32_t javaState = 0;
        if (globalPalette) {
            javaState = packed;
        } else if (packed < palette.size()) {
            javaState = palette[packed];
        }

        std::uint16_t local = 0;
        const auto cached = stateCache.find(javaState);
        if (cached != stateCache.end()) {
            local = cached->second;
        } else {
            local = javaStateToBlockId(javaState);
            stateCache.emplace(javaState, local);
        }

        const int x = static_cast<int>(i & 15);
        const int z = static_cast<int>((i >> 4) & 15);
        const int y = static_cast<int>((i >> 8) & 15);
        const int worldY = sectionIndex * 16 + y;
        if (worldY >= 0 && worldY < 256) {
            blocks[(static_cast<std::size_t>(worldY) * 16 + z) * 16 + x] = local;
        }
    }
}

std::unique_ptr<Packet> decodeChunkData(PacketByteBuf& buf, int dimension,
                                        std::unordered_map<std::uint64_t, std::vector<std::uint16_t>>& chunkBlocks) {
    auto packet = std::make_unique<packet::s2c::play::ChunkDataS2CPacket>();
    const int chunkX = buf.readInt();
    const int chunkZ = buf.readInt();
    packet->chunkX = chunkX;
    packet->chunkZ = chunkZ;
    packet->isFullChunk = buf.readBoolean();
    const int sectionMask = buf.readVarInt();
    skipCompoundTag(buf); // heightmaps

    const int dataLength = buf.readVarInt();
    if (dataLength < 0 || dataLength > kMaxPacketSize) throw std::runtime_error("Chunk data too large");
    std::vector<std::uint8_t> sectionBytes(static_cast<std::size_t>(dataLength));
    if (dataLength > 0) buf.readBytes(sectionBytes.data(), sectionBytes.size());
    PacketByteBuf sectionBuf(std::move(sectionBytes));

    const std::uint64_t key = (static_cast<std::uint64_t>(static_cast<std::uint32_t>(chunkX)) << 32) |
                              static_cast<std::uint32_t>(chunkZ);
    const bool partial = !packet->isFullChunk;
    if (partial) {
        const auto cached = chunkBlocks.find(key);
        if (cached != chunkBlocks.end()) packet->blocks = cached->second;
        else packet->blocks.assign(kChunkBlockCount, 0);
    } else {
        packet->blocks.assign(kChunkBlockCount, 0);
    }

    static thread_local std::unordered_map<std::uint32_t, std::uint16_t> stateCache;
    for (int section = 0; section < 16; ++section) {
        if ((sectionMask & (1 << section)) == 0) continue;
        decodeChunkSection(sectionBuf, section, packet->blocks, stateCache);
    }

    if (packet->isFullChunk) {
        packet->biomes.reserve(256);
        for (int i = 0; i < 256; ++i) {
            packet->biomes.push_back(javaBiomeToLocal(static_cast<std::uint32_t>(sectionBuf.readInt())));
        }
    }

    const int blockEntityCount = buf.readVarInt();
    if (blockEntityCount < 0 || blockEntityCount > 4096) throw std::runtime_error("Chunk block entities too many");
    for (int i = 0; i < blockEntityCount; ++i) skipCompoundTag(buf);

    chunkBlocks[key] = packet->blocks;
    packet->dimension = static_cast<std::uint8_t>(dimension);
    return packet;
}

// --- Minimal JSON parser (enough for Minecraft text components) -----------

struct JsonValue {
    enum class Type { Null, Bool, Number, String, Array, Object };
    Type type = Type::Null;
    std::string str;
    std::vector<JsonValue> array;
    std::vector<std::pair<std::string, JsonValue>> object;

    const JsonValue* find(const std::string& key) const {
        if (type != Type::Object) return nullptr;
        for (const auto& kv : object) {
            if (kv.first == key) return &kv.second;
        }
        return nullptr;
    }
};

struct JsonParser {
    const char* p;
    const char* end;

    void skipWs() {
        while (p < end && (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')) ++p;
    }

    bool consume(char c) {
        skipWs();
        if (p < end && *p == c) { ++p; return true; }
        return false;
    }

    bool parse(JsonValue& out) {
        skipWs();
        return p < end && parseValue(out);
    }

    bool parseValue(JsonValue& out) {
        if (p >= end) return false;
        switch (*p) {
            case '{': return parseObject(out);
            case '[': return parseArray(out);
            case '"': out.type = JsonValue::Type::String; return parseString(out.str);
            case 't': return parseLiteral("true", out, JsonValue::Type::Bool);
            case 'f': return parseLiteral("false", out, JsonValue::Type::Bool);
            case 'n': return parseLiteral("null", out, JsonValue::Type::Null);
            default: return parseNumber(out);
        }
    }

    bool parseLiteral(const char* word, JsonValue& out, JsonValue::Type type) {
        const std::size_t n = std::strlen(word);
        if (static_cast<std::size_t>(end - p) < n || std::memcmp(p, word, n) != 0) return false;
        p += n;
        out.type = type;
        out.str = word;
        return true;
    }

    bool parseNumber(JsonValue& out) {
        const char* start = p;
        if (p < end && (*p == '-' || *p == '+')) ++p;
        while (p < end && ((*p >= '0' && *p <= '9') || *p == '.' || *p == 'e' ||
                           *p == 'E' || *p == '-' || *p == '+')) {
            ++p;
        }
        if (p == start) return false;
        out.type = JsonValue::Type::Number;
        out.str.assign(start, p);
        return true;
    }

    static void appendUtf8(std::string& out, std::uint32_t cp) {
        if (cp == 0xA7) { // section sign -> single byte for the GUI font path
            out.push_back(static_cast<char>(0xA7));
        } else if (cp < 0x80) {
            out.push_back(static_cast<char>(cp));
        } else if (cp < 0x800) {
            out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else if (cp < 0x10000) {
            out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
    }

    bool parseString(std::string& out) {
        if (p >= end || *p != '"') return false;
        ++p;
        out.clear();
        while (p < end) {
            const char c = *p++;
            if (c == '"') return true;
            if (c != '\\') {
                // Normalize UTF-8 section sign (C2 A7) to a single byte.
                if (static_cast<unsigned char>(c) == 0xC2 && p < end &&
                    static_cast<unsigned char>(*p) == 0xA7) {
                    ++p;
                    out.push_back(static_cast<char>(0xA7));
                } else {
                    out.push_back(c);
                }
                continue;
            }
            if (p >= end) return false;
            const char esc = *p++;
            switch (esc) {
                case '"': out.push_back('"'); break;
                case '\\': out.push_back('\\'); break;
                case '/': out.push_back('/'); break;
                case 'b': out.push_back('\b'); break;
                case 'f': out.push_back('\f'); break;
                case 'n': out.push_back('\n'); break;
                case 'r': out.push_back('\r'); break;
                case 't': out.push_back('\t'); break;
                case 'u': {
                    if (end - p < 4) return false;
                    std::uint32_t cp = 0;
                    for (int i = 0; i < 4; ++i) {
                        const char h = *p++;
                        cp <<= 4;
                        if (h >= '0' && h <= '9') cp |= static_cast<std::uint32_t>(h - '0');
                        else if (h >= 'a' && h <= 'f') cp |= static_cast<std::uint32_t>(h - 'a' + 10);
                        else if (h >= 'A' && h <= 'F') cp |= static_cast<std::uint32_t>(h - 'A' + 10);
                        else return false;
                    }
                    appendUtf8(out, cp);
                    break;
                }
                default: return false;
            }
        }
        return false;
    }

    bool parseArray(JsonValue& out) {
        ++p; // '['
        out.type = JsonValue::Type::Array;
        skipWs();
        if (consume(']')) return true;
        for (;;) {
            JsonValue element;
            if (!parseValue(element)) return false;
            out.array.push_back(std::move(element));
            if (consume(']')) return true;
            if (!consume(',')) return false;
        }
    }

    bool parseObject(JsonValue& out) {
        ++p; // '{'
        out.type = JsonValue::Type::Object;
        skipWs();
        if (consume('}')) return true;
        for (;;) {
            skipWs();
            std::string key;
            if (!parseString(key)) return false;
            if (!consume(':')) return false;
            JsonValue value;
            if (!parseValue(value)) return false;
            out.object.emplace_back(std::move(key), std::move(value));
            if (consume('}')) return true;
            if (!consume(',')) return false;
        }
    }
};

// --- Text component -> §-formatted plain string -----------------------------

char colorCodeForName(const std::string& name) {
    static const std::unordered_map<std::string, char> colors = {
        {"black", '0'}, {"dark_blue", '1'}, {"dark_green", '2'},
        {"dark_aqua", '3'}, {"dark_red", '4'}, {"dark_purple", '5'},
        {"gold", '6'}, {"gray", '7'}, {"dark_gray", '8'}, {"blue", '9'},
        {"green", 'a'}, {"aqua", 'b'}, {"red", 'c'}, {"light_purple", 'd'},
        {"yellow", 'e'}, {"white", 'f'},
    };
    const auto it = colors.find(name);
    return it == colors.end() ? '\0' : it->second;
}

std::string renderTextComponent(const JsonValue& node, const std::string& stylePrefix);

std::string translateText(const std::string& key, const JsonValue* with) {
    std::vector<std::string> args;
    if (with && with->type == JsonValue::Type::Array) {
        for (const auto& arg : with->array) args.push_back(renderTextComponent(arg, ""));
    }
    auto argAt = [&](std::size_t i) -> const std::string& {
        static const std::string empty;
        return i < args.size() ? args[i] : empty;
    };
    if (key == "chat.type.text" || key == "chat.type.announcement") {
        return argAt(0) + ": " + argAt(1);
    }
    if (key == "chat.type.team.text" || key == "chat.type.team.announcement") {
        return "[" + argAt(0) + "] " + argAt(2) + ": " + argAt(1);
    }
    if (args.empty()) return key;
    std::string out;
    for (std::size_t i = 0; i < args.size(); ++i) {
        if (i) out.push_back(' ');
        out += args[i];
    }
    return out;
}

std::string renderTextComponentObject(const JsonValue& node, const std::string& stylePrefix) {
    std::string style = stylePrefix;
    if (const JsonValue* color = node.find("color")) {
        if (color->type == JsonValue::Type::String) {
            const char code = colorCodeForName(color->str);
            if (code != '\0') {
                style.push_back(static_cast<char>(0xA7));
                style.push_back(code);
            }
        }
    }
    static const std::pair<const char*, char> formats[] = {
        {"bold", 'l'}, {"italic", 'o'}, {"underlined", 'n'},
        {"strikethrough", 'm'}, {"obfuscated", 'k'},
    };
    for (const auto& fmt : formats) {
        if (const JsonValue* flag = node.find(fmt.first)) {
            if (flag->type == JsonValue::Type::Bool && flag->str == "true") {
                style.push_back(static_cast<char>(0xA7));
                style.push_back(fmt.second);
            }
        }
    }

    std::string out = style;
    if (const JsonValue* text = node.find("text")) {
        if (text->type == JsonValue::Type::String) out += text->str;
    }
    if (const JsonValue* translate = node.find("translate")) {
        if (translate->type == JsonValue::Type::String) {
            out += translateText(translate->str, node.find("with"));
        }
    }
    if (const JsonValue* extra = node.find("extra")) {
        if (extra->type == JsonValue::Type::Array) {
            for (const auto& child : extra->array) {
                out += renderTextComponent(child, style);
            }
        }
    }
    return out;
}

std::string renderTextComponent(const JsonValue& node, const std::string& stylePrefix) {
    switch (node.type) {
        case JsonValue::Type::String:
            return stylePrefix + node.str;
        case JsonValue::Type::Object:
            return renderTextComponentObject(node, stylePrefix);
        case JsonValue::Type::Array: {
            std::string out = stylePrefix;
            for (const auto& child : node.array) out += renderTextComponent(child, "");
            return out;
        }
        default:
            return stylePrefix;
    }
}

bool parseJsonComponent(std::string_view json, JsonValue& root) {
    JsonParser parser{json.data(), json.data() + json.size()};
    if (!parser.parse(root)) return false;
    JsonParser trailing = parser;
    trailing.skipWs();
    return trailing.p == trailing.end;
}

std::string stripJsonText(std::string_view json) {
    JsonValue root;
    if (!parseJsonComponent(json, root)) {
        // Not JSON (plain text or legacy formatting): pass through.
        return std::string(json);
    }
    // A successfully parsed component may legitimately render to "" (Java
    // servers use empty text components as chat spacers) — do not fall back
    // to the raw JSON in that case.
    return renderTextComponent(root, "");
}

// display.Name is a JSON text component in 1.14 (plain strings also occur);
// stripJsonText passes non-JSON through unchanged.
std::string renderItemDisplayName(std::string_view nbtName) {
    if (nbtName.empty()) return {};
    return stripJsonText(nbtName);
}

// Consume the per-argument-type payload that follows the argument type id in
// a Declare Commands node (mirrors Minecraft's ArgumentTypes.fromPacket).
void skipArgumentTypeData(PacketByteBuf& buf, const std::string& typeId) {
    const std::string name = typeId.substr(typeId.find(':') + 1);
    if (name == "integer") {
        const int flags = buf.readUnsignedByte();
        if (flags & 1) buf.readInt();
        if (flags & 2) buf.readInt();
    } else if (name == "long") {
        const int flags = buf.readUnsignedByte();
        if (flags & 1) buf.readLong();
        if (flags & 2) buf.readLong();
    } else if (name == "float") {
        const int flags = buf.readUnsignedByte();
        if (flags & 1) buf.readFloat();
        if (flags & 2) buf.readFloat();
    } else if (name == "double") {
        const int flags = buf.readUnsignedByte();
        if (flags & 1) buf.readDouble();
        if (flags & 2) buf.readDouble();
    } else if (name == "string") {
        buf.readVarInt(); // StringType ordinal
    } else if (name == "entity" || name == "score_holder") {
        buf.readUnsignedByte();
    }
    // bool and all minecraft:* types use ConstantArgumentSerializer (no data).
}

std::unique_ptr<Packet> decodeCommandTree(PacketByteBuf& buf) {
    auto packet = std::make_unique<packet::s2c::play::CommandTreeS2CPacket>();
    const int count = buf.readVarInt();
    if (count < 0 || count > 65536) throw std::runtime_error("Command tree too large");
    packet->nodes.reserve(static_cast<std::size_t>(count));
    for (int i = 0; i < count; ++i) {
        const int flags = buf.readUnsignedByte();
        const int type = flags & 3;
        const int childCount = buf.readVarInt();
        if (childCount < 0 || childCount > count) throw std::runtime_error("Command tree bad children");

        packet::s2c::play::CommandTreeS2CPacket::Node node;
        node.isArgument = type == 2;
        for (int c = 0; c < childCount; ++c) node.children.push_back(buf.readVarInt());
        if ((flags & 8) != 0) buf.readVarInt(); // redirect target

        if (type == 1) { // literal
            node.name = buf.readString(32767);
        } else if (type == 2) { // argument
            node.name = buf.readString(32767);
            const std::string argType = buf.readString(32767);
            skipArgumentTypeData(buf, argType);
            if ((flags & 0x10) != 0) buf.readString(32767); // suggestion provider id
        }
        packet->nodes.push_back(std::move(node));
    }
    packet->rootIndex = buf.readVarInt();
    return packet;
}

// Container-type registry id (Registry.CONTAINER order in 1.14.4) -> number
// of container-side slots that precede the player inventory in the window.
int javaContainerSlotCount(int containerTypeId) {
    static const int slots[] = {
        9, 18, 27, 36, 45, 54, // generic_9x1 .. generic_9x6
        9,                     // generic_3x3
        3,                     // anvil
        1,                     // beacon
        3,                     // blast_furnace
        5,                     // brewing_stand
        10,                    // crafting
        2,                     // enchantment
        3,                     // furnace
        3,                     // grindstone
        5,                     // hopper
        1,                     // lectern
        4,                     // loom
        3,                     // merchant
        27,                    // shulker_box
        3,                     // smoker
        3,                     // cartography_table
        2,                     // stonecutter
    };
    if (containerTypeId < 0 ||
        containerTypeId >= static_cast<int>(sizeof(slots) / sizeof(slots[0]))) {
        return 27;
    }
    return slots[containerTypeId];
}

} // namespace

std::unique_ptr<Packet> JavaClientTranslator::decodeClientboundFrame(
    const std::vector<std::uint8_t>& frame, NetworkState state) {
    std::vector<std::uint8_t> packetBytes;
    if (compressionThreshold_ >= 0) {
        PacketByteBuf frameBuf(frame);
        const std::int32_t dataLength = frameBuf.readVarInt();
        if (dataLength == 0) {
            packetBytes = remainingBytes(frameBuf);
        } else {
            if (dataLength < 0 || dataLength > kMaxPacketSize) return nullptr;
            const std::vector<std::uint8_t> compressed = remainingBytes(frameBuf);
            packetBytes = inflatePacket(compressed, static_cast<std::size_t>(dataLength));
            if (packetBytes.empty()) return nullptr;
        }
    } else {
        packetBytes = frame;
    }

    PacketByteBuf buf(std::move(packetBytes));
    const std::int32_t packetId = buf.readVarInt();
    if (state == NetworkState::LOGIN) return decodeLoginPacket(packetId, buf);
    if (state == NetworkState::PLAY) return decodePlayPacket(packetId, buf);
    util::Logger::debug("Net", "Unhandled Java packet state=" +
        std::to_string(static_cast<int>(state)) + " id=" + packetIdString(packetId));
    return nullptr;
}

std::unique_ptr<Packet> JavaClientTranslator::decodeLoginPacket(std::int32_t packetId, PacketByteBuf& buf) {
    switch (packetId) {
        case 0x00: { // Login Disconnect
            auto packet = std::make_unique<packet::DisconnectS2CPacket>();
            packet->reason = stripJsonText(buf.readString(262144));
            return packet;
        }
        case 0x01: { // Encryption Request: online-mode is unsupported.
            auto packet = std::make_unique<packet::DisconnectS2CPacket>();
            packet->reason = "Online-mode encryption is not supported";
            return packet;
        }
        case 0x02: { // Login Success
            auto packet = std::make_unique<packet::s2c::login::LoginSuccessS2CPacket>();
            packet->playerId = buf.readString(36);
            packet->playerName = buf.readString(16);
            return packet;
        }
        case 0x03: { // Set Compression
            compressionThreshold_ = buf.readVarInt();
            return nullptr;
        }
        case 0x04: // Login Plugin Request: ignore unsupported plugin channels.
        default:
            util::Logger::debug("Net", "Unhandled Java login packet id=" +
                packetIdString(packetId) + " remaining=" +
                std::to_string(buf.readableBytes()));
            return nullptr;
    }
}

std::unique_ptr<Packet> JavaClientTranslator::decodeEntityTrackerUpdate(PacketByteBuf& buf) {
    const int entityId = buf.readVarInt();
    const auto it = entityStates_.find(entityId);
    const bool isItem = it != entityStates_.end() && it->second.isItem;
    const bool isItemFrame = it != entityStates_.end() && it->second.isItemFrame;
    inventory::ItemStack stack;
    bool sawItemStack = false;
    bool sawFrameRotation = false;
    int frameRotation = 0;

    for (;;) {
        const int entryId = buf.readUnsignedByte();
        if (entryId == 255) break;
        const std::int32_t serializer = buf.readVarInt();
        // ItemEntity.STACK is tracked data id 7 with the ITEM_STACK serializer.
        if (isItem && entryId == 7 && serializer == 6) {
            stack = readJavaItemStack(buf);
            sawItemStack = true;
        } else if (isItemFrame && entryId == 7 && serializer == 6) {
            // ItemFrameEntity.ITEM_STACK (same tracked-data slot as
            // ItemEntity.STACK — both are the first subclass entry).
            stack = readJavaItemStack(buf);
            sawItemStack = true;
        } else if (isItemFrame && entryId == 8 && serializer == 1) {
            // ItemFrameEntity.ROTATION (INTEGER serializer).
            frameRotation = buf.readVarInt();
            sawFrameRotation = true;
        } else {
            skipTrackedDataValue(buf, serializer);
        }
    }

    if (isItemFrame) {
        if (!sawItemStack && !sawFrameRotation) return nullptr;
        auto packet = std::make_unique<packet::s2c::play::ItemFrameUpdateS2CPacket>();
        packet->entityId = entityId;
        // -1 = field absent from this tracker update; the client keeps
        // the previous value (Java only sends dirty entries).
        packet->itemId = sawItemStack ? stack.item : -1;
        packet->count = sawItemStack ? stack.count : 0;
        packet->mapId = sawItemStack ? stack.mapId : -1;
        packet->rotation = sawFrameRotation ? frameRotation : -1;
        return packet;
    }

    if (it == entityStates_.end() || !it->second.isItem || !sawItemStack) {
        return nullptr;
    }
    auto& state = it->second;
    state.itemStackPending = false;
    state.itemId = stack.item;
    state.count = stack.count;
    if (stack.isEmpty()) return nullptr;

    auto packet = std::make_unique<packet::s2c::play::DroppedItemSpawnS2CPacket>();
    packet->entityId = entityId;
    packet->itemId = stack.item;
    packet->count = stack.count;
    packet->x = state.x;
    packet->y = state.y;
    packet->z = state.z;
    packet->dimension = state.dimension;
    return packet;
}

std::unique_ptr<Packet> JavaClientTranslator::decodeEntityMovePacket(
    std::int32_t packetId, PacketByteBuf& buf) {
    const int entityId = buf.readVarInt();
    auto it = entityStates_.find(entityId);

    if (packetId == 0x56) { // EntityPosition: absolute position/rotation.
        RemoteEntityState state = it != entityStates_.end() ? it->second : RemoteEntityState{};
        state.x = buf.readDouble();
        state.y = buf.readDouble();
        state.z = buf.readDouble();
        const std::int8_t yaw = buf.readByte();
        const std::int8_t pitch = buf.readByte();
        state.yaw = javaAngleToDegrees(yaw);
        state.pitch = javaAngleToDegrees(pitch);
        state.onGround = buf.readBoolean();
        state.dimension = currentDimension_;
        entityStates_[entityId] = state;
        it = entityStates_.find(entityId);
    } else {
        if (it == entityStates_.end()) {
            // Keep the buffer consumed even when the entity was not spawned
            // through this translator (unsupported type or pre-tracker move).
            if (packetId == 0x28) {
                buf.readShort(); buf.readShort(); buf.readShort(); buf.readBoolean();
            } else if (packetId == 0x29) {
                buf.readShort(); buf.readShort(); buf.readShort();
                buf.readByte(); buf.readByte(); buf.readBoolean();
            } else if (packetId == 0x2A) {
                buf.readByte(); buf.readByte(); buf.readBoolean();
            } else {
                return nullptr;
            }
            return nullptr;
        }

        auto& state = it->second;
        switch (packetId) {
            case 0x28: { // MoveRelative
                const std::int16_t dx = buf.readShort();
                const std::int16_t dy = buf.readShort();
                const std::int16_t dz = buf.readShort();
                state.onGround = buf.readBoolean();
                state.x += static_cast<double>(dx) / 4096.0;
                state.y += static_cast<double>(dy) / 4096.0;
                state.z += static_cast<double>(dz) / 4096.0;
                break;
            }
            case 0x29: { // RotateAndMoveRelative
                const std::int16_t dx = buf.readShort();
                const std::int16_t dy = buf.readShort();
                const std::int16_t dz = buf.readShort();
                const std::int8_t yaw = buf.readByte();
                const std::int8_t pitch = buf.readByte();
                state.onGround = buf.readBoolean();
                state.x += static_cast<double>(dx) / 4096.0;
                state.y += static_cast<double>(dy) / 4096.0;
                state.z += static_cast<double>(dz) / 4096.0;
                state.yaw = javaAngleToDegrees(yaw);
                state.pitch = javaAngleToDegrees(pitch);
                break;
            }
            case 0x2A: { // Rotate
                const std::int8_t yaw = buf.readByte();
                const std::int8_t pitch = buf.readByte();
                state.onGround = buf.readBoolean();
                state.yaw = javaAngleToDegrees(yaw);
                state.pitch = javaAngleToDegrees(pitch);
                break;
            }
            default:
                return nullptr;
        }
    }

    const auto& state = it->second;
    if (state.isItem) {
        if (state.itemId <= 0 || state.count <= 0) return nullptr;
        auto packet = std::make_unique<packet::s2c::play::DroppedItemSpawnS2CPacket>();
        packet->entityId = entityId;
        packet->itemId = state.itemId;
        packet->count = state.count;
        packet->x = state.x;
        packet->y = state.y;
        packet->z = state.z;
        packet->dimension = state.dimension;
        return packet;
    }

    auto packet = std::make_unique<packet::s2c::play::EntityPositionS2CPacket>();
    packet->id = entityId;
    packet->x = state.x;
    packet->y = state.y;
    packet->z = state.z;
    packet->yaw = state.yaw;
    packet->pitch = state.pitch;
    packet->onGround = state.onGround;
    return packet;
}

std::unique_ptr<Packet> JavaClientTranslator::decodePlayPacket(std::int32_t packetId, PacketByteBuf& buf) {
    switch (packetId) {
        case 0x00: { // Entity Spawn (non-living entities)
            auto packet = std::make_unique<packet::s2c::play::EntitySpawnS2CPacket>();
            packet->id = buf.readVarInt();
            buf.readLong(); // uuid most/least significant bits are not modeled
            buf.readLong();
            const std::uint32_t javaType = static_cast<std::uint32_t>(buf.readVarInt());
            const int localType = javaEntityTypeToLocal(javaType);
            if (localType < 0) return nullptr;
            const double x = buf.readDouble();
            const double y = buf.readDouble();
            const double z = buf.readDouble();
            const std::int8_t pitch = buf.readByte();
            const std::int8_t yaw = buf.readByte();
            buf.readInt();    // entity object data
            buf.readShort();  // velocity x/y/z are not modeled client-side
            buf.readShort();
            buf.readShort();

            const bool isItem = network::java::javaEntityName(javaType) == "minecraft:item";
            const bool isItemFrame = network::java::javaEntityName(javaType) == "minecraft:item_frame";
            RemoteEntityState state;
            state.x = x;
            state.y = y;
            state.z = z;
            state.yaw = javaAngleToDegrees(yaw);
            state.pitch = javaAngleToDegrees(pitch);
            state.dimension = currentDimension_;
            state.isItem = isItem;
            state.isItemFrame = isItemFrame;
            state.itemStackPending = isItem;
            entityStates_[packet->id] = state;
            if (isItem) return nullptr; // stack arrives in EntityTrackerUpdate

            packet->entityData = localType;
            packet->x = x;
            packet->y = y;
            packet->z = z;
            packet->pitch = pitch;
            packet->yaw = yaw;
            packet->dimension = currentDimension_;
            return packet;
        }
        case 0x05: { // Player Spawn
            auto packet = std::make_unique<packet::s2c::play::RemotePlayerSpawnS2CPacket>();
            packet->entityId = buf.readVarInt();
            packet->uuidHex = buf.readUuidHex();
            packet->x = buf.readDouble();
            packet->y = buf.readDouble();
            packet->z = buf.readDouble();
            packet->yaw = javaAngleToDegrees(buf.readByte());
            packet->pitch = javaAngleToDegrees(buf.readByte());
            skipTrackedData(buf); // entity metadata (skin parts etc.)
            packet->dimension = currentDimension_;

            RemoteEntityState state;
            state.x = packet->x;
            state.y = packet->y;
            state.z = packet->z;
            state.yaw = packet->yaw;
            state.pitch = packet->pitch;
            state.dimension = currentDimension_;
            state.isPlayer = true;
            entityStates_[packet->entityId] = state;
            return packet;
        }
        case 0x07: { // Statistics (reply to ClientStatus REQUEST_STATS)
            // Java StatisticsS2CPacket: VarInt count, then per entry
            // VarInt statTypeId, VarInt registryValueId, VarInt count.
            // StatType registry order = Stats.java declaration order:
            // 0 mined(block), 1 crafted/2 used/3 broken/4 picked_up/5 dropped
            // (item), 6 killed/7 killed_by(entity), 8 custom.
            auto packet = std::make_unique<packet::s2c::play::StatisticsS2CPacket>();
            const int count = buf.readVarInt();
            for (int i = 0; i < count; ++i) {
                const int typeId = buf.readVarInt();
                const int valueId = buf.readVarInt();
                const int statValue = buf.readVarInt();
                std::string type;
                std::string statKey;
                switch (typeId) {
                    case 0:
                        type = "mined";
                        statKey = std::string(java::javaBlockName(
                            static_cast<std::uint32_t>(valueId)));
                        break;
                    case 1: case 2: case 3: case 4: case 5: {
                        static const char* kItemTypes[] = {
                            "crafted", "used", "broken", "picked_up", "dropped"};
                        type = kItemTypes[typeId - 1];
                        statKey = std::string(java::javaItemName(
                            static_cast<std::uint32_t>(valueId)));
                        break;
                    }
                    case 6: case 7:
                        type = typeId == 6 ? "killed" : "killed_by";
                        statKey = std::string(java::javaEntityName(
                            static_cast<std::uint32_t>(valueId)));
                        break;
                    case 8: {
                        type = "custom";
                        const auto& customs = stat::customStats();
                        if (valueId < 0 ||
                            static_cast<std::size_t>(valueId) >= customs.size())
                            continue;
                        statKey = customs[static_cast<std::size_t>(valueId)].id;
                        break;
                    }
                    default:
                        continue;
                }
                if (statKey.empty() || statKey == "minecraft:air") continue;
                packet->entries.push_back({std::move(type), std::move(statKey), statValue});
            }
            return packet;
        }
        case 0x03: { // Mob Spawn
            auto packet = std::make_unique<packet::s2c::play::EntitySpawnS2CPacket>();
            packet->id = buf.readVarInt();
            buf.readLong();
            buf.readLong();
            const std::uint32_t javaType = static_cast<std::uint32_t>(buf.readVarInt());
            const int localType = javaEntityTypeToLocal(javaType);
            if (localType < 0) return nullptr;
            const double x = buf.readDouble();
            const double y = buf.readDouble();
            const double z = buf.readDouble();
            const std::int8_t yaw = buf.readByte();
            const std::int8_t pitch = buf.readByte();
            buf.readByte();   // head yaw
            buf.readShort();  // velocity
            buf.readShort();
            buf.readShort();
            skipTrackedData(buf);

            RemoteEntityState state;
            state.x = x;
            state.y = y;
            state.z = z;
            state.yaw = javaAngleToDegrees(yaw);
            state.pitch = javaAngleToDegrees(pitch);
            state.dimension = currentDimension_;
            entityStates_[packet->id] = state;

            packet->entityData = localType;
            packet->x = x;
            packet->y = y;
            packet->z = z;
            packet->yaw = yaw;
            packet->pitch = pitch;
            packet->dimension = currentDimension_;
            return packet;
        }
        case 0x28: // Entity MoveRelative
        case 0x29: // Entity RotateAndMoveRelative
        case 0x2A: // Entity Rotate
        case 0x56: // EntityPosition
            return decodeEntityMovePacket(packetId, buf);
        case 0x43: // EntityTrackerUpdate
            return decodeEntityTrackerUpdate(buf);
        case 0x25: { // Game Join
            auto packet = std::make_unique<packet::s2c::play::GameJoinS2CPacket>();
            packet->entityId = buf.readInt();
            const std::uint32_t modeByte = buf.readUnsignedByte();
            packet->gameMode = static_cast<std::int32_t>(modeByte & 0x07);
            const std::int32_t dimensionRaw = buf.readInt();
            setDimensionFromJavaRawId(dimensionRaw);
            packet->dimensionType = world::dimensionName(static_cast<world::Dimension>(currentDimension_));
            packet->dimension = currentDimension_;
            packet->maxPlayers = static_cast<std::int8_t>(buf.readUnsignedByte());
            packet->levelType = buf.readString(16);
            packet->viewDistance = buf.readVarInt();
            packet->reducedDebugInfo = buf.readBoolean();
            packet->enableRespawnScreen = true;
            packet->worldSeed = 0;
            packet->spawnX = 0.0;
            packet->spawnY = 80.0;
            packet->spawnZ = 0.0;
            packet->levelName.clear();
            return packet;
        }
        case 0x35: { // Player Position and Look
            auto packet = std::make_unique<packet::s2c::play::PlayerPositionLookS2CPacket>();
            packet->x = buf.readDouble();
            packet->y = buf.readDouble();
            packet->z = buf.readDouble();
            packet->yaw = buf.readFloat();
            packet->pitch = buf.readFloat();
            packet->flags = buf.readUnsignedByte();
            packet->teleportId = buf.readVarInt();
            return packet;
        }
        case 0x20: { // Keep Alive
            auto packet = std::make_unique<packet::s2c::play::KeepAliveS2CPacket>();
            packet->id = buf.readLong();
            return packet;
        }
        case 0x0E: { // Chat Message
            auto packet = std::make_unique<packet::s2c::play::ChatMessageS2CPacket>();
            const std::string raw = buf.readString(262144);
            JsonValue component;
            if (parseJsonComponent(raw, component)) {
                packet->message = renderTextComponent(component, "");
                packet->componentJson = raw;
            } else {
                packet->message = raw;
            }
            packet->type = static_cast<std::int32_t>(buf.readByte());
            return packet;
        }
        case 0x10: { // Command Suggestions
            auto packet = std::make_unique<packet::s2c::play::CommandSuggestionsS2CPacket>();
            packet->read(buf);
            return packet;
        }
        case 0x3F: { // Held Item Change (server-authoritative hotbar slot)
            auto packet = std::make_unique<packet::s2c::play::HeldItemChangeS2CPacket>();
            packet->read(buf);
            return packet;
        }
        case 0x33: { // Player List (names, game modes, skin textures)
            auto packet = std::make_unique<packet::s2c::play::PlayerListS2CPacket>();
            packet->read(buf);
            return packet;
        }
        case 0x1C: { // Explosion (knockback velocity for the local player)
            auto packet = std::make_unique<packet::s2c::play::ExplosionS2CPacket>();
            packet->read(buf);
            return packet;
        }
        case 0x1D: { // Unload Chunk
            auto packet = std::make_unique<packet::s2c::play::UnloadChunkS2CPacket>();
            packet->chunkX = buf.readInt();
            packet->chunkZ = buf.readInt();
            return packet;
        }
        case 0x1A: { // Disconnect
            auto packet = std::make_unique<packet::DisconnectS2CPacket>();
            packet->reason = stripJsonText(buf.readString(262144));
            return packet;
        }
        case 0x1E: { // Game State Change
            auto packet = std::make_unique<packet::s2c::play::GameStateChangeS2CPacket>();
            packet->reason = buf.readUnsignedByte();
            packet->value = buf.readFloat();
            return packet;
        }
        case 0x11: // Declare Commands (command tree for local suggestions)
            return decodeCommandTree(buf);
        case 0x2E: { // Open Container -> chest-style GUI
            auto packet = std::make_unique<packet::s2c::play::OpenChestS2CPacket>();
            packet->syncId = buf.readVarInt();
            const int containerType = buf.readVarInt();
            packet->containerType = containerType;
            packet->containerSlots = javaContainerSlotCount(containerType);
            if (packet->containerSlots <= 0 || packet->containerSlots > 54) {
                packet->containerSlots = 27;
            }
            packet->title = stripJsonText(buf.readString(262144));
            return packet;
        }
        case 0x13: { // Close Container
            auto packet = std::make_unique<packet::s2c::play::CloseContainerS2CPacket>();
            packet->syncId = buf.readUnsignedByte();
            return packet;
        }
        case 0x12: { // Confirm Gui Action -> must be echoed to unlock input
            auto packet = std::make_unique<packet::s2c::play::ConfirmGuiActionS2CPacket>();
            packet->syncId = buf.readUnsignedByte();
            packet->actionId = buf.readShort();
            packet->accepted = buf.readBoolean();
            return packet;
        }
        case 0x15: { // Container Property Update (furnace progress etc.)
            auto packet = std::make_unique<packet::s2c::play::ContainerPropertyUpdateS2CPacket>();
            packet->syncId = buf.readUnsignedByte();
            packet->propertyId = buf.readShort();
            packet->value = buf.readShort();
            return packet;
        }
        case 0x14: { // Inventory
            const int syncId = buf.readUnsignedByte();
            const int count = buf.readShort();
            if (count < 0 || count > 512) throw std::runtime_error("Inventory too large");
            std::vector<std::pair<int, inventory::ItemStack>> slots;
            slots.reserve(static_cast<std::size_t>(count));
            for (int i = 0; i < count; ++i) {
                inventory::ItemStack stack = readJavaItemStack(buf);
                if (syncId == 0) {
                    const int internalSlot = java::javaPlayerSlotToInternal(i);
                    if (internalSlot >= 0) slots.emplace_back(internalSlot, stack);
                } else {
                    // Container window: slot index is the raw window index,
                    // which matches the chest screen's window layout.
                    slots.emplace_back(i, stack);
                }
            }
            auto packet = std::make_unique<packet::s2c::play::InventoryS2CPacket>();
            packet->syncId = syncId;
            packet->slots = std::move(slots);
            return packet;
        }
        case 0x16: { // Container Slot Update
            const int syncId = buf.readByte();
            const int javaSlot = buf.readShort();
            inventory::ItemStack stack = readJavaItemStack(buf);
            if (syncId != 0) {
                auto packet = std::make_unique<packet::s2c::play::ContainerSlotUpdateS2CPacket>();
                packet->syncId = syncId;
                packet->slot = javaSlot;
                packet->stack = stack;
                return packet;
            }
            const int internalSlot = java::javaPlayerSlotToInternal(javaSlot);
            if (internalSlot < 0) return nullptr;
            auto packet = std::make_unique<packet::s2c::play::ContainerSlotUpdateS2CPacket>();
            packet->syncId = 0;
            packet->slot = internalSlot;
            packet->stack = stack;
            return packet;
        }
        case 0x1B: { // Entity Status (hurt flash, death, etc.)
            auto packet = std::make_unique<packet::s2c::play::EntityStatusS2CPacket>();
            packet->read(buf);
            return packet;
        }
        case 0x3B: { // Entity Set Head Yaw
            auto packet = std::make_unique<packet::s2c::play::EntitySetHeadYawS2CPacket>();
            packet->read(buf);
            return packet;
        }
        case 0x45: { // Entity Velocity Update
            auto packet = std::make_unique<packet::s2c::play::EntityVelocityS2CPacket>();
            packet->read(buf);
            return packet;
        }
        case 0x37: { // Entities Destroy
            auto packet = std::make_unique<packet::s2c::play::EntitiesDestroyS2CPacket>();
            const int count = buf.readVarInt();
            if (count < 0 || count > 4096) throw std::runtime_error("Entities destroy too large");
            packet->entityIds.reserve(static_cast<std::size_t>(count));
            for (int i = 0; i < count; ++i) {
                const int entityId = buf.readVarInt();
                packet->entityIds.push_back(entityId);
                entityStates_.erase(entityId);
            }
            return packet;
        }
        case 0x21: // Chunk Data
            return decodeChunkData(buf, currentDimension_, chunkBlocks_);
        case 0x0B: { // Block Update
            auto packet = std::make_unique<packet::s2c::play::BlockUpdateS2CPacket>();
            const Math::BlockPos pos = Math::BlockPos::fromLong(buf.readLong());
            packet->blockX = pos.getX();
            packet->blockY = pos.getY();
            packet->blockZ = pos.getZ();
            packet->blockState = static_cast<int>(javaStateToBlockId(static_cast<std::uint32_t>(buf.readVarInt())));
            packet->dimension = currentDimension_;
            return packet;
        }
        case 0x46: { // Entity Equipment Update
            auto packet = std::make_unique<packet::s2c::play::EntityEquipmentS2CPacket>();
            packet->entityId = buf.readVarInt();
            packet->slot = buf.readVarInt(); // EquipmentSlot ordinal
            int tint = -1;
            packet->stack = readJavaItemStack(buf, &tint);
            packet->tintColor = tint;
            return packet;
        }
        case 0x47: { // Experience Bar Update
            auto packet = std::make_unique<packet::s2c::play::ExperienceBarUpdateS2CPacket>();
            packet->barProgress = buf.readFloat();
            packet->totalExperience = buf.readVarInt();
            packet->experienceLevel = buf.readVarInt();
            return packet;
        }
        case 0x48: { // Health Update
            auto packet = std::make_unique<packet::s2c::play::HealthUpdateS2CPacket>();
            packet->health = buf.readFloat();
            packet->food = buf.readVarInt();
            packet->saturation = buf.readFloat();
            packet->air = 300;
            return packet;
        }
        case 0x42: { // Display Scoreboard
            auto packet = std::make_unique<packet::s2c::play::ScoreboardDisplayS2CPacket>();
            packet->position = buf.readUnsignedByte();
            packet->objectiveName = buf.readString(16);
            return packet;
        }
        case 0x49: { // Scoreboard Objective
            auto packet = std::make_unique<packet::s2c::play::ScoreboardObjectiveS2CPacket>();
            packet->name = buf.readString(16);
            packet->action = buf.readUnsignedByte();
            if (packet->action != packet::s2c::play::ScoreboardObjectiveS2CPacket::ACTION_REMOVE) {
                packet->displayTextJson = buf.readString(262144);
                packet->type = buf.readVarInt();
            }
            return packet;
        }
        case 0x4B: { // Teams
            auto packet = std::make_unique<packet::s2c::play::TeamsS2CPacket>();
            packet->teamName = buf.readString(16);
            packet->action = buf.readUnsignedByte();
            if (packet->action == packet::s2c::play::TeamsS2CPacket::ACTION_CREATE ||
                packet->action == packet::s2c::play::TeamsS2CPacket::ACTION_UPDATE) {
                // 1.14.4 order: displayName, flags, visibility, collisionRule,
                // color, prefix, suffix. Text components are JSON strings.
                packet->displayNameJson = buf.readString(262144);
                packet->flags = buf.readUnsignedByte();
                const std::string visibility = buf.readString(40);
                packet->nameTagVisibility = visibility == "hideForOtherTeams" ? 1
                    : visibility == "hideForOwnTeam" ? 2
                    : visibility == "never" ? 3 : 0;
                const std::string collision = buf.readString(40);
                packet->collisionRule = collision == "pushOtherTeams" ? 1
                    : collision == "pushOwnTeam" ? 2
                    : collision == "never" ? 3 : 0;
                packet->color = buf.readVarInt();
                packet->prefixJson = buf.readString(262144);
                packet->suffixJson = buf.readString(262144);
            }
            if (packet->action == packet::s2c::play::TeamsS2CPacket::ACTION_CREATE ||
                packet->action == packet::s2c::play::TeamsS2CPacket::ACTION_ADD_MEMBERS ||
                packet->action == packet::s2c::play::TeamsS2CPacket::ACTION_REMOVE_MEMBERS) {
                const std::int32_t count = buf.readVarInt();
                packet->players.reserve(static_cast<std::size_t>(count));
                for (std::int32_t i = 0; i < count; ++i)
                    packet->players.push_back(buf.readString(40));
            }
            return packet;
        }
        case 0x4C: { // Update Score
            auto packet = std::make_unique<packet::s2c::play::ScoreboardScoreS2CPacket>();
            packet->entityName = buf.readString(40);
            packet->action = buf.readUnsignedByte();
            packet->objectiveName = buf.readString(16);
            if (packet->action != packet::s2c::play::ScoreboardScoreS2CPacket::ACTION_REMOVE) {
                packet->value = buf.readVarInt();
                packet->hasValue = true;
            }
            return packet;
        }
        case 0x4E: { // World Time Update
            auto packet = std::make_unique<packet::s2c::play::WorldTimeUpdateS2CPacket>();
            packet->time = buf.readLong();
            packet->timeOfDay = buf.readLong();
            return packet;
        }
        case 0x57: { // Update Advancements
            auto packet = std::make_unique<packet::s2c::play::AdvancementsS2CPacket>();
            packet->clearCurrent = buf.readBoolean();
            const std::int32_t addCount = buf.readVarInt();
            packet->toAdd.reserve(static_cast<std::size_t>(addCount));
            for (std::int32_t i = 0; i < addCount; ++i) {
                const std::string id = buf.readString(32767);
                packet::s2c::play::AdvancementDefinition def;
                if (buf.readBoolean()) def.parentId = buf.readString(32767);
                def.hasDisplay = buf.readBoolean();
                if (def.hasDisplay) {
                    auto& display = def.display;
                    display.titleJson = buf.readString(262144);
                    display.descriptionJson = buf.readString(262144);
                    display.icon = readJavaItemStack(buf);
                    display.frame = buf.readVarInt();
                    const std::int32_t flags = buf.readInt();
                    display.hasBackground = (flags & 1) != 0;
                    display.showToast = (flags & 2) != 0;
                    display.hidden = (flags & 4) != 0;
                    if (display.hasBackground)
                        display.background = buf.readString(32767);
                    display.x = buf.readFloat();
                    display.y = buf.readFloat();
                }
                const std::int32_t criteriaCount = buf.readVarInt();
                def.criteria.reserve(static_cast<std::size_t>(criteriaCount));
                for (std::int32_t j = 0; j < criteriaCount; ++j)
                    def.criteria.push_back(buf.readString(32767));
                const std::int32_t requirementCount = buf.readVarInt();
                def.requirements.reserve(static_cast<std::size_t>(requirementCount));
                for (std::int32_t j = 0; j < requirementCount; ++j) {
                    const std::int32_t rowSize = buf.readVarInt();
                    std::vector<std::string> row;
                    row.reserve(static_cast<std::size_t>(rowSize));
                    for (std::int32_t k = 0; k < rowSize; ++k)
                        row.push_back(buf.readString(32767));
                    def.requirements.push_back(std::move(row));
                }
                packet->toAdd.emplace_back(std::move(id), std::move(def));
            }
            const std::int32_t removeCount = buf.readVarInt();
            packet->toRemove.reserve(static_cast<std::size_t>(removeCount));
            for (std::int32_t i = 0; i < removeCount; ++i)
                packet->toRemove.push_back(buf.readString(32767));
            const std::int32_t progressCount = buf.readVarInt();
            packet->progress.reserve(static_cast<std::size_t>(progressCount));
            for (std::int32_t i = 0; i < progressCount; ++i) {
                const std::string id = buf.readString(32767);
                const std::int32_t criterionCount = buf.readVarInt();
                std::vector<std::pair<std::string, packet::s2c::play::AdvancementCriterionProgress>> entries;
                entries.reserve(static_cast<std::size_t>(criterionCount));
                for (std::int32_t j = 0; j < criterionCount; ++j) {
                    const std::string criterion = buf.readString(32767);
                    packet::s2c::play::AdvancementCriterionProgress criterionProgress;
                    criterionProgress.obtained = buf.readBoolean();
                    if (criterionProgress.obtained)
                        criterionProgress.obtainedAt = buf.readLong();
                    entries.emplace_back(std::move(criterion), criterionProgress);
                }
                packet->progress.emplace_back(std::move(id), std::move(entries));
            }
            return packet;
        }
        case 0x3C: { // Select Advancement Tab
            auto packet = std::make_unique<packet::s2c::play::SelectAdvancementTabS2CPacket>();
            packet->hasTab = buf.readBoolean();
            if (packet->hasTab) packet->tabId = buf.readString(32767);
            return packet;
        }
        case 0x26: { // Map Update
            auto packet = std::make_unique<packet::s2c::play::MapUpdateS2CPacket>();
            packet->read(buf);
            return packet;
        }
        case 0x39: { // Resource Pack Send
            auto packet = std::make_unique<packet::s2c::play::ResourcePackSendS2CPacket>();
            packet->url = buf.readString(32767);
            packet->hash = buf.readString(40);
            return packet;
        }
        case 0x3A: { // Player Respawn -> dimension change (+ game mode)
            const std::int32_t dimensionRaw = buf.readInt();
            setDimensionFromJavaRawId(dimensionRaw);
            const std::uint32_t gameModeByte = buf.readUnsignedByte();
            buf.readString(16);     // level type
            auto packet = std::make_unique<packet::s2c::play::DimensionChangeS2CPacket>();
            packet->dimension = world::dimensionName(static_cast<world::Dimension>(currentDimension_));
            packet->gameMode = static_cast<std::int32_t>(gameModeByte & 0x07);
            return packet;
        }
        default:
            util::Logger::debug("Net", "Unhandled Java play packet id=" +
                packetIdString(packetId) + " remaining=" +
                std::to_string(buf.readableBytes()));
            return nullptr;
    }
}

void JavaClientTranslator::setDimensionFromJavaRawId(std::int32_t rawId) {
    // Java DimensionType raw ids: 0=overworld, -1=nether, 1=end.
    int next = 0;
    if (rawId == -1) next = 1;
    else if (rawId == 1) next = 2;
    if (next != currentDimension_) {
        currentDimension_ = next;
        chunkBlocks_.clear();
        entityStates_.clear();
    }
}

std::vector<std::uint8_t> JavaClientTranslator::encodeServerboundPacket(const Packet& packet) {
    PacketByteBuf body;

    if (const auto* chat =
            dynamic_cast<const packet::c2s::play::ChatMessageC2SPacket*>(&packet)) {
        body.writeVarInt(chat->getId());
        body.writeString(truncateUtf8ToUtf16Length(chat->chatMessage, 256));
    } else if (const auto* settings =
                   dynamic_cast<const packet::c2s::play::ClientSettingsC2SPacket*>(&packet)) {
        body.writeVarInt(settings->getId());
        body.writeString(settings->language);
        body.writeByte(settings->viewDistance);
        body.writeVarInt(settings->chatVisibility);
        body.writeBoolean(settings->chatColors);
        body.writeUnsignedByte(settings->playerModelBitMask);
        body.writeVarInt(settings->mainArm);
    } else if (const auto* interactEntity =
            dynamic_cast<const packet::c2s::play::PlayerInteractEntityC2SPacket*>(&packet)) {
        body.writeVarInt(interactEntity->getId());
        body.writeVarInt(interactEntity->entityId);
        body.writeVarInt(static_cast<std::int32_t>(interactEntity->type));
        using InteractionType = packet::c2s::play::PlayerInteractEntityC2SPacket::InteractionType;
        if (interactEntity->type == InteractionType::INTERACT_AT) {
            body.writeFloat(interactEntity->hitPosX);
            body.writeFloat(interactEntity->hitPosY);
            body.writeFloat(interactEntity->hitPosZ);
        }
        if (interactEntity->type == InteractionType::INTERACT ||
            interactEntity->type == InteractionType::INTERACT_AT) {
            body.writeVarInt(interactEntity->hand);
        }
    } else if (const auto* clientCommand =
                   dynamic_cast<const packet::c2s::play::ClientCommandC2SPacket*>(&packet)) {
        using Mode = packet::c2s::play::ClientCommandC2SPacket::Mode;
        if (clientCommand->mode == Mode::PERFORM_RESPAWN ||
            clientCommand->mode == Mode::REQUEST_STATS) {
            // Java ClientStatusC2SPacket (id 0x04): mode PERFORM_RESPAWN = 0,
            // REQUEST_STATS = 1. ClientCommand has neither mode.
            body.writeVarInt(0x04);
            body.writeVarInt(clientCommand->mode == Mode::REQUEST_STATS ? 1 : 0);
        } else {
            if (static_cast<std::int32_t>(clientCommand->mode) >
                static_cast<std::int32_t>(Mode::START_FALL_FLYING)) {
                return {};
            }
            body.writeVarInt(clientCommand->getId());
            body.writeVarInt(clientCommand->entityId);
            body.writeVarInt(static_cast<std::int32_t>(clientCommand->mode));
            body.writeVarInt(clientCommand->mountJumpHeight);
        }
    } else if (const auto* completions =
                   dynamic_cast<const packet::c2s::play::RequestCommandCompletionsC2SPacket*>(&packet)) {
        body.writeVarInt(0x06); // RequestCommandCompletions
        body.writeVarInt(completions->completionId);
        body.writeString(completions->partialCommand, 32500);
    } else if (const auto* click =
                   dynamic_cast<const packet::c2s::play::ClickWindowC2SPacket*>(&packet)) {
        body.writeVarInt(0x09); // ClickWindow
        body.writeByte(static_cast<std::int8_t>(click->syncId));
        body.writeShort(static_cast<std::int16_t>(click->slot));
        body.writeByte(static_cast<std::int8_t>(click->button));
        body.writeShort(click->transactionId);
        body.writeVarInt(static_cast<std::int32_t>(click->actionType));
        writeJavaItemStack(body, click->stack);
    } else if (dynamic_cast<const packet::c2s::play::CloseContainerC2SPacket*>(&packet)) {
        body.writeVarInt(0x0A); // GuiClose (window id ignored by the server)
        body.writeByte(0);
    } else if (const auto* confirm =
                   dynamic_cast<const packet::c2s::play::ConfirmGuiActionC2SPacket*>(&packet)) {
        body.writeVarInt(0x07); // ConfirmGuiAction
        body.writeByte(static_cast<std::int8_t>(confirm->windowId));
        body.writeShort(confirm->actionId);
        body.writeByte(static_cast<std::int8_t>(confirm->accepted ? 1 : 0));
    } else if (const auto* setSlot =
                   dynamic_cast<const packet::c2s::play::SetInventorySlotC2SPacket*>(&packet)) {
        const int javaSlot = java::internalPlayerSlotToJava(setSlot->slot);
        if (javaSlot < 0) return {};
        body.writeVarInt(0x26); // CreativeInventoryAction
        body.writeShort(static_cast<std::int16_t>(javaSlot));
        writeJavaItemStack(body, setSlot->stack);
    } else {
        // Java 1.14.4 play state has serverbound ids 0x00-0x2D. Private
        // JavaStone packet ids (>= 0x7C) must never be sent to a Java server.
        if (packet.getId() < 0 || packet.getId() > 0x2D) return {};
        body.writeVarInt(packet.getId());
        packet.write(body);
    }

    const std::vector<std::uint8_t>& bodyData = body.getData();
    std::vector<std::uint8_t> frameBody;
    if (compressionThreshold_ >= 0 && bodyData.size() >= static_cast<std::size_t>(compressionThreshold_)) {
        const std::vector<std::uint8_t> compressed = deflatePacket(bodyData);
        if (compressed.empty()) return {};
        PacketByteBuf prefix;
        prefix.writeVarInt(static_cast<std::int32_t>(bodyData.size()));
        frameBody = prefix.getData();
        frameBody.insert(frameBody.end(), compressed.begin(), compressed.end());
    } else if (compressionThreshold_ >= 0) {
        PacketByteBuf prefix;
        prefix.writeVarInt(0);
        frameBody = prefix.getData();
        frameBody.insert(frameBody.end(), bodyData.begin(), bodyData.end());
    } else {
        frameBody = bodyData;
    }

    PacketByteBuf frame;
    frame.writeVarInt(static_cast<std::int32_t>(frameBody.size()));
    frame.writeBytes(frameBody.data(), frameBody.size());
    return frame.getData();
}

} // namespace network
