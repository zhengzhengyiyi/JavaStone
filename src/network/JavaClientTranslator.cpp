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
#include "network/packet/BookUpdateC2SPacket.h"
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
#include "network/packet/CooldownUpdateS2CPacket.h"
#include "network/packet/PlayerAbilitiesS2CPacket.h"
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
#include "network/packet/HandSwingC2SPacket.h"
#include "network/packet/InventoryS2CPacket.h"
#include "network/packet/KeepAliveS2CPacket.h"
#include "network/packet/LoginSuccessS2CPacket.h"
#include "network/packet/LoginHelloC2SPacket.h"
#include "network/packet/LoginQueryResponseC2SPacket.h"
#include "network/packet/UpdatePlayerAbilitiesC2SPacket.h"
#include "network/packet/UpdateSelectedSlotC2SPacket.h"
#include "network/packet/PlayerInteractEntityC2SPacket.h"
#include "network/packet/PlayerInteractItemC2SPacket.h"
#include "network/packet/PlayerInteractBlockC2CPacket.h"
#include "network/packet/PlayerPositionLookS2CPacket.h"
#include "network/packet/PlayerMoveC2SPacket.h"
#include "network/packet/AdvancementTabC2SPacket.h"
#include "network/packet/OpenChestS2CPacket.h"
#include "network/packet/PlayerListS2CPacket.h"
#include "network/packet/RequestCommandCompletionsC2SPacket.h"
#include "network/packet/EntitySetHeadYawS2CPacket.h"
#include "network/packet/EntityStatusS2CPacket.h"
#include "network/packet/BossBarS2CPacket.h"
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
#include "network/packet/ExperienceOrbSpawnS2CPacket.h"
#include "network/packet/WorldTimeUpdateS2CPacket.h"
#include "network/packet/s2c/play/ParticleS2CPacket.h"
#include "network/packet/s2c/play/WorldEventS2CPacket.h"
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

