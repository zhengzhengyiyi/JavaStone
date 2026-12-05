#include "world/structure/StructureTemplate.h"

#include "block/Blocks.h"
#include "block/BlockClass.h"
#include "world/ChestLoot.h"
#include "world/ChunkSerializer.h"

#include <zlib.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <map>
#include <mutex>
#include <stdexcept>
#include <unordered_map>

namespace world::structure {
namespace {

// ============================================================
// Minimal NBT reader — just enough for structure templates.
// Produces a small DOM; lists keep their element type.
// ============================================================
struct NbtValue {
    int type = 0;
    std::string str;
    std::int32_t i32 = 0;
    std::int64_t i64 = 0;
    float f32 = 0.0f;
    double f64 = 0.0;
    std::vector<std::uint8_t> bytes;
    std::vector<std::int32_t> intArray;
    std::vector<std::pair<std::string, NbtValue>> compound;
    std::vector<NbtValue> list;
    int listType = 0;

    const NbtValue* find(const std::string& key) const {
        for (const auto& [k, v] : compound)
            if (k == key) return &v;
        return nullptr;
    }
};

struct NbtParser {
    const std::uint8_t* p;
    const std::uint8_t* end;

    bool need(std::size_t n) const { return static_cast<std::size_t>(end - p) >= n; }

    std::uint8_t u8() { return need(1) ? *p++ : 0; }
    std::uint16_t u16() {
        if (!need(2)) { p = end; return 0; }
        std::uint16_t v = static_cast<std::uint16_t>((p[0] << 8) | p[1]); p += 2; return v;
    }
    std::int16_t i16() { return static_cast<std::int16_t>(u16()); }
    std::int32_t i32() {
        if (!need(4)) { p = end; return 0; }
        std::int32_t v;
        std::memcpy(&v, p, 4); v = __builtin_bswap32(v); p += 4; return v;
    }
    std::int64_t i64() {
        if (!need(8)) { p = end; return 0; }
        std::uint64_t v;
        std::memcpy(&v, p, 8);
        v = __builtin_bswap64(v); p += 8;
        return static_cast<std::int64_t>(v);
    }
    float f32() {
        std::uint32_t v = static_cast<std::uint32_t>(i32());
        float f; std::memcpy(&f, &v, 4); return f;
    }
    double f64() {
        std::uint64_t v = static_cast<std::uint64_t>(i64());
        double d; std::memcpy(&d, &v, 8); return d;
    }
    std::string str() {
        std::uint16_t n = u16();
        if (!need(n)) { p = end; return {}; }
        std::string s(reinterpret_cast<const char*>(p), n); p += n; return s;
    }

    NbtValue payload(int type) {
        NbtValue v; v.type = type;
        switch (type) {
            case 1: v.i64 = static_cast<std::int8_t>(u8()); break;
            case 2: v.i64 = i16(); break;
            case 3: v.i32 = i32(); break;
            case 4: v.i64 = i64(); break;
            case 5: v.f32 = f32(); break;
            case 6: v.f64 = f64(); break;
            case 7: { // byte array
                std::int32_t n = i32();
                if (n < 0 || !need(static_cast<std::size_t>(n))) { p = end; break; }
                v.bytes.assign(p, p + n); p += n; break;
            }
            case 8: v.str = str(); break;
            case 9: { // list
                int et = u8();
                std::int32_t n = i32();
                v.listType = et;
                if (n < 0 || n > 1 << 22) { p = end; break; }
                v.list.reserve(static_cast<std::size_t>(n));
                for (std::int32_t i = 0; i < n; ++i)
                    v.list.push_back(payload(et));
                break;
            }
            case 10: v = compoundPayload(); break;
            case 11: { // int array
                std::int32_t n = i32();
                if (n < 0 || !need(static_cast<std::size_t>(n) * 4)) { p = end; break; }
                v.intArray.reserve(n);
                for (std::int32_t i = 0; i < n; ++i) v.intArray.push_back(i32());
                break;
            }
            case 12: { // long array — skip
                std::int32_t n = i32();
                if (n < 0 || !need(static_cast<std::size_t>(n) * 8)) { p = end; break; }
                p += static_cast<std::size_t>(n) * 8; break;
            }
            default: break;
        }
        return v;
    }