// NBT strings are modified UTF-8 (DataOutput modified UTF-8): U+0000 is
// encoded as C0 80 and supplementary code points as UTF-16 surrogate
// pairs. Decode to regular UTF-8 for internal storage so writeNbtUtf can
// re-encode losslessly.
std::string readNbtUtf(PacketByteBuf& buf) {
    const std::uint32_t length = buf.readUnsignedShort();
    if (length > buf.readableBytes()) throw std::runtime_error("NBT string past end");
    const auto& data = buf.getData();
    const char* p = reinterpret_cast<const char*>(data.data() + buf.readerIndex());
    buf.readerIndex(buf.readerIndex() + length);

    std::string out;
    out.reserve(length);
    auto appendCodePoint = [&out](std::uint32_t cp) {
        if (cp <= 0x7F) {
            out.push_back(static_cast<char>(cp));
        } else if (cp <= 0x7FF) {
            out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else if (cp <= 0xFFFF) {
            out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
    };
    std::uint32_t pendingHigh = 0;
    auto flushPending = [&]() {
        if (pendingHigh != 0) {
            appendCodePoint(0xFFFD);
            pendingHigh = 0;
        }
    };
    std::uint32_t i = 0;
    while (i < length) {
        const std::uint8_t c = static_cast<std::uint8_t>(p[i]);
        std::uint32_t cp = 0;
        std::uint32_t adv = 1;
        if (c < 0x80) {
            cp = c;
        } else if ((c & 0xE0) == 0xC0 && i + 1 < length) {
            cp = ((c & 0x1F) << 6) |
                 (static_cast<std::uint8_t>(p[i + 1]) & 0x3F);
            adv = 2;
        } else if ((c & 0xF0) == 0xE0 && i + 2 < length) {
            cp = ((c & 0x0F) << 12) |
                 ((static_cast<std::uint8_t>(p[i + 1]) & 0x3F) << 6) |
                 (static_cast<std::uint8_t>(p[i + 2]) & 0x3F);
            adv = 3;
        } else {
            appendCodePoint(0xFFFD);
            ++i;
            continue;
        }
        i += adv;
        if (cp >= 0xD800 && cp <= 0xDBFF) {
            flushPending();
            pendingHigh = cp;
        } else if (cp >= 0xDC00 && cp <= 0xDFFF && pendingHigh != 0) {
            const std::uint32_t full =
                0x10000 + ((pendingHigh - 0xD800) << 10) + (cp - 0xDC00);
            pendingHigh = 0;
            appendCodePoint(full);
        } else {
            flushPending();
            appendCodePoint(cp);
        }
    }
    flushPending();
    return out;
}

std::string renderItemDisplayName(std::string_view nbtName);

// Reads any numeric NBT payload (Byte/Short/Int/Long/Float/Double) as int —
// CompoundTag.getInt accepts every numeric tag type.
int readNbtNumericInt(PacketByteBuf& buf, int type) {
    switch (type) {
        case 1: return buf.readByte();
        case 2: return buf.readShort();
        case 3: return buf.readInt();
        case 4: return static_cast<int>(buf.readLong());
        case 5: return static_cast<int>(buf.readFloat());
        case 6: return static_cast<int>(buf.readDouble());
        default: throw std::runtime_error("NBT bad numeric tag");
    }
}

void parseNbtIntArray(PacketByteBuf& buf, std::vector<int>& out) {
    const std::int32_t n = buf.readInt();
    if (n < 0 || static_cast<std::uint64_t>(n) * 4 > buf.readableBytes())
        throw std::runtime_error("NBT int array too large");
    out.clear();
    out.reserve(static_cast<std::size_t>(n));
    for (std::int32_t i = 0; i < n; ++i) out.push_back(buf.readInt());
}

// "Enchantments"/"StoredEnchantments" ListTag of {id: string, lvl: short}.
void parseEnchantTagList(PacketByteBuf& buf, int depth,
                         std::vector<enchantment::Slot>& out) {
    const int elementType = buf.readUnsignedByte();
    const std::int32_t count = buf.readInt();
    if (elementType == 0) return;
    if (count < 0 || count > 0x10000) throw std::runtime_error("NBT enchant list too large");
    if (elementType != 10) {
        for (std::int32_t i = 0; i < count; ++i)
            skipNbtPayload(buf, elementType, depth + 1);
        return;
    }
    for (std::int32_t i = 0; i < count; ++i) {
        std::string id;
        int level = 0;
        for (;;) {
            if (buf.readableBytes() < 1) throw std::runtime_error("NBT compound truncated");
            const int t = buf.readUnsignedByte();
            if (t == 0) break;
            if (t < 1 || t > 12) throw std::runtime_error("NBT bad tag type");
            const std::string field = readNbtUtf(buf);
            if (field == "id" && t == 8) {
                id = readNbtUtf(buf);
            } else if (field == "lvl" && t >= 1 && t <= 6) {
                level = readNbtNumericInt(buf, t);
            } else {
                skipNbtPayload(buf, t, depth + 1);
            }
        }
        const std::size_t colon = id.rfind(':');
        const std::string bare = colon == std::string::npos ? id : id.substr(colon + 1);
        const int enchId = enchantment::idForName(bare);
        if (enchId >= 0 && enchId < enchantment::COUNT && level > 0)
            out.push_back({enchId, level});
    }
}

// "pages" ListTag of TAG_String.
void parseStringTagList(PacketByteBuf& buf, int depth, std::vector<std::string>& out) {
    const int elementType = buf.readUnsignedByte();
    const std::int32_t count = buf.readInt();
    if (elementType == 0) return;
    if (count < 0 || count > 0x100000) throw std::runtime_error("NBT list too large");
    if (elementType != 8) {
        for (std::int32_t i = 0; i < count; ++i)
            skipNbtPayload(buf, elementType, depth + 1);
        return;
    }
    out.clear();
    out.reserve(static_cast<std::size_t>(count));
    for (std::int32_t i = 0; i < count; ++i) out.push_back(readNbtUtf(buf));
}

// One firework explosion compound ({Type, Colors, FadeColors, Trail, Flicker}).
void parseFireworkExplosionTag(PacketByteBuf& buf, inventory::FireworkExplosion& e, int depth) {
    for (;;) {
        if (buf.readableBytes() < 1) throw std::runtime_error("NBT compound truncated");
        const int t = buf.readUnsignedByte();
        if (t == 0) return;
        if (t < 1 || t > 12) throw std::runtime_error("NBT bad tag type");
        const std::string name = readNbtUtf(buf);
        if (name == "Type" && t == 1) {
            e.type = buf.readByte();
        } else if (name == "Colors" && t == 11) {
            parseNbtIntArray(buf, e.colors);
        } else if (name == "FadeColors" && t == 11) {
            parseNbtIntArray(buf, e.fadeColors);
        } else if (name == "Trail" && t == 1) {
            e.trail = buf.readByte() != 0;
        } else if (name == "Flicker" && t == 1) {
            e.flicker = buf.readByte() != 0;
        } else {
            skipNbtPayload(buf, t, depth + 1);
        }
    }
}

// "Fireworks" compound on firework_rocket: {Flight byte, Explosions list}.
void parseFireworksTag(PacketByteBuf& buf, inventory::ItemStack& stack, int depth) {
    for (;;) {
        if (buf.readableBytes() < 1) throw std::runtime_error("NBT compound truncated");
        const int t = buf.readUnsignedByte();
        if (t == 0) return;
        if (t < 1 || t > 12) throw std::runtime_error("NBT bad tag type");
        const std::string name = readNbtUtf(buf);
        if (name == "Flight" && t == 1) {
            stack.fireworkFlight = buf.readByte();
        } else if (name == "Explosions" && t == 9) {
            const int elementType = buf.readUnsignedByte();
            const std::int32_t count = buf.readInt();
            if (elementType == 0) continue;
            if (count < 0 || count > 0x10000) throw std::runtime_error("NBT list too large");
            if (elementType != 10) {
                for (std::int32_t i = 0; i < count; ++i)
                    skipNbtPayload(buf, elementType, depth + 1);
                continue;
            }
            stack.fireworkExplosions.clear();
            stack.fireworkExplosions.reserve(static_cast<std::size_t>(count));
            for (std::int32_t i = 0; i < count; ++i) {
                inventory::FireworkExplosion e;
                parseFireworkExplosionTag(buf, e, depth + 1);
                e.fade = !e.fadeColors.empty();
                stack.fireworkExplosions.push_back(std::move(e));
            }
        } else {
            skipNbtPayload(buf, t, depth + 1);
        }
    }
}

// "CustomPotionEffects" ListTag of StatusEffectInstance compounds
// ({Id byte, Amplifier byte, Duration int, Ambient byte,
//   ShowParticles byte, ShowIcon byte}).
void parseCustomPotionEffectsTag(PacketByteBuf& buf,
                                 inventory::ItemStack& stack, int depth) {
    const int elementType = buf.readUnsignedByte();
    const std::int32_t count = buf.readInt();
    if (elementType == 0) return;
    if (count < 0 || count > 0x10000) throw std::runtime_error("NBT list too large");
    if (elementType != 10) {
        for (std::int32_t i = 0; i < count; ++i)
            skipNbtPayload(buf, elementType, depth + 1);
        return;
    }
    stack.customPotionEffects.clear();
    stack.customPotionEffects.reserve(static_cast<std::size_t>(count));
    for (std::int32_t i = 0; i < count; ++i) {
        inventory::ItemStack::CustomPotionEffect e;
        for (;;) {
            if (buf.readableBytes() < 1)
                throw std::runtime_error("NBT compound truncated");
            const int t = buf.readUnsignedByte();
            if (t == 0) break;
            if (t < 1 || t > 12) throw std::runtime_error("NBT bad tag type");
            const std::string field = readNbtUtf(buf);
            if (field == "Id" && t == 1) {
                const int id = buf.readByte();
                if (id >= 1 && id <= 32)
                    e.id = static_cast<effect::Id>(id);
            } else if (field == "Amplifier" && t == 1) {
                e.amplifier = buf.readByte();
            } else if (field == "Duration" && t >= 1 && t <= 6) {
                e.durationTicks = readNbtNumericInt(buf, t);
            } else if (field == "ShowParticles" && t == 1) {
                e.showParticles = buf.readByte() != 0;
            } else if (field == "Ambient" && t == 1) {
                buf.readByte();
            } else if (field == "ShowIcon" && t == 1) {
                buf.readByte();
            } else {
                skipNbtPayload(buf, t, depth + 1);
            }
        }
        stack.customPotionEffects.push_back(e);
    }
}

// "display" compound: Name (JSON text component) + leather "color".
void parseDisplayTag(PacketByteBuf& buf, inventory::ItemStack& stack,
                     int* color, int depth) {
    for (;;) {
        if (buf.readableBytes() < 1) throw std::runtime_error("NBT compound truncated");
        const int t = buf.readUnsignedByte();
        if (t == 0) return;
        if (t < 1 || t > 12) throw std::runtime_error("NBT bad tag type");
        const std::string name = readNbtUtf(buf);
        if (name == "Name" && t == 8) {
            const std::string raw = readNbtUtf(buf);
            stack.displayNameJson = raw;
            stack.customName = renderItemDisplayName(raw);
        } else if (name == "color" && t == 3) {
            if (color && *color < 0) *color = buf.readInt();
            else skipBytes(buf, 4);
        } else {
            skipNbtPayload(buf, t, depth + 1);
        }
    }
}

// Parses the root compound tag of a Java ItemStack into the internal
// ItemStack fields. Consumes exactly the tag bytes; a TAG_End first byte
// means "no tag".
void parseJavaItemTag(PacketByteBuf& buf, inventory::ItemStack& stack, int* color) {
    if (buf.readableBytes() < 1) return;
    const std::size_t mark = buf.readerIndex();
    const int type = buf.readUnsignedByte();
    if (type == 0) return;
    if (type != 10) {
        buf.readerIndex(mark);
        skipCompoundTag(buf);
        return;
    }
    (void)readNbtUtf(buf); // root tag name (empty for item NBT)
    for (;;) {
        if (buf.readableBytes() < 1) throw std::runtime_error("NBT compound truncated");
        const int t = buf.readUnsignedByte();
        if (t == 0) return;
        if (t < 1 || t > 12) throw std::runtime_error("NBT bad tag type");
        const std::string name = readNbtUtf(buf);
        if (name == "display" && t == 10) {
            parseDisplayTag(buf, stack, color, 1);
        } else if (name == "Damage" && t == 3) {
            stack.damage = buf.readInt();
        } else if (name == "map" && t == 3) {
            stack.mapId = buf.readInt();
        } else if ((name == "Enchantments" || name == "StoredEnchantments") && t == 9) {
            parseEnchantTagList(buf, 1, name == "Enchantments"
                ? stack.enchantments : stack.storedEnchantments);
        } else if (name == "pages" && t == 9) {
            parseStringTagList(buf, 1, stack.bookPages);
        } else if (name == "title" && t == 8) {
            stack.bookTitle = readNbtUtf(buf);
        } else if (name == "author" && t == 8) {
            stack.bookAuthor = readNbtUtf(buf);
        } else if (name == "generation" && t >= 1 && t <= 6) {
            stack.bookGeneration = readNbtNumericInt(buf, t);
        } else if (name == "Potion" && t == 8) {
            stack.potionType = readNbtUtf(buf);
        } else if (name == "CustomPotionColor" && t >= 1 && t <= 6) {
            stack.customPotionColor = readNbtNumericInt(buf, t);
        } else if (name == "CustomPotionEffects" && t == 9) {
            parseCustomPotionEffectsTag(buf, stack, 1);
        } else if (name == "Fireworks" && t == 10) {
            parseFireworksTag(buf, stack, 1);
        } else if (name == "Explosion" && t == 10) {
            // firework_star carries a single explosion compound at the root.
            inventory::FireworkExplosion e;
            parseFireworkExplosionTag(buf, e, 1);
            e.fade = !e.fadeColors.empty();
            if (stack.fireworkExplosions.empty())
                stack.fireworkExplosions.push_back(std::move(e));
        } else {
            skipNbtPayload(buf, t, 1);
        }
    }
}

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

    const std::int32_t rawItemId = buf.readVarInt();
    if (rawItemId < 0) throw std::runtime_error("Invalid Java item registry id");
    stack.count = static_cast<std::int32_t>(buf.readUnsignedByte());
    if (stack.count < 0 || stack.count > 64)
        throw std::runtime_error("Invalid Java ItemStack count");
    parseJavaItemTag(buf, stack, colorOut);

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

// ---- Java NBT writer (PacketByteBuf.writeCompoundTag / NbtIo.write) ----
// NBT strings are modified UTF-8 (DataOutput.writeUTF): a 2-byte length
// prefix, U+0000 as C0 80 and supplementary code points as surrogate pairs.
void writeNbtUtf(PacketByteBuf& buf, std::string_view value) {
    std::vector<std::uint8_t> out;
    out.reserve(value.size() + 8);
    for (std::size_t i = 0; i < value.size();) {
        const std::uint8_t c = static_cast<std::uint8_t>(value[i]);
        std::uint32_t cp = 0;
        std::size_t len = 1;
        if (c < 0x80) {
            cp = c;
        } else if ((c & 0xE0) == 0xC0 && i + 1 < value.size()) {
            cp = c & 0x1F; len = 2;
        } else if ((c & 0xF0) == 0xE0 && i + 2 < value.size()) {
            cp = c & 0x0F; len = 3;
        } else if ((c & 0xF8) == 0xF0 && i + 3 < value.size()) {
            cp = c & 0x07; len = 4;
        } else {
            cp = 0xFFFD;
        }
        if (len > 1) {
            bool valid = true;
            for (std::size_t k = 1; k < len; ++k) {
                const std::uint8_t cc = static_cast<std::uint8_t>(value[i + k]);
                if ((cc & 0xC0) != 0x80) { valid = false; break; }
                cp = (cp << 6) | (cc & 0x3F);
            }
            if (!valid || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) {
                cp = 0xFFFD;
                len = 1;
            }
        }
        i += len;
        std::uint16_t units[2];
        int unitCount = 0;
        if (cp > 0xFFFF) {
            cp -= 0x10000;
            units[0] = static_cast<std::uint16_t>(0xD800 | (cp >> 10));
            units[1] = static_cast<std::uint16_t>(0xDC00 | (cp & 0x3FF));
            unitCount = 2;
        } else {
            units[0] = static_cast<std::uint16_t>(cp);
            unitCount = 1;
        }
        for (int u = 0; u < unitCount; ++u) {
            const std::uint16_t ch = units[u];
            if (ch == 0) {
                out.push_back(0xC0); out.push_back(0x80);
            } else if (ch < 0x80) {
                out.push_back(static_cast<std::uint8_t>(ch));
            } else if (ch < 0x800) {
                out.push_back(static_cast<std::uint8_t>(0xC0 | (ch >> 6)));
                out.push_back(static_cast<std::uint8_t>(0x80 | (ch & 0x3F)));
            } else {
                out.push_back(static_cast<std::uint8_t>(0xE0 | (ch >> 12)));
                out.push_back(static_cast<std::uint8_t>(0x80 | ((ch >> 6) & 0x3F)));
                out.push_back(static_cast<std::uint8_t>(0x80 | (ch & 0x3F)));
            }
        }
    }
    if (out.size() > 65535) throw std::runtime_error("NBT string too long");
    buf.writeUnsignedShort(static_cast<std::uint16_t>(out.size()));
    buf.writeBytes(out.data(), out.size());
}

void writeNbtEntryHeader(PacketByteBuf& buf, std::uint8_t type, std::string_view name) {
    buf.writeByte(static_cast<std::int8_t>(type));
    writeNbtUtf(buf, name);
}
void writeNbtStringEntry(PacketByteBuf& buf, std::string_view name, std::string_view value) {
    writeNbtEntryHeader(buf, 8, name);
    writeNbtUtf(buf, value);
}
void writeNbtIntEntry(PacketByteBuf& buf, std::string_view name, std::int32_t value) {
    writeNbtEntryHeader(buf, 3, name);
    buf.writeInt(value);
}
void writeNbtByteEntry(PacketByteBuf& buf, std::string_view name, std::int8_t value) {
    writeNbtEntryHeader(buf, 1, name);
    buf.writeByte(value);
}

// Gson (disableHtmlEscaping) string escaping for a synthesized display.Name.
std::string jsonEscapeForDisplayName(std::string_view value) {
    std::string out;
    out.reserve(value.size() + 8);
    for (const char ch : value) {
        const std::uint8_t c = static_cast<std::uint8_t>(ch);
        if (c == '"') {
            out += "\\\"";
        } else if (c == '\\') {
            out += "\\\\";
        } else if (c < 0x20) {
            char esc[8];
            std::snprintf(esc, sizeof(esc), "\\u%04x", c);
            out += esc;
        } else {
            out += ch;
        }
    }
    return out;
}

// {id: "minecraft:<name>", lvl: short} compounds inside the
// "Enchantments"/"StoredEnchantments" ListTag.
void writeEnchantTagList(PacketByteBuf& buf, std::string_view key,
                         const std::vector<enchantment::Slot>& list) {
    std::size_t valid = 0;
    for (const auto& slot : list)
        if (slot.id >= 0 && slot.id < enchantment::COUNT) ++valid;
    if (valid == 0) return;
    writeNbtEntryHeader(buf, 9, key);
    buf.writeByte(10); // element type: compound
    buf.writeInt(static_cast<std::int32_t>(valid));
    for (const auto& slot : list) {
        if (slot.id < 0 || slot.id >= enchantment::COUNT) continue;
        writeNbtEntryHeader(buf, 10, "");
        const std::string id = std::string("minecraft:") + enchantment::def(slot.id).name;
        writeNbtStringEntry(buf, "id", id);
        writeNbtEntryHeader(buf, 2, "lvl"); // TAG_Short
        buf.writeShort(static_cast<std::int16_t>(slot.level));
        buf.writeByte(0);
    }
}

// Writes the explosion compound payload (entries, no wrapping tag).
void writeFireworkExplosionPayload(PacketByteBuf& buf,
                                   const inventory::FireworkExplosion& e) {
    writeNbtByteEntry(buf, "Type", static_cast<std::int8_t>(e.type));
    writeNbtEntryHeader(buf, 11, "Colors"); // TAG_Int_Array
    buf.writeInt(static_cast<std::int32_t>(e.colors.size()));
    for (const int c : e.colors) buf.writeInt(c);
    if (!e.fadeColors.empty()) {
        writeNbtEntryHeader(buf, 11, "FadeColors");
        buf.writeInt(static_cast<std::int32_t>(e.fadeColors.size()));
        for (const int c : e.fadeColors) buf.writeInt(c);
    }
    if (e.trail) writeNbtByteEntry(buf, "Trail", 1);
    if (e.flicker) writeNbtByteEntry(buf, "Flicker", 1);
}

// Writes the item stack's CompoundTag exactly like the Java ItemStack tag.
// A TAG_End byte is written when the stack carries no NBT (Java sends a
// null compound -> byte 0).
void writeJavaItemTag(PacketByteBuf& buf, const inventory::ItemStack& stack) {
    const auto* def = inventory::ItemRegistry::byId(stack.item);
    const std::string identifier = def ? def->identifier : std::string();
    const bool isRocket = identifier == "minecraft:firework_rocket";
    const bool isStar = identifier == "minecraft:firework_star";

    auto hasValidEnchants = [](const std::vector<enchantment::Slot>& list) {
        for (const auto& s : list)
            if (s.id >= 0 && s.id < enchantment::COUNT) return true;
        return false;
    };
    const bool hasTag = stack.damage != 0 ||
        !stack.customName.empty() || !stack.displayNameJson.empty() ||
        hasValidEnchants(stack.enchantments) ||
        hasValidEnchants(stack.storedEnchantments) ||
        !stack.bookPages.empty() || !stack.bookTitle.empty() ||
        !stack.bookAuthor.empty() || stack.bookGeneration != 0 ||
        !stack.potionType.empty() || stack.customPotionColor >= 0 ||
        !stack.customPotionEffects.empty() ||
        (isRocket && (stack.fireworkFlight != 0 || !stack.fireworkExplosions.empty())) ||
        (isStar && !stack.fireworkExplosions.empty()) ||
        stack.mapId >= 0;
    if (!hasTag) {
        buf.writeByte(0); // TAG_End: null compound tag
        return;
    }

    buf.writeByte(10); // TAG_Compound
    writeNbtUtf(buf, ""); // root tag name is empty for item NBT

    if (stack.damage != 0) writeNbtIntEntry(buf, "Damage", stack.damage);
    writeEnchantTagList(buf, "Enchantments", stack.enchantments);
    writeEnchantTagList(buf, "StoredEnchantments", stack.storedEnchantments);

    if (!stack.customName.empty() || !stack.displayNameJson.empty()) {
        writeNbtEntryHeader(buf, 10, "display");
        const std::string nameJson = stack.displayNameJson.empty()
            ? "{\"text\":\"" + jsonEscapeForDisplayName(stack.customName) + "\"}"
            : stack.displayNameJson;
        writeNbtStringEntry(buf, "Name", nameJson);
        buf.writeByte(0);
    }

    if (!stack.bookPages.empty()) {
        writeNbtEntryHeader(buf, 9, "pages");
        buf.writeByte(8); // TAG_String elements
        buf.writeInt(static_cast<std::int32_t>(stack.bookPages.size()));
        for (const auto& page : stack.bookPages) writeNbtUtf(buf, page);
    }
    if (!stack.bookTitle.empty()) writeNbtStringEntry(buf, "title", stack.bookTitle);
    if (!stack.bookAuthor.empty()) writeNbtStringEntry(buf, "author", stack.bookAuthor);
    if (stack.bookGeneration != 0) writeNbtIntEntry(buf, "generation", stack.bookGeneration);

    if (!stack.potionType.empty()) writeNbtStringEntry(buf, "Potion", stack.potionType);
    if (stack.customPotionColor >= 0)
        writeNbtIntEntry(buf, "CustomPotionColor", stack.customPotionColor);
    if (!stack.customPotionEffects.empty()) {
        writeNbtEntryHeader(buf, 9, "CustomPotionEffects");
        buf.writeByte(10); // TAG_Compound elements
        buf.writeInt(static_cast<std::int32_t>(stack.customPotionEffects.size()));
        for (const auto& e : stack.customPotionEffects) {
            writeNbtByteEntry(buf, "Id", static_cast<std::int8_t>(e.id));
            writeNbtByteEntry(buf, "Amplifier",
                              static_cast<std::int8_t>(e.amplifier));
            writeNbtIntEntry(buf, "Duration", e.durationTicks);
            writeNbtByteEntry(buf, "Ambient", 0);
            writeNbtByteEntry(buf, "ShowParticles",
                              static_cast<std::int8_t>(e.showParticles ? 1 : 0));
            writeNbtByteEntry(buf, "ShowIcon", 1);
            buf.writeByte(0); // TAG_End of the element compound
        }
    }

    if (isRocket && (stack.fireworkFlight != 0 || !stack.fireworkExplosions.empty())) {
        writeNbtEntryHeader(buf, 10, "Fireworks");
        writeNbtByteEntry(buf, "Flight", static_cast<std::int8_t>(stack.fireworkFlight));
        if (!stack.fireworkExplosions.empty()) {
            writeNbtEntryHeader(buf, 9, "Explosions");
            buf.writeByte(10);
            buf.writeInt(static_cast<std::int32_t>(stack.fireworkExplosions.size()));
            for (const auto& e : stack.fireworkExplosions) {
                writeNbtEntryHeader(buf, 10, "");
                writeFireworkExplosionPayload(buf, e);
                buf.writeByte(0);
            }
        }
        buf.writeByte(0);
    }
    if (isStar && !stack.fireworkExplosions.empty()) {
        writeNbtEntryHeader(buf, 10, "Explosion");
        writeFireworkExplosionPayload(buf, stack.fireworkExplosions.front());
        buf.writeByte(0);
    }

    if (stack.mapId >= 0) writeNbtIntEntry(buf, "map", stack.mapId);

    buf.writeByte(0); // TAG_End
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
    writeJavaItemTag(buf, stack);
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
    // Vanilla PackedIntegerArray (1.16.1): each long holds floor(64/bits)
    // values and values NEVER span long boundaries — the unused tail bits
    // of each long are padding. element index i lives in long i/perLong at
    // bit offset (i%perLong)*bits.
    const int perLong = 64 / bits;
    const std::size_t word = index / static_cast<std::size_t>(perLong);
    const int offset = static_cast<int>(index % static_cast<std::size_t>(perLong)) * bits;
    if (word >= storage.size()) return 0;
    const std::uint64_t mask = bits >= 64 ? ~std::uint64_t{0} : ((std::uint64_t{1} << bits) - 1);
    return (storage[word] >> offset) & mask;
}

void decodeChunkSection(PacketByteBuf& data, int sectionIndex,
                        std::vector<std::uint16_t>& blocks,
                        std::unordered_map<std::uint32_t, std::uint16_t>& stateCache) {
    data.readShort(); // non-empty block count, not needed client-side
    const int paletteBits = data.readUnsignedByte();
    if (paletteBits < 0 || paletteBits > 32)
        throw std::runtime_error("Chunk section bad palette size");
    const bool globalPalette = paletteBits >= 9;
    // 1.16.1 PalettedContainer writes the exact palette size byte.
    // For the IdList/global fallback, that size is used directly for storage.
    const int elementBits = paletteBits <= 4 ? 4 : paletteBits;

    std::vector<std::uint32_t> palette;
    if (!globalPalette) {
        const int paletteSize = data.readVarInt();
        if (paletteSize < 0 || paletteSize > (1 << elementBits)) {
            throw std::runtime_error("Chunk section bad palette count");
        }
        palette.reserve(static_cast<std::size_t>(paletteSize));
        for (int i = 0; i < paletteSize; ++i) palette.push_back(static_cast<std::uint32_t>(data.readVarInt()));
    }

    const int longCount = data.readVarInt();
    // PalettedContainer/PackedIntegerArray exact storage length.
    const int valuesPerLong = 64 / elementBits;
    const int expectedLongs = (4096 + valuesPerLong - 1) / valuesPerLong;
    if (longCount != expectedLongs)
        throw std::runtime_error("Chunk section bad long array");
    if (static_cast<std::uint64_t>(longCount) * 8 > data.readableBytes())
        throw std::runtime_error("Chunk section bad long array");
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
    buf.readBoolean(); // field_25720 / ignore skylight update
    const int sectionMask = buf.readVarInt();
    skipCompoundTag(buf); // heightmaps

    if (packet->isFullChunk) {
        // 1.16.1 BiomeArray is sent before the chunk-data byte array.
        for (int i = 0; i < 1024; ++i) {
            (void)buf.readInt();
        }
    }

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

// Container-type registry id (Registry.CONTAINER order in 1.16.1,
// ScreenHandlerType.java declaration order) -> number of container-side
// slots that precede the player inventory in the window.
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
        3,                     // smithing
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
    const std::size_t packetStart = buf.readerIndex();
    try {
        if (state == NetworkState::LOGIN) return decodeLoginPacket(packetId, buf);
        if (state == NetworkState::PLAY) return decodePlayPacket(packetId, buf);
        util::Logger::debug("Net", "Unhandled Java packet state=" +
            std::to_string(static_cast<int>(state)) + " id=" + packetIdString(packetId));
        return nullptr;
    } catch (const std::exception& e) {
        util::Logger::debug("Net", "Java packet " + packetIdString(packetId) +
            " decode failed at offset=" + std::to_string(buf.readerIndex() - packetStart) +
            ": " + e.what());
        throw;
    }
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
            packet->playerId = buf.readUuidHex();
            packet->playerName = buf.readString(16);
            return packet;
        }
        case 0x03: { // Set Compression
            compressionThreshold_ = buf.readVarInt();
            return nullptr;
        }
        case 0x04: { // Login Plugin Request
            auto packet = std::make_unique<packet::c2s::login::LoginQueryResponseC2SPacket>();
            packet->queryId = buf.readVarInt();
            (void)buf.readString(32767); // channel Identifier
            const int payloadLength = buf.readableBytes();
            if (payloadLength < 0 || payloadLength > 0x100000)
                throw std::runtime_error("Invalid login plugin payload");
            // Consume unsupported plugin payload; respond success=false.
            buf.readerIndex(buf.writerIndex());
            return packet;
        }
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
    if (packetId == 0x2B) return nullptr; // EntityS2CPacket carries only the entity id
    auto it = entityStates_.find(entityId);

    if (packetId == 0x56) {
        RemoteEntityState state = it != entityStates_.end() ? it->second : RemoteEntityState{};
        state.x = buf.readDouble();
        state.y = buf.readDouble();
        state.z = buf.readDouble();
        state.yaw = javaAngleToDegrees(buf.readByte());
        state.pitch = javaAngleToDegrees(buf.readByte());
        state.onGround = buf.readBoolean();
        state.dimension = currentDimension_;
        entityStates_[entityId] = state;
        it = entityStates_.find(entityId);
    } else {
        if (it == entityStates_.end()) {
            if (packetId == 0x28) { buf.readShort(); buf.readShort(); buf.readShort(); buf.readBoolean(); }
            else if (packetId == 0x29) { buf.readShort(); buf.readShort(); buf.readShort(); buf.readByte(); buf.readByte(); buf.readBoolean(); }
            else if (packetId == 0x2A) { buf.readByte(); buf.readByte(); buf.readBoolean(); }
            else return nullptr;
            return nullptr;
        }
        auto& state = it->second;
        if (packetId == 0x28 || packetId == 0x29) {
            const std::int16_t dx = buf.readShort();
            const std::int16_t dy = buf.readShort();
            const std::int16_t dz = buf.readShort();
            state.x += dx / 4096.0;
            state.y += dy / 4096.0;
            state.z += dz / 4096.0;
        }
        if (packetId == 0x29 || packetId == 0x2A) {
            state.yaw = javaAngleToDegrees(buf.readByte());
            state.pitch = javaAngleToDegrees(buf.readByte());
        }
        state.onGround = buf.readBoolean();
        state.dimension = currentDimension_;
    }

    it = entityStates_.find(entityId);
    if (it == entityStates_.end()) return nullptr;
    const auto& state = it->second;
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
        case 0x01: { // Experience Orb Spawn
            auto packet = std::make_unique<packet::s2c::play::ExperienceOrbSpawnS2CPacket>();
            packet->entityId = buf.readVarInt();
            packet->x = buf.readDouble();
            packet->y = buf.readDouble();
            packet->z = buf.readDouble();
            packet->xpValue = buf.readShort();
            RemoteEntityState state;
            state.x = packet->x;
            state.y = packet->y;
            state.z = packet->z;
            state.dimension = currentDimension_;
            entityStates_[packet->entityId] = state;
            return packet;
        }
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
        case 0x04: { // Player Spawn
            auto packet = std::make_unique<packet::s2c::play::RemotePlayerSpawnS2CPacket>();
            packet->entityId = buf.readVarInt();
            packet->uuidHex = buf.readUuidHex();
            packet->x = buf.readDouble();
            packet->y = buf.readDouble();
            packet->z = buf.readDouble();
            packet->yaw = javaAngleToDegrees(buf.readByte());
            packet->pitch = javaAngleToDegrees(buf.readByte());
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
        case 0x06: { // Statistics (reply to ClientStatus REQUEST_STATS)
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
        case 0x02: { // Mob Spawn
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
        case 0x2C: { // Vehicle Move (x,y,z doubles + yaw,pitch floats, no entity id)
            buf.readerIndex(buf.writerIndex());
            return nullptr;
        }
        case 0x22: { // WorldEvent — int eventId, packed BlockPos long,
                     // int data, bool global (wire format matches ours).
            auto packet = std::make_unique<packet::s2c::play::WorldEventS2CPacket>();
            packet->eventId = buf.readInt();
            const std::int64_t pos = buf.readLong();
            packet->x = static_cast<std::int32_t>((pos >> 38) & 0x3FFFFFF);
            if (packet->x >= (1 << 25)) packet->x -= (1 << 26);
            packet->z = static_cast<std::int32_t>((pos >> 12) & 0x3FFFFFF);
            if (packet->z >= (1 << 25)) packet->z -= (1 << 26);
            packet->y = static_cast<std::int32_t>(pos & 0xFFF);
            if (packet->y >= (1 << 11)) packet->y -= (1 << 12);
            const std::int32_t data = buf.readInt();
            packet->global = buf.readBoolean();
            // Event 2001 (block break) carries a Java block-state id.
            packet->data = packet->eventId == 2001
                ? static_cast<std::int32_t>(javaStateToBlockId(
                      static_cast<std::uint32_t>(data)))
                : data;
            return packet;
        }
        case 0x23: { // Particle — Java ParticleS2CPacket: int type,
                     // bool longDistance, 3 doubles, 3 floats, float
                     // speed, int count, then per-type parameters.
            auto packet = std::make_unique<packet::s2c::play::ParticleS2CPacket>();
            packet->particleType = buf.readInt();
            if (packet->particleType < 0 ||
                packet->particleType >= 72) {
                // Unknown registry id: Java falls back to BARRIER.
                packet->particleType = 2;
            }
            packet->longDistance = buf.readBoolean();
            packet->x = static_cast<float>(buf.readDouble());
            packet->y = static_cast<float>(buf.readDouble());
            packet->z = static_cast<float>(buf.readDouble());
            packet->offsetX = buf.readFloat();
            packet->offsetY = buf.readFloat();
            packet->offsetZ = buf.readFloat();
            packet->speed = buf.readFloat();
            packet->count = buf.readInt();
            if (packet->particleType == 3 || packet->particleType == 23) {
                packet->params.blockStateId = static_cast<std::int32_t>(
                    javaStateToBlockId(
                        static_cast<std::uint32_t>(buf.readVarInt())));
            } else if (packet->particleType == 14) {
                packet->params.dustR = buf.readFloat();
                packet->params.dustG = buf.readFloat();
                packet->params.dustB = buf.readFloat();
                packet->params.dustScale = buf.readFloat();
            } else if (packet->particleType == 34) {
                // ItemStackParticleEffect.write -> PacketByteBuf
                // .writeItemStack: bool present, varint item id, byte
                // count, compound tag.
                const inventory::ItemStack stack = readJavaItemStack(buf);
                packet->params.itemId = stack.item;
                packet->params.itemCount = stack.count;
            }
            return packet;
        }
        case 0x24: { // Light Update
            (void)buf.readVarInt(); // chunk X
            (void)buf.readVarInt(); // chunk Z
            (void)buf.readBoolean();
            const std::int32_t skyMask = buf.readVarInt();
            const std::int32_t blockMask = buf.readVarInt();
            (void)buf.readVarInt(); // filled sky mask
            (void)buf.readVarInt(); // filled block mask
            for (int i = 0; i < 18; ++i) {
                if (skyMask & (1 << i)) {
                    const int length = buf.readVarInt();
                    if (length < 0 || length > 2048) throw std::runtime_error("Invalid light update byte array");
                    skipBytes(buf, static_cast<std::size_t>(length));
                }
            }
            for (int i = 0; i < 18; ++i) {
                if (blockMask & (1 << i)) {
                    const int length = buf.readVarInt();
                    if (length < 0 || length > 2048) throw std::runtime_error("Invalid light update byte array");
                    skipBytes(buf, static_cast<std::size_t>(length));
                }
            }
            return nullptr;
        }
        case 0x28: // Entity Move Relative
        case 0x29: // Entity Rotate and Move Relative
        case 0x2A: // Entity Rotate
        case 0x2B: // Entity (id only)
        case 0x56: // Entity Position (absolute)
            return decodeEntityMovePacket(packetId, buf);
        case 0x44: // Entity Tracker Update
            return decodeEntityTrackerUpdate(buf);
        case 0x26: { // Map Update
            auto packet = std::make_unique<packet::s2c::play::MapUpdateS2CPacket>();
            packet->read(buf);
            return packet;
        }
        case 0x25: { // Game Join
            auto packet = std::make_unique<packet::s2c::play::GameJoinS2CPacket>();
            packet->entityId = buf.readInt();
            const std::uint32_t modeByte = buf.readUnsignedByte();
            packet->gameMode = static_cast<std::int32_t>(modeByte & 0x07);
            buf.readUnsignedByte(); // previous game mode
            const std::int32_t dimensionCount = buf.readVarInt();
            if (dimensionCount < 0 || dimensionCount > 64)
                throw std::runtime_error("Invalid dimension list in Game Join");
            for (std::int32_t i = 0; i < dimensionCount; ++i) buf.readString(32767);
            skipNbtTag(buf); // RegistryTracker.Modifiable.CODEC
            packet->dimensionType = buf.readString(32767);
            const std::string dimensionIdentifier = buf.readString(32767);
            setDimensionFromJavaIdentifier(dimensionIdentifier);
            packet->dimension = currentDimension_;
            packet->worldSeed = buf.readLong();
            packet->maxPlayers = static_cast<std::int8_t>(buf.readUnsignedByte());
            packet->viewDistance = buf.readVarInt();
            packet->reducedDebugInfo = buf.readBoolean();
            packet->enableRespawnScreen = buf.readBoolean();
            buf.readBoolean(); // debug world
            buf.readBoolean(); // flat world
            packet->spawnX = 0.0;
            packet->spawnY = 64.0;
            packet->spawnZ = 0.0;
            packet->levelName = dimensionIdentifier;
            return packet;
        }
        case 0x36: { // Unlock Recipes - consume safely
            buf.readerIndex(buf.writerIndex());
            return nullptr;
        }
        case 0x38: { // Remove Entity Status Effect
            (void)buf.readVarInt();
            (void)buf.readUnsignedByte();
            return nullptr;
        }
        case 0x3E: { // Set Camera Entity
            (void)buf.readVarInt();
            return nullptr;
        }
        case 0x35: { // Player Position and Look
            util::Logger::debug("Net", "1.16.1 PlayerPositionLook packet received");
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
            (void)buf.readUuidHex(); // sender UUID, zero or player UUID in 1.16.1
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
        case 0x2D: { // Open Written Book
            (void)buf.readVarInt(); // Hand enum
            return nullptr;
        }
        case 0x2E: { // Open Screen -> chest-style GUI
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
        case 0x0C: { // Boss Bar (Java ClientboundBossBarPacket)
            // Wire: UUID(16B), VarInt action, per-action fields. Java
            // action ordinals: 0 ADD,1 REMOVE,2 PROGRESS,3 NAME,
            // 4 STYLE,5 COLOR,6 PROPERTIES — note STYLE/COLOR are
            // swapped vs our private enum (4=COLOR,5=STYLE).
            auto packet = std::make_unique<packet::s2c::play::BossBarS2CPacket>();
            const std::int64_t hi = buf.readLong();
            const std::int64_t lo = buf.readLong();
            packet->uuid = (hi << 32) | (lo & 0xFFFFFFFFLL);
            const int javaAction = buf.readVarInt();
            switch (javaAction) {
                case 0: { // ADD: name, progress, color, division, flags
                    packet->action = packet::s2c::play::BossBarS2CPacket::ADD;
                    packet->title = stripJsonText(buf.readString(262144));
                    packet->health = buf.readFloat();
                    packet->color = static_cast<std::uint8_t>(buf.readVarInt());
                    packet->style = static_cast<std::uint8_t>(buf.readVarInt());
                    packet->flags = buf.readUnsignedByte();
                    break;
                }
                case 1:
                    packet->action = packet::s2c::play::BossBarS2CPacket::REMOVE;
                    break;
                case 2:
                    packet->action = packet::s2c::play::BossBarS2CPacket::UPDATE_PROGRESS;
                    packet->health = buf.readFloat();
                    break;
                case 3:
                    packet->action = packet::s2c::play::BossBarS2CPacket::UPDATE_NAME;
                    packet->title = stripJsonText(buf.readString(262144));
                    break;
                case 4: // UPDATE_STYLE (Java) -> UPDATE_STYLE (ours = 5)
                    packet->action = packet::s2c::play::BossBarS2CPacket::UPDATE_STYLE;
                    packet->style = static_cast<std::uint8_t>(buf.readVarInt());
                    break;
                case 5: // UPDATE_COLOR (Java) -> UPDATE_COLOR (ours = 4)
                    packet->action = packet::s2c::play::BossBarS2CPacket::UPDATE_COLOR;
                    packet->color = static_cast<std::uint8_t>(buf.readVarInt());
                    break;
                case 6:
                    packet->action = packet::s2c::play::BossBarS2CPacket::UPDATE_PROPERTIES;
                    packet->flags = buf.readUnsignedByte();
                    break;
                default:
                    return nullptr;
            }
            return packet;
        }
        case 0x3A: { // Player Respawn
            buf.readerIndex(buf.writerIndex());
            return nullptr;
        }
        case 0x3B: { // Entity Set Head Yaw
            auto packet = std::make_unique<packet::s2c::play::EntitySetHeadYawS2CPacket>();
            packet->read(buf);
            return packet;
        }
        case 0x46: { // Entity Velocity Update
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
            try {
                auto chunk = decodeChunkData(buf, currentDimension_, chunkBlocks_);
                // util::Logger::debug("Net", "1.16.1 ChunkData decoded successfully");
                return chunk;
            } catch (const std::exception& e) {
                util::Logger::warn("Net", std::string("1.16.1 ChunkData decode failed: ") + e.what());
                throw;
            }
        case 0x09: { // Block Entity Update
            (void)buf.readLong(); // BlockPos
            (void)buf.readUnsignedByte(); // block entity type
            skipCompoundTag(buf);
            return nullptr;
        }
        case 0x0F: { // Chunk Delta Update
            (void)buf.readInt(); // chunk X
            (void)buf.readInt(); // chunk Z
            const int recordCount = buf.readVarInt();
            if (recordCount < 0 || recordCount > 4096)
                throw std::runtime_error("Invalid chunk delta record count");
            for (int i = 0; i < recordCount; ++i) {
                (void)buf.readShort(); // local block position
                (void)buf.readVarInt(); // block state id
            }
            return nullptr;
        }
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
        case 0x47: { // Entity Equipment Update - consume remaining
            buf.readerIndex(buf.writerIndex());
            return nullptr;
        }
        case 0x48: { // Experience Bar Update
            auto packet = std::make_unique<packet::s2c::play::ExperienceBarUpdateS2CPacket>();
            packet->barProgress = buf.readFloat();
            packet->totalExperience = buf.readVarInt();
            packet->experienceLevel = buf.readVarInt();
            return packet;
        }
        case 0x49: { // Health Update
            auto packet = std::make_unique<packet::s2c::play::HealthUpdateS2CPacket>();
            packet->health = buf.readFloat();
            packet->food = buf.readVarInt();
            packet->saturation = buf.readFloat();
            packet->air = 300;
            return packet;
        }
        case 0x43: { // Display Scoreboard
            auto packet = std::make_unique<packet::s2c::play::ScoreboardDisplayS2CPacket>();
            if (buf.readableBytes() < 2) return nullptr;
            packet->position = buf.readUnsignedByte();
            const std::size_t mark = buf.readerIndex();
            try {
                packet->objectiveName = buf.readString(16);
            } catch (const std::exception&) {
                buf.readerIndex(mark);
                return nullptr;
            }
            return packet;
        }
        case 0x4A: { // Scoreboard Objective - consume remaining
            buf.readerIndex(buf.writerIndex());
            return nullptr;
        }
        case 0x4C: { // Teams
            auto packet = std::make_unique<packet::s2c::play::TeamsS2CPacket>();
            packet->teamName = buf.readString(16);
            packet->action = buf.readUnsignedByte();
            if (packet->action == packet::s2c::play::TeamsS2CPacket::ACTION_CREATE ||
                packet->action == packet::s2c::play::TeamsS2CPacket::ACTION_UPDATE) {
                // 1.16.1 order: displayName, flags, visibility, collisionRule,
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
        case 0x4D: { // Scoreboard Player Update - consume remaining
            buf.readerIndex(buf.writerIndex());
            return nullptr;
        }
        case 0x4F: { // Title
            const int action = buf.readVarInt();
            if (action >= 0 && action <= 2) (void)buf.readString(262144);
            if (action == 3) {
                (void)buf.readInt();
                (void)buf.readInt();
                (void)buf.readInt();
            }
            return nullptr;
        }
        case 0x4E: { // World Time Update
            auto packet = std::make_unique<packet::s2c::play::WorldTimeUpdateS2CPacket>();
            packet->time = buf.readLong();
            packet->timeOfDay = buf.readLong();
            return packet;
        }
        case 0x58: { // Entity Attributes
            (void)buf.readVarInt();
            const int count = buf.readInt();
            if (count < 0 || count > 4096) throw std::runtime_error("Invalid entity attribute count");
            for (int i = 0; i < count; ++i) {
                (void)buf.readString(32767);
                (void)buf.readDouble();
                const int modifiers = buf.readVarInt();
                if (modifiers < 0 || modifiers > 4096) throw std::runtime_error("Invalid attribute modifier count");
                for (int j = 0; j < modifiers; ++j) {
                    (void)buf.readUuidHex();
                    (void)buf.readDouble();
                    (void)buf.readUnsignedByte();
                }
            }
            return nullptr;
        }
        case 0x59: // Entity Status Effect
            (void)buf.readVarInt();
            (void)buf.readUnsignedByte();
            (void)buf.readUnsignedByte();
            (void)buf.readVarInt();
            (void)buf.readUnsignedByte();
            return nullptr;
        case 0x05: { // Entity Animation
            (void)buf.readVarInt();
            (void)buf.readUnsignedByte();
            return nullptr;
        }
        case 0x08: { // Block Breaking Progress
            (void)buf.readVarInt();
            (void)buf.readLong();
            (void)buf.readUnsignedByte();
            return nullptr;
        }
        case 0x0D: { // Difficulty
            (void)buf.readUnsignedByte();
            (void)buf.readBoolean();
            return nullptr;
        }
        case 0x18: { // Custom Payload
            (void)buf.readString(32767);
            return nullptr;
        }
        case 0x17: { // Cooldown Update — VarInt item registry id + ticks
            auto packet = std::make_unique<packet::s2c::play::CooldownUpdateS2CPacket>();
            const std::int32_t javaItemId = buf.readVarInt();
            if (const auto* def = inventory::ItemRegistry::byIdentifier(
                    std::string(java::javaItemName(
                        static_cast<std::uint32_t>(javaItemId))))) {
                packet->itemId = def->id;
            } else {
                packet->itemId = -1;
            }
            packet->cooldown = buf.readVarInt();
            return packet;
        }
        case 0x31: { // Player Abilities
            auto packet = std::make_unique<packet::s2c::play::PlayerAbilitiesS2CPacket>();
            const std::int8_t flags = buf.readByte();
            packet->invulnerable = (flags & 1) != 0;
            packet->flying = (flags & 2) != 0;
            packet->allowFlying = (flags & 4) != 0;
            packet->creativeMode = (flags & 8) != 0;
            packet->flySpeed = buf.readFloat();
            packet->walkSpeed = buf.readFloat();
            return packet;
        }
        case 0x34: { // Look At - consume remaining
            buf.readerIndex(buf.writerIndex());
            return nullptr;
        }
        case 0x3D: { // World Border
            const int action = buf.readVarInt();
            if (action == 0) (void)buf.readDouble();
            else if (action == 1) { (void)buf.readDouble(); (void)buf.readDouble(); (void)buf.readLong(); }
            else if (action == 2) { (void)buf.readDouble(); (void)buf.readDouble(); }
            else if (action == 3 || action == 4) (void)buf.readVarInt();
            else if (action == 5) {
                (void)buf.readDouble(); (void)buf.readDouble(); (void)buf.readDouble();
                (void)buf.readDouble(); (void)buf.readLong(); (void)buf.readVarInt();
                (void)buf.readVarInt(); (void)buf.readVarInt();
            }
            return nullptr;
        }
        case 0x40: // Chunk Render Distance Center
        case 0x41: { // Chunk Load Distance - consume remaining
            buf.readerIndex(buf.writerIndex());
            return nullptr;
        }
        case 0x45: { // Entity Attach
            (void)buf.readVarInt();
            (void)buf.readVarInt();
            return nullptr;
        }
        case 0x42: { // Player Spawn Position
            (void)buf.readLong();
            return nullptr;
        }
        case 0x50: // Play Sound From Entity
        case 0x51: { // Play Sound - consume remaining
            buf.readerIndex(buf.writerIndex());
            return nullptr;
        }
        case 0x52: { // Stop Sound - consume remaining
            buf.readerIndex(buf.writerIndex());
            return nullptr;
        }
        case 0x53: { // Player List Header/Footer - consume remaining
            buf.readerIndex(buf.writerIndex());
            return nullptr;
        }
        case 0x39: { // Resource Pack Send
            auto packet = std::make_unique<packet::s2c::play::ResourcePackSendS2CPacket>();
            packet->url = buf.readString(32767);
            packet->hash = buf.readString(40);
            return packet;
        }
        case 0x5A: { // Synchronize Recipes
            const int count = buf.readVarInt();
            if (count >= 0 && count < 100000)
                for (int i = 0; i < count; ++i) (void)buf.readString(32767);
            return nullptr;
        }
        case 0x5B: { // Synchronize Tags
            return nullptr;
        }
        default:
            util::Logger::debug("Net", "Unhandled Java play packet id=" +
                packetIdString(packetId) + " remaining=" +
                std::to_string(buf.readableBytes()));
            return nullptr;
    }
}

void JavaClientTranslator::setDimensionFromJavaIdentifier(const std::string& identifier) {
    // Minecraft 1.16.1 sends registry identifiers rather than raw dimension ids.
    int next = 0;
    if (identifier == "minecraft:the_nether") next = 1;
    else if (identifier == "minecraft:the_end") next = 2;
    if (next != currentDimension_) {
        currentDimension_ = next;
        chunkBlocks_.clear();
        entityStates_.clear();
    }
}

std::vector<std::uint8_t> JavaClientTranslator::encodeServerboundPacket(const Packet& packet) {
    PacketByteBuf body;

    if (const auto* loginHello =
            dynamic_cast<const packet::c2s::login::LoginHelloC2SPacket*>(&packet)) {
        // Java LoginHelloC2SPacket (login serverbound 0x00): writeString(name).
        body.writeVarInt(0x00);
        body.writeString(loginHello->playerName);
    } else if (const auto* loginQuery =
            dynamic_cast<const packet::c2s::login::LoginQueryResponseC2SPacket*>(&packet)) {
        // Java LoginQueryResponseC2SPacket (login serverbound 0x02):
        // varint queryId + boolean success (false -> no payload).
        body.writeVarInt(loginQuery->getId());
        body.writeVarInt(loginQuery->queryId);
        body.writeBoolean(false);
    } else if (const auto* customPayload =
                   dynamic_cast<const packet::c2s::play::CustomPayloadC2SPacket*>(&packet)) {
        body.writeVarInt(0x0B);
        body.writeString(customPayload->channel, 32767);
        body.writeBytes(customPayload->data.data(), customPayload->data.size());
    } else if (const auto* chat =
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
    } else if (const auto* interactItem =
                   dynamic_cast<const packet::c2s::play::PlayerInteractItemC2SPacket*>(&packet)) {
        body.writeVarInt(0x2E); // PlayerInteractItem
        body.writeVarInt(interactItem->hand);
    } else if (const auto* interactBlock =
                   dynamic_cast<const packet::c2s::play::PlayerInteractBlockC2CPacket*>(&packet)) {
        body.writeVarInt(0x2D); // PlayerInteractBlock
        body.writeVarInt(interactBlock->hand);
        body.writeLong(Math::BlockPos::asLong(interactBlock->blockX,
                                               interactBlock->blockY,
                                               interactBlock->blockZ));
        body.writeVarInt(interactBlock->face);
        body.writeFloat(interactBlock->hitX);
        body.writeFloat(interactBlock->hitY);
        body.writeFloat(interactBlock->hitZ);
        body.writeBoolean(interactBlock->insideBlock);
    } else if (const auto* handSwing =
                   dynamic_cast<const packet::c2s::play::HandSwingC2SPacket*>(&packet)) {
        body.writeVarInt(0x2B); // HandSwing
        body.writeVarInt(handSwing->hand);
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
        body.writeBoolean(interactEntity->sneaking);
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
            body.writeVarInt(0x1C); // ClientCommand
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
    } else if (const auto* closeContainer =
                   dynamic_cast<const packet::c2s::play::CloseContainerC2SPacket*>(&packet)) {
        // Java GuiCloseC2SPacket (0x0A): single byte = screen-handler sync id.
        body.writeVarInt(0x0A);
        body.writeByte(static_cast<std::int8_t>(closeContainer->syncId));
    } else if (const auto* bookUpdate =
                   dynamic_cast<const packet::c2s::play::BookUpdateC2SPacket*>(&packet)) {
        // Java BookUpdateC2SPacket (0x0C): item stack + signed flag + hand.
        body.writeVarInt(0x0C);
        writeJavaItemStack(body, bookUpdate->book);
        body.writeBoolean(bookUpdate->signedBook);
        body.writeVarInt(bookUpdate->hand);
    } else if (const auto* abilities =
                   dynamic_cast<const packet::c2s::play::UpdatePlayerAbilitiesC2SPacket*>(&packet)) {
        // Java UpdatePlayerAbilitiesC2SPacket (0x1A): a single byte whose
        // bit 1 (value 2) is the flying flag — nothing else is sent.
        body.writeVarInt(0x1A);
        body.writeByte(abilities->flying ? 2 : 0);
    } else if (const auto* selectedSlot =
                   dynamic_cast<const packet::c2s::play::UpdateSelectedSlotC2SPacket*>(&packet)) {
        // Java UpdateSelectedSlotC2SPacket (0x24): short hotbar slot index.
        // Handled explicitly because its private getId() (0x21) collides
        // with SelectVillagerTradeC2SPacket in the fallback remap.
        body.writeVarInt(0x24);
        body.writeShort(static_cast<std::int16_t>(selectedSlot->selectedSlot));
    } else if (const auto* confirm =
                   dynamic_cast<const packet::c2s::play::ConfirmGuiActionC2SPacket*>(&packet)) {
        body.writeVarInt(0x07); // ConfirmGuiAction
        body.writeByte(static_cast<std::int8_t>(confirm->windowId));
        body.writeShort(confirm->actionId);
        body.writeByte(static_cast<std::int8_t>(confirm->accepted ? 1 : 0));
    } else if (const auto* setSlot =
                   dynamic_cast<const packet::c2s::play::SetInventorySlotC2SPacket*>(&packet)) {
        // Slot -1 is Java CreativeInventoryAction's drop marker
        // (ServerPlayNetworkHandler.onCreativeInventoryAction: slot < 0
        // -> player.dropItem). internalPlayerSlotToJava can't express it.
        int javaSlot = -1;
        if (setSlot->slot != -1) {
            javaSlot = java::internalPlayerSlotToJava(setSlot->slot);
            if (javaSlot < 0) return {};
        }
        body.writeVarInt(0x27); // CreativeInventoryAction
        body.writeShort(static_cast<std::int16_t>(javaSlot));
        writeJavaItemStack(body, setSlot->stack);
    } else if (const auto* positionOnly =
                   dynamic_cast<const packet::c2s::play::PlayerMoveC2SPacket_PositionOnly*>(&packet)) {
        body.writeVarInt(0x12); // PlayerMoveC2SPacket.PositionOnly
        body.writeDouble(positionOnly->x);
        body.writeDouble(positionOnly->y);
        body.writeDouble(positionOnly->z);
        body.writeByte(positionOnly->onGround ? 1 : 0);
        util::Logger::debug("Net", "1.16.1 PlayerMove 0x11 " +
            std::to_string(positionOnly->x) + " " + std::to_string(positionOnly->y) + " " +
            std::to_string(positionOnly->z) + " onGround=" + std::to_string(positionOnly->onGround));
    } else if (const auto* both =
                   dynamic_cast<const packet::c2s::play::PlayerMoveC2SPacket_Both*>(&packet)) {
        body.writeVarInt(0x13); // PlayerMoveC2SPacket.Both
        body.writeDouble(both->x);
        body.writeDouble(both->y);
        body.writeDouble(both->z);
        body.writeFloat(both->yaw);
        body.writeFloat(both->pitch);
        body.writeByte(both->onGround ? 1 : 0);
    } else if (const auto* lookOnly =
                   dynamic_cast<const packet::c2s::play::PlayerMoveC2SPacket_LookOnly*>(&packet)) {
        body.writeVarInt(0x14); // PlayerMoveC2SPacket.LookOnly
        body.writeFloat(lookOnly->yaw);
        body.writeFloat(lookOnly->pitch);
        body.writeByte(lookOnly->onGround ? 1 : 0);
    } else if (const auto* move =
                   dynamic_cast<const packet::c2s::play::PlayerMoveC2SPacket*>(&packet)) {
        // Java PlayerMoveC2SPacket base (0x15): writes whichever of
        // position/rotation changed, then the on-ground flag.
        body.writeVarInt(0x15);
        if (move->changePosition) {
            body.writeDouble(move->x);
            body.writeDouble(move->y);
            body.writeDouble(move->z);
        }
        if (move->changeLook) {
            body.writeFloat(move->yaw);
            body.writeFloat(move->pitch);
        }
        body.writeByte(move->onGround ? 1 : 0);
    } else {
        // Remaining packets whose private write() already emits the exact
        // Java 1.16.1 body; only the packet id needs remapping.
        int javaPacketId = -1;
        switch (packet.getId()) {
            case 0x00: javaPacketId = 0x00; break; // Handshake / TeleportConfirm / status QueryRequest
            case 0x01: javaPacketId = 0x01; break; // QueryBlockNbt / status QueryPing
            case 0x08: javaPacketId = 0x08; break; // ButtonClick
            case 0x0D: javaPacketId = 0x0D; break; // QueryEntityNbt
            case 0x0F: javaPacketId = 0x10; break; // KeepAlive
            case 0x15: javaPacketId = 0x16; break; // VehicleMove
            case 0x16: javaPacketId = 0x17; break; // BoatPaddleState
            case 0x17: javaPacketId = 0x18; break; // PickFromInventory
            case 0x18: javaPacketId = 0x19; break; // CraftRequest
            case 0x1A: javaPacketId = 0x1B; break; // PlayerAction
            case 0x1C: javaPacketId = 0x1D; break; // PlayerInput
            case 0x1D: javaPacketId = 0x1E; break; // RecipeBookData
            case 0x1E: javaPacketId = 0x1F; break; // RenameItem
            case 0x1F: javaPacketId = 0x20; break; // ResourcePackStatus
            case 0x20: javaPacketId = 0x21; break; // AdvancementTab
            case 0x21: javaPacketId = 0x22; break; // SelectVillagerTrade
            case 0x22: javaPacketId = 0x23; break; // UpdateBeacon
            case 0x29: javaPacketId = 0x2A; break; // UpdateSign
            case 0x2B: javaPacketId = 0x2C; break; // SpectatorTeleport
            default: break;
        }
        // Private JavaStone packet ids (>= 0x7E) and unmapped ids have no
        // Java 1.16.1 serverbound equivalent — drop them.
        if (javaPacketId < 0 || javaPacketId > 0x2E) return {};
        body.writeVarInt(javaPacketId);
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