    NbtValue compoundPayload() {
        NbtValue v; v.type = 10;
        while (need(3)) {
            int t = u8();
            if (t == 0) break;
            std::string name = str();
            NbtValue child = payload(t);
            v.compound.emplace_back(std::move(name), std::move(child));
        }
        return v;
    }
};

// gzopen/gzread decompress gzip transparently and also read plain
// files, so this returns the raw NBT byte stream either way.
std::string readFileBytes(const std::filesystem::path& file) {
    gzFile gz = gzopen(file.string().c_str(), "rb");
    if (gz) {
        std::string out;
        char buf[32768];
        int n;
        while ((n = gzread(gz, buf, sizeof(buf))) > 0)
            out.append(buf, static_cast<std::size_t>(n));
        gzclose(gz);
        return out;
    }
    FILE* f = std::fopen(file.string().c_str(), "rb");
    if (!f) return {};
    std::string out;
    char buf[32768];
    std::size_t n;
    while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0)
        out.append(buf, n);
    std::fclose(f);
    return out;
}

std::vector<std::int32_t> intList(const NbtValue* v) {
    std::vector<std::int32_t> out;
    if (!v) return out;
    if (v->type == 9) {
        for (const auto& e : v->list) out.push_back(e.i32);
    } else if (v->type == 11) {
        out = v->intArray;
    }
    return out;
}

std::uint16_t paletteBlockId(const std::string& name,
                             const block::Properties& props) {
    if (name.empty() || name == "minecraft:air" || name == "minecraft:cave_air" ||
        name == "minecraft:void_air" || name == "minecraft:structure_void" ||
        name == "minecraft:jigsaw" || name == "minecraft:structure_block")
        return 0;
    if (!block::Blocks::contains(name)) return 0;
    return static_cast<std::uint16_t>(
        block::Blocks::stateId(name, props));
}

// Reads a palette entry's "Properties" compound (string -> string).
block::Properties paletteProperties(const NbtValue& entry) {
    block::Properties props;
    const NbtValue* p = entry.find("Properties");
    if (!p || p->type != 10) return props;
    for (const auto& [k, v] : p->compound)
        if (v.type == 8) props[k] = v.str;
    return props;
}

// "k=v;k=v" (Blocks::stateKeyOf form) -> property map.
block::Properties propsFromStateKey(const std::string& key) {
    block::Properties props;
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

} // namespace

std::shared_ptr<StructureTemplate> StructureTemplate::load(const std::filesystem::path& file) {
    static std::mutex cacheMutex;
    static std::unordered_map<std::string, std::shared_ptr<StructureTemplate>> cache;
    const std::string key = file.string();
    {
        std::lock_guard<std::mutex> lock(cacheMutex);
        if (auto it = cache.find(key); it != cache.end()) return it->second;
    }

    auto tpl = std::make_shared<StructureTemplate>();
    const std::string raw = readFileBytes(file);
    if (raw.empty()) return nullptr;

    NbtParser parser{reinterpret_cast<const std::uint8_t*>(raw.data()),
                     reinterpret_cast<const std::uint8_t*>(raw.data()) + raw.size()};
    if (!parser.need(3)) return nullptr;
    int rootType = parser.u8();
    if (rootType != 10) return nullptr;
    parser.str(); // root name
    NbtValue root = parser.compoundPayload();

    // size = int list [x,y,z]
    const auto sz = intList(root.find("size"));
    if (sz.size() < 3) return nullptr;
    tpl->sizeX = sz[0]; tpl->sizeY = sz[1]; tpl->sizeZ = sz[2];

    // Appends one palette's block ids; `listVal` is a list of compounds
    // each holding a "Name" string.
    auto parsePalette = [](const NbtValue* listVal,
                           std::vector<std::uint16_t>& out) {
        if (!listVal || listVal->type != 9) return;
        for (const auto& entry : listVal->list) {
            if (entry.type != 10) continue;
            const NbtValue* nameV = entry.find("Name");
            if (!nameV || nameV->type != 8) continue;
            out.push_back(paletteBlockId(nameV->str, paletteProperties(entry)));
        }
    };
    if (const NbtValue* p = root.find("palette")) {
        std::vector<std::uint16_t> pal;
        parsePalette(p, pal);
        if (!pal.empty()) tpl->palettes.push_back(std::move(pal));
    }
    if (const NbtValue* ps = root.find("palettes")) {
        tpl->palettes.clear();
        if (ps->type == 9) {
            for (const auto& inner : ps->list) {
                std::vector<std::uint16_t> pal;
                parsePalette(&inner, pal);
                if (!pal.empty()) tpl->palettes.push_back(std::move(pal));
            }
        }
    }
    tpl->paletteCount = static_cast<int>(tpl->palettes.size());
    if (tpl->palettes.empty()) return nullptr;

    // blocks
    const NbtValue* blocksV = root.find("blocks");
    if (!blocksV || blocksV->type != 9) return nullptr;
    tpl->entries.reserve(blocksV->list.size());
    for (const auto& b : blocksV->list) {
        if (b.type != 10) continue;
        const auto pos = intList(b.find("pos"));
        const NbtValue* stateV = b.find("state");
        if (pos.size() < 3 || !stateV) continue;
        StructureTemplate::Entry e;
        e.x = static_cast<std::int16_t>(pos[0]);
        e.y = static_cast<std::int16_t>(pos[1]);
        e.z = static_cast<std::int16_t>(pos[2]);
        e.state = static_cast<std::uint16_t>(stateV->i32);
        // Block-entity data rides along in "nbt" — chests carry their
        // loot table there ("LootTable": "minecraft:chests/...").
        if (const NbtValue* nbt = b.find("nbt");
            nbt && nbt->type == 10) {
            if (const NbtValue* lt = nbt->find("LootTable");
                lt && lt->type == 8) {
                std::string table = lt->str;
                if (table.rfind("minecraft:", 0) == 0)
                    table = table.substr(10);
                e.lootTable = std::move(table);
            }
        }
        tpl->entries.push_back(e);
    }

    {
        std::lock_guard<std::mutex> lock(cacheMutex);
        cache[key] = tpl;
        if (cache.size() > 512) cache.clear();
    }
    return tpl;
}

void StructureTemplate::place(StructureContext& context,
                              int centerWX, int baseY, int centerWZ,
                              int rotation, int paletteIndex,
                              bool terrainMatch) const {
    if (entries.empty() || palettes.empty()) return;
    if (paletteIndex < 0 || paletteIndex >= static_cast<int>(palettes.size()))
        paletteIndex = 0;
    const auto& pal = palettes[static_cast<std::size_t>(paletteIndex)];

    // Rotate offsets about the template's horizontal centre so the
    // footprint stays centred on (centerWX, centerWZ) for any rotation.
    const double cx = sizeX / 2.0;
    const double cz = sizeZ / 2.0;
    const int rot = ((rotation % 4) + 4) % 4;

    const int minLX = 0, maxLX = context.width - 1;
    const int minLZ = 0, maxLZ = context.depth - 1;
    const int minLY = context.minY, maxLY = context.minY + context.height - 1;

    // Anchor the whole piece to ONE surface column (its centre). Java
    // village pieces pick a single ground height per StructurePiece —
    // per-column heightmap anchoring would make the quadrants of a house
    // sit at different y levels on uneven terrain.
    int anchorY = baseY;
    if (terrainMatch) {
        constexpr int kSeaLevel = 63;
        const int surfaceY = world::ChunkSerializer::surfaceYAfterCaves(
            context.worldSeed, centerWX, centerWZ);
        const int groundY = world::ChunkSerializer::surfaceYAfterCavesSolid(
            context.worldSeed, centerWX, centerWZ);
        // Skip the piece entirely when its anchor column is seabed —
        // Java never stamps village pieces on the ocean floor.
        if (groundY < kSeaLevel && surfaceY > groundY) return;
        anchorY = surfaceY;
    }

    for (const auto& e : entries) {
        if (e.state >= pal.size()) continue;
        std::uint16_t id = pal[e.state];
        if (id == 0) continue;

        // Java rotates BlockStates with the piece: recover the palette
        // entry's properties, rotate them, and resolve the rotated state.
        if (rot != 0) {
            const std::string key =
                block::Blocks::stateKeyOf(static_cast<block::BlockId>(id));
            if (!key.empty()) {
                const std::string name =
                    block::Blocks::getName(static_cast<block::BlockId>(id));
                block::Properties props = propsFromStateKey(key);
                const block::BlockClass* cls = block::blockClassFor(name);
                if (cls) props = cls->rotate(props, rot);
                id = static_cast<std::uint16_t>(block::Blocks::stateId(name, props));
            }
        }

        const double rx = e.x - cx;
        const double rz = e.z - cz;
        double ox = rx, oz = rz;
        switch (rot) {
            case 1: ox = -rz; oz = rx; break;
            case 2: ox = -rx; oz = -rz; break;
            case 3: ox = rz; oz = -rx; break;
            default: break;
        }
        // Round half UP (floor(x+0.5)), not lround's half-away-from-zero:
        // odd-sized templates give half-integer offsets, and lround would
        // skip offset 0 entirely — leaving a 1-block empty cross through
        // the structure's centre and splitting it into four quadrants.
        const int wx = centerWX + static_cast<int>(std::floor(ox + 0.5));
        const int wz = centerWZ + static_cast<int>(std::floor(oz + 0.5));
        int wy;
        if (terrainMatch) {
            wy = anchorY + e.y;
        } else {
            wy = baseY + e.y;
        }

        const int lx = wx - context.originX;
        const int lz = wz - context.originZ;
        if (lx < minLX || lx > maxLX || lz < minLZ || lz > maxLZ ||
            wy < minLY || wy > maxLY) continue;
        context.blocks[(static_cast<std::size_t>(wy - context.minY) * context.depth + lz) *
                           context.width + lx] = id;
        if (!e.lootTable.empty()) {
            ChestLoot::record(context.dimension, wx, wy, wz, e.lootTable);
        }
    }
}

} // namespace world::structure
