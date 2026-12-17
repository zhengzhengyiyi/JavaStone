#include "client/MinecraftClient.h"
#include "client/remote/RemoteControl.h"
#include "client/remote/RemoteControlServer.h"
#include "util/FrameProfiler.h"
#include "util/JavastonePak.h"
#include "util/Logger.h"
#include "client/IntegratedClient.h"
#include "block/Blocks.h"
#include "inventory/ItemRegistry.h"
#include "client/gui/InGameScreen.h"
#include "client/gui/LevelLoadingScreen.h"
#include "client/gui/MultiplayerScreen.h"
#include "client/gui/SingleplayerScreen.h"
#include "client/gui/SplashScreen.h"
#include "client/gui/screen/ConnectScreen.h"
#include "client/gui/screen/ingame/AbstractInventoryScreen.h"
#include "audio/AudioSystem.h"
#include "network/PacketRegistry.h"
#include "render/GameRenderer.h"
#include "render/Renderer.h"
#include "render/Window.h"
#include "resource/ResourceReloadMonitor.h"
#include "util/Random.h"
#include "util/text/TranslationStorage.h"
#include "world/ChunkDistance.h"
#include "world/LootTables.h"
#include "world/RecipeManager.h"
#include "world/WorldGenProgress.h"
#include "server/advancement/AdvancementManager.h"
#include "server/command/GameRule.h"
#include "world/WorldSaveHandler.h"
#include "world/ChestLoot.h"
#include "world/gen/BiomeRegistry.h"
#include "world/ChunkSerializer.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <future>
#include <iostream>
#include <thread>
#include <utility>
#include <vector>

#if defined(__APPLE__)
#include <OpenGL/gl3.h>
#include <mach/mach.h>
#elif defined(_WIN32)
#include <windows.h>
#include <psapi.h>
#include <GL/glew.h>
#elif defined(__linux__)
#include <unistd.h>
#include <GL/glew.h>
#endif

namespace Client {
namespace {

using Audio::AudioSystem;

std::uint64_t residentMemoryBytes() {
#if defined(__APPLE__)
	mach_task_basic_info_data_t info{};
	mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;
	if (task_info(mach_task_self(), MACH_TASK_BASIC_INFO,
				  reinterpret_cast<task_info_t>(&info), &count) == KERN_SUCCESS) {
		return static_cast<std::uint64_t>(info.resident_size);
	}
#elif defined(_WIN32)
	PROCESS_MEMORY_COUNTERS counters{};
	counters.cb = sizeof(counters);
	if (GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof(counters))) {
		return static_cast<std::uint64_t>(counters.WorkingSetSize);
	}
#elif defined(__linux__)
	std::ifstream statm("/proc/self/statm");
	std::uint64_t totalPages = 0;
	std::uint64_t residentPages = 0;
	if (statm >> totalPages >> residentPages) {
		const long pageSize = sysconf(_SC_PAGESIZE);
		if (pageSize > 0) return residentPages * static_cast<std::uint64_t>(pageSize);
	}
#endif
	return 0;
}

struct SafeSpawnPoint {
    int x = 0;
    int y = 0;
    int z = 0;
    bool found = false;
};

// Java MoreOptionsDialog.getGeneratorOptions seed parsing, shared by the
// Overworld and Nether seed fields:
//   valid non-zero long → parsed directly
//   anything else (incl. "0" and unparseable text) → String.hashCode()
std::int64_t parseWorldSeedText(const std::string& text) {
    try {
        std::size_t parsedLength = 0;
        const std::int64_t seedVal = std::stoll(text, &parsedLength);
        if (parsedLength == text.size() && seedVal != 0) return seedVal;
    } catch (...) {
    }
    // Non-numeric/overflow/"0": Java String.hashCode() —
    // s[0]*31^(n-1) + ... (signed 32-bit overflow).
    std::int32_t hash = 0;
    for (unsigned char c : text) {
        hash = hash * 31 + static_cast<std::int32_t>(c);
    }
    return static_cast<std::int64_t>(hash);
}

// Port of Java ServerWorld.init() + OverworldDimension.getTopSpawningBlockPosition:
// scan columns in expanding rings around the spawn point for dry land whose
// surface is natural ground, with two passable blocks above for the player's body.
SafeSpawnPoint findSafeSpawnPoint(const network::WorldSnapshot& snapshot,
                                  int centerX, int centerZ) {
    SafeSpawnPoint result;
    if (!snapshot.isValid()) return result;

    const int minY = snapshot.minY;
    const int topY = snapshot.minY + snapshot.height;
    const auto defAt = [&](int worldX, int y, int worldZ) -> const block::BlockDefinition& {
        return block::Blocks::fromRawId(
            snapshot.getBlock(worldX - snapshot.originX, y, worldZ - snapshot.originZ));
    };
    const auto passableAt = [&](int worldX, int y, int worldZ) {
        const auto& def = defAt(worldX, y, worldZ);
        return !def.solid && !def.fluid;
    };
    const auto groundLike = [](const block::BlockDefinition& def) {
        if (def.naturalDirt || def.naturalStone) return true;
        return def.name.find("sand") != std::string::npos ||
               def.name.find("gravel") != std::string::npos ||
               def.name.find("snow") != std::string::npos;
    };
    // Returns the feet Y (surface block Y + 1) or -1.
    const auto columnSpawnY = [&](int worldX, int worldZ, bool requireGroundLike) -> int {
        int topSolid = -1;
        for (int y = topY - 1; y >= minY; --y) {
            const auto& def = defAt(worldX, y, worldZ);
            if (def.solid && !def.fluid) { topSolid = y; break; }
        }
        if (topSolid < 0) return -1;
        // Java rejects columns where WORLD_SURFACE is above OCEAN_FLOOR,
        // i.e. fluid sitting on top of the ground (ocean, river, pool).
        for (int y = topSolid + 1; y < topY; ++y) {
            if (defAt(worldX, y, worldZ).fluid) return -1;
        }
        // Surface material sits within a few blocks of the heightmap —
        // bounding the walk keeps the scan on the surface instead of
        // descending through cover into caves.
        const int floor = std::max(minY + 1, topSolid - 8);
        for (int y = topSolid; y >= floor; --y) {
            const auto& def = defAt(worldX, y, worldZ);
            if (!def.solid || def.fluid) continue;
            if (requireGroundLike && !groundLike(def)) continue;
            if (!passableAt(worldX, y + 1, worldZ) || !passableAt(worldX, y + 2, worldZ)) continue;
            return y + 1;
        }
        return -1;
    };

    const int minWX = snapshot.originX;
    const int maxWX = snapshot.originX + snapshot.width - 1;
    const int minWZ = snapshot.originZ;
    const int maxWZ = snapshot.originZ + snapshot.depth - 1;
    const auto clampX = [&](int v) { return std::max(minWX, std::min(maxWX, v)); };
    const auto clampZ = [&](int v) { return std::max(minWZ, std::min(maxWZ, v)); };

    // Java spirals up to 1024 chunk offsets within +/-16 of the spawn chunk;
    // our initial snapshot only covers a few chunks, so ring-search the area.
    for (int pass = 0; pass < 2 && !result.found; ++pass) {
        const bool requireGroundLike = pass == 0;
        for (int ring = 0; ring <= 15 && !result.found; ++ring) {
            for (int dx = -ring; dx <= ring && !result.found; ++dx) {
                for (int dz = -ring; dz <= ring && !result.found; ++dz) {
                    if (std::max(std::abs(dx), std::abs(dz)) != ring) continue;
                    const int wx = clampX(centerX + dx);
                    const int wz = clampZ(centerZ + dz);
                    const int feetY = columnSpawnY(wx, wz, requireGroundLike);
                    if (feetY < 0) continue;
                    result.x = wx;
                    result.y = feetY;
                    result.z = wz;
                    result.found = true;
                }
            }
        }
    }
    return result;
}

// New-world spawn search with no fixed range: spiral chunk offsets outward
// from the spawn chunk like Java ServerWorld.init, but keep expanding until
// a safe column exists. Chunks whose biome map is entirely ocean/river are
// rejected cheaply before paying for block generation, so even a spawn
// inside a huge ocean keeps scanning until it reaches land.
SafeSpawnPoint findSafeSpawnPointStreaming(
    world::WorldSaveHandler& saveHandler, std::int64_t worldSeed,
    int centerChunkX, int centerChunkZ, world::Dimension dimension) {
    SafeSpawnPoint result;
    for (int radius = 0; radius <= 256 && !result.found; ++radius) {
        for (int dx = -radius; dx <= radius && !result.found; ++dx) {
            for (int dz = -radius; dz <= radius; ++dz) {
                if (std::max(std::abs(dx), std::abs(dz)) != radius) continue;
                const int cx = centerChunkX + dx;
                const int cz = centerChunkZ + dz;

                const auto biomes = world::ChunkSerializer::generateBiomeMap(
                    worldSeed, cx * 16, cz * 16, 16, 16);
                bool allWater = biomes.size() == 256;
                for (std::uint8_t raw : biomes) {
                    const std::string& name =
                        world::gen::BiomeRegistry::fromRawId(raw).name;
                    if (name.find("ocean") == std::string::npos &&
                        name.find("river") == std::string::npos) {
                        allWater = false;
                        break;
                    }
                }
                if (allWater) continue;

                network::WorldSnapshot chunkSnap;
                chunkSnap.originX = cx * 16;
                chunkSnap.originZ = cz * 16;
                chunkSnap.minY = 0;
                chunkSnap.width = 16;
                chunkSnap.depth = 16;
                chunkSnap.height = 256;
                chunkSnap.blocks.assign(
                    static_cast<std::size_t>(16) * 16 * 256, 0);
                chunkSnap.biomes.assign(256, 0);
                if (!saveHandler.loadOrGenerateChunks(
                        chunkSnap, worldSeed, cx, cz, 0, false, {}, dimension))
                    continue;

                const SafeSpawnPoint hit = findSafeSpawnPoint(
                    chunkSnap, cx * 16 + 8, cz * 16 + 8);
                if (hit.found) result = hit;
            }
        }
    }
    return result;
}

// Java BonusChestFeature + MinecraftServer.setupSpawn: on world creation
// with the bonus-chest option, one chest ringed by torches is placed at a
// shuffled column inside the spawn chunk, carrying the
// chests/spawn_bonus_chest loot table. Runs against the just-generated
// spawn chunk's saved region data so the chest persists with the world.
void placeSpawnBonusChest(world::WorldSaveHandler& saveHandler,
                          int chunkX, int chunkZ, world::Dimension dimension,
                          std::int64_t worldSeed) {
    network::WorldSnapshot snap;
    snap.originX = chunkX * 16;
    snap.originZ = chunkZ * 16;
    snap.minY = 0;
    snap.width = 16;
    snap.depth = 16;
    snap.height = 256;
    snap.blocks.assign(static_cast<std::size_t>(16) * 16 * 256, 0);
    snap.biomes.assign(256, 0);
    snap.loadedChunks.assign(1, 0);
    if (!saveHandler.loadChunk(snap, chunkX, chunkZ, dimension)) return;

    const auto cellAt = [&](int lx, int y, int lz) -> std::uint16_t {
        return snap.blocks[(static_cast<std::size_t>(y) * 16 + lz) * 16 + lx];
    };
    const auto isAir = [](std::uint16_t id) { return id == 0; };
    // MOTION_BLOCKING_NO_LEAVES: solid or fluid, not leaves.
    const auto isMbnl = [](std::uint16_t id) {
        const auto& def = block::Blocks::fromRawId(id);
        return (def.solid || def.fluid) &&
               def.name.find("_leaves") == std::string::npos;
    };
    const auto isSolid = [](std::uint16_t id) {
        const auto& def = block::Blocks::fromRawId(id);
        return def.solid && !def.fluid;
    };

    // Java shuffles the 16x16 column order, then takes the first column
    // whose heightmap cell can hold the chest.
    int xs[16], zs[16];
    for (int i = 0; i < 16; ++i) { xs[i] = i; zs[i] = i; }
    Random rng(static_cast<std::int64_t>(
        static_cast<std::int64_t>(chunkX) * 341873128712LL +
        static_cast<std::int64_t>(chunkZ) * 132897987541LL +
        static_cast<std::uint32_t>(chunkX >> 8)));
    for (int i = 15; i > 0; --i) {
        const int j = rng.nextInt(i + 1);
        std::swap(xs[i], xs[j]);
        std::swap(zs[i], zs[j]);
    }
    static const int kDX[4] = {1, -1, 0, 0};
    static const int kDZ[4] = {0, 0, 1, -1};
    const std::uint16_t chestId = static_cast<std::uint16_t>(
        block::Blocks::stateId("minecraft:chest", {}));
    const std::uint16_t torchId = static_cast<std::uint16_t>(
        block::Blocks::stateId("minecraft:torch", {{"facing", "up"}}));

    bool placed = false;
    for (int xi = 0; xi < 16 && !placed; ++xi) {
        for (int zi = 0; zi < 16 && !placed; ++zi) {
            const int lx = xs[xi], lz = zs[zi];
            int topSolid = -1;
            for (int y = 255; y >= 0; --y) {
                if (isMbnl(cellAt(lx, y, lz))) { topSolid = y; break; }
            }
            if (topSolid < 0 || topSolid + 1 >= 256) continue;
            const int y = topSolid + 1;
            // Java: skip when the placement cell is a solid non-air block.
            if (!isAir(cellAt(lx, y, lz)) && isSolid(cellAt(lx, y, lz)))
                continue;
            snap.blocks[(static_cast<std::size_t>(y) * 16 + lz) * 16 + lx] = chestId;
            for (int d = 0; d < 4; ++d) {
                const int tx = lx + kDX[d], tz = lz + kDZ[d];
                if (tx < 0 || tx >= 16 || tz < 0 || tz >= 16) continue;
                if (isAir(cellAt(tx, y, tz)) && isSolid(cellAt(tx, y - 1, tz)))
                    snap.blocks[(static_cast<std::size_t>(y) * 16 + tz) * 16 + tx] = torchId;
            }
            const int wx = chunkX * 16 + lx;
            const int wz = chunkZ * 16 + lz;
            world::ChestLoot::record(static_cast<int>(dimension), wx, y, wz,
                                     "chests/spawn_bonus_chest", worldSeed);
            placed = true;
        }
    }
    if (!placed) return;
    snap.loadedChunks[0] = 1;
    if (!saveHandler.saveChunks(snap, 0, dimension)) {
        ::util::Logger::warn("World", "Failed to save bonus chest chunk");
    }
}

}

MinecraftClient::MinecraftClient(MainArguments arguments) 
    : arguments_(std::move(arguments)), gameOptions_(arguments_.gameDirectory) {
    // Load game options on startup
    gameOptions_.load();

    // Mirror logs into <gameDir>/minecraft/logs/javastone.log.
    util::Logger::setLogFile(util::javastoneDir(arguments_.gameDirectory) / "logs" / "javastone.log");

    // Keep the offline-mode name stable: prefer a value persisted in
    // options.txt, otherwise persist the generated default once.
    if (!arguments_.usernameFromArgs) {
        if (!gameOptions_.playerName.empty()) {
            arguments_.username = gameOptions_.playerName;
        } else {
            gameOptions_.playerName = arguments_.username;
        }
    }
    // Java MinecraftClient logs the resolved session name on startup.
    ::util::Logger::info("Client", "Setting user: " + arguments_.username);

    // Initialize audio system and music tracker
    auto audioSystem = std::make_shared<Audio::SimpleAudioSystem>();
    audioSystem->setMusicVolume(gameOptions_.musicVolume);
    musicTracker_ = std::make_shared<MusicTracker>(audioSystem);
    
    // Don't force immediate playback - let the tracker handle it naturally
}

MinecraftClient::~MinecraftClient() {
}

void MinecraftClient::run() {
	const int width = arguments_.fullscreen
		? arguments_.fullscreenWidth.value_or(0)
		: arguments_.width;
	const int height = arguments_.fullscreen
		? arguments_.fullscreenHeight.value_or(0)
		: arguments_.height;
	Render::Window window(width, height, "JavaStone", arguments_.fullscreen);
	window.setVSync(gameOptions_.vsync);
	Render::Renderer renderer;

	initialize();

	remoteQuitHook_ = [&window] { window.requestClose(); };

	// --remote-control: open the localhost script/agent channel before any
	// world loads so controllers can connect at any point (title screen,
	// singleplayer, multiplayer). Commands only take effect inside
	// InGameScreen::tick.
	if (arguments_.remoteControl) {
		remoteControl_ = std::make_unique<client::remote::RemoteControlServer>();
		if (remoteControl_->start(arguments_.remoteControlPort)) {
			client::remote::installServer(remoteControl_.get());
			::util::Logger::info("RemoteControl",
				"script control listening on 127.0.0.1:" +
				std::to_string(remoteControl_->port()));
		} else {
			::util::Logger::warn("RemoteControl",
				"failed to bind 127.0.0.1:" +
				std::to_string(arguments_.remoteControlPort) +
				" — continuing without remote control");
			remoteControl_.reset();
		}
	}

	const auto jsDir = util::javastoneDir(arguments_.gameDirectory);
	std::filesystem::path assetRoot;
	if (arguments_.assetsDirectory) assetRoot = *arguments_.assetsDirectory;
	else if (std::filesystem::exists(jsDir / "assets")) assetRoot = jsDir / "assets";
	else assetRoot = arguments_.gameDirectory / "assets";
	assetRoot_ = assetRoot;

	// The splash screen and its task monitor go up before any loading work
	// so the window shows real startup progress instead of a fixed timer.
	// Task names mirror the steps Java's loading overlay covers while the
	// datapack/resource reload runs on worker executors.
	auto startupMonitor = std::make_shared<Resource::StartupTaskMonitor>();
	startupMonitor->addTask("Initializing renderer");
	startupMonitor->addTask("Registering blocks");
	startupMonitor->addTask("Registering items");
	startupMonitor->addTask("Loading loot tables");
	startupMonitor->addTask("Indexing recipes");
	startupMonitor->addTask("Loading language");
	startupMonitor->addTask("Registering packets");
	setOverlay(std::make_shared<Gui::SplashScreen>(
		this,
		startupMonitor,
		[this]() {
			// This callback is called when reload is complete
			splashScreenCompleted_ = true;
		},
		true  // Enable fade effect for smooth transition
	));

	// CPU-bound registry/datapack loading runs on a worker thread while the
	// splash renders each frame — the same split Java uses (workers prepare,
	// render thread applies). The renderer's GL init stays on the main
	// thread and runs as the first monitored task inside the loop below.
	std::thread startupWorker([this, assetRoot, startupMonitor]() {
		const auto runTask = [&](const char* name, auto&& fn) {
			startupMonitor->beginTask(name);
			try {
				fn();
			} catch (const std::exception& e) {
				::util::Logger::error("Startup",
					std::string(name) + " failed: " + e.what());
			}
			startupMonitor->endTask(name);
		};
		// Must be called before any world generation so block names like
		// oak_log are registered and ChunkSerializer can look them up.
		runTask("Registering blocks", [&] {
			block::Blocks::initialize(assetRoot / "minecraft" / "blockstates");
		});
		runTask("Registering items", [&] {
			inventory::ItemRegistry::initialize(assetRoot);
		});
		runTask("Loading loot tables", [&] {
			world::LootTables::initialize(assetRoot);
		});
		runTask("Indexing recipes", [&] {
			world::RecipeManager::initialize(assetRoot);
		});
		runTask("Loading advancements", [&] {
			server::advancement::AdvancementManager::initialize(assetRoot);
		});
		runTask("Loading language", [&] {
			translationStorage_ = std::make_shared<Texts::TranslationStorage>();
			translationStorage_->load(assetRoot, "en_us");
			Texts::I18n::setStorage(translationStorage_);
		});
		// Packet registry must be ready before any network traffic
		// (including multiplayer Direct Connect from the title screen).
		runTask("Registering packets", [&] {
			network::initializePacketRegistry();
		});
	});

	performanceSampleTime_ = std::chrono::steady_clock::now();
	memoryMegabytes_ = residentMemoryBytes() / (1024 * 1024);
	bool rendererReady = false;
	// Don't show title screen here - let splash screen show it when complete
	bool wasMouseDown = false;
	bool wasRightMouseDown = false;
	bool wasMiddleMouseDown = false;
	constexpr auto tickInterval = std::chrono::milliseconds(50);
	auto previousTickTime = std::chrono::steady_clock::now();
	auto tickAccumulator = std::chrono::steady_clock::duration::zero();
	auto frameDeadline = std::chrono::steady_clock::now();

	while (!window.shouldClose()) {
		auto& profiler = util::FrameProfiler::instance();
		// GL bootstrap must run on the render thread; it is the first
		// monitored startup task so the splash covers it like the rest.
		if (!rendererReady) {
			startupMonitor->beginTask("Initializing renderer");
			try {
				renderer.initialize(assetRoot);
				window.getFramebufferSize(screenWidth_, screenHeight_);
				drawContext_ = renderer.createDrawContext();
			} catch (const std::exception& e) {
				::util::Logger::error("Startup",
					std::string("Initializing renderer failed: ") + e.what());
			}
			startupMonitor->endTask("Initializing renderer");
			rendererReady = true;
		}

		// Drain any deferred screen transition from the previous frame.
		// This avoids destroying the screen that owns the currently-executing callback.
		// Java MinecraftClient.run: profiler "scheduledExecutables" wraps runTasks.
		profiler.push("scheduledExecutables");
		if (pendingScreenAction_) {
			auto action = std::move(pendingScreenAction_);
			pendingScreenAction_ = nullptr;
			try {
				action();
			} catch (const std::exception& e) {
				::util::Logger::error("Client", std::string("pendingScreenAction threw: ") + e.what());
				throw;
			}
		}
		profiler.pop();

		// TODO: MAIN LOOP
		// CRASH REPORT FIRST
		window.pollEvents();		int framebufferWidth = 0;
		int framebufferHeight = 0;
		window.getFramebufferSize(framebufferWidth, framebufferHeight);
		int windowWidth = 0;
		int windowHeight = 0;
		window.getWindowSize(windowWidth, windowHeight);
		if (framebufferWidth != screenWidth_ || framebufferHeight != screenHeight_) {
			screenWidth_ = framebufferWidth;
			screenHeight_ = framebufferHeight;
			if (currentScreen_) currentScreen_->resize(screenWidth_, screenHeight_);
		}
		double mouseX = 0.0;
		double mouseY = 0.0;
		window.getCursorPosition(mouseX, mouseY);
		if (windowWidth > 0) mouseX *= static_cast<double>(framebufferWidth) / windowWidth;
		if (windowHeight > 0) mouseY *= static_cast<double>(framebufferHeight) / windowHeight;
		mouseX_ = mouseX;
		mouseY_ = mouseY;
		const auto activeScreen = currentScreen_;
		const double scrollDelta = window.consumeScrollDelta();
		if (activeScreen) {
			if (scrollDelta != 0.0) activeScreen->mouseScrolled(scrollDelta);
			activeScreen->mouseMoved(mouseX, mouseY);
			const bool mouseDown = window.isMouseButtonDown(GLFW_MOUSE_BUTTON_LEFT);
			const bool rightMouseDown = window.isMouseButtonDown(GLFW_MOUSE_BUTTON_RIGHT);
			if (mouseDown && !wasMouseDown) activeScreen->mouseClicked(mouseX, mouseY, 0);
			if (!mouseDown && wasMouseDown) activeScreen->mouseReleased(mouseX, mouseY, 0);
			if (rightMouseDown && !wasRightMouseDown) activeScreen->mouseClicked(mouseX, mouseY, 1);
			if (!rightMouseDown && wasRightMouseDown) activeScreen->mouseReleased(mouseX, mouseY, 1);
			const bool middleMouseDown = window.isMouseButtonDown(GLFW_MOUSE_BUTTON_MIDDLE);
			if (middleMouseDown && !wasMiddleMouseDown) activeScreen->mouseClicked(mouseX, mouseY, 2);
			if (!middleMouseDown && wasMiddleMouseDown) activeScreen->mouseReleased(mouseX, mouseY, 2);
			wasMiddleMouseDown = middleMouseDown;
			wasMouseDown = mouseDown;
			wasRightMouseDown = rightMouseDown;
			for (const int key : window.consumeKeyPresses()) activeScreen->keyPressed(key);
			for (const char character : window.consumeCharacterInput()) activeScreen->charTyped(character);
		}
		const auto currentTickTime = std::chrono::steady_clock::now();
		auto elapsed = currentTickTime - previousTickTime;
		previousTickTime = currentTickTime;
		elapsed = std::min(elapsed, std::chrono::duration_cast<decltype(elapsed)>(std::chrono::milliseconds(250)));
		tickAccumulator += elapsed;
		// Java MinecraftClient.run: "tick" wraps the catch-up loop;
		// visit("clientTick") marks each simulated tick inside it.
		profiler.push("tick");
		while (tickAccumulator >= tickInterval) {
			profiler.visit("clientTick");
			try {
				tick();
			} catch (const std::exception& e) {
				::util::Logger::error("Client", std::string("tick threw: ") + e.what());
				throw;
			}
			tickAccumulator -= tickInterval;
		}
		profiler.pop();

		// Java: "sound" wraps soundManager.updateListenerPosition — we have
		// no positional audio, so the section stays ~0 like vanilla's.
		profiler.push("sound");
		profiler.pop();

		// Java: "render" wraps clear+beginWrite+display state; the
		// gameRenderer/toasts/fpsPie swaps then become ROOT sections
		// (ProfilerSystem.swap pops "render" — same as vanilla).
		profiler.push("render");
		renderer.clear();
		renderer.beginGui(screenWidth_, screenHeight_);
		profiler.push("display");
		profiler.pop();
		profiler.swap("gameRenderer");
		try {
			render();
		} catch (const std::exception& e) {
			::util::Logger::error("Client", std::string("render threw: ") + e.what());
			throw;
		}
		profiler.swap("toasts");
		profiler.pop();  // "toasts" (no toast manager — ~0 like vanilla)
		// Java drawProfilerResults: the pie + FPS graph draw inside "fpsPie".
		if (const auto inGame = activeInGameScreen_.lock();
		    inGame && inGame->profilerChartsVisible()) {
			profiler.push("fpsPie");
			inGame->renderProfilerCharts(drawContext_);
			profiler.pop();
		}
		profiler.push("blit");
		renderer.flushGui();

		// JS_SCREENSHOT=<file.ppm> JS_SCREENSHOT_FRAME=<n>: dump the
		// framebuffer on frame n for automated render debugging.
		static int shotFrame = 0;
		if (const char* shotPath = std::getenv("JS_SCREENSHOT")) {
			static const int shotTarget = [] {
				if (const char* f = std::getenv("JS_SCREENSHOT_FRAME"))
					return std::atoi(f);
				return 300;
			}();
			if (++shotFrame == shotTarget && screenWidth_ > 0 && screenHeight_ > 0) {
				std::vector<unsigned char> pixels(
					static_cast<std::size_t>(screenWidth_) * screenHeight_ * 4);
				glReadPixels(0, 0, screenWidth_, screenHeight_,
				             GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
				std::ofstream out(shotPath, std::ios::binary);
				out << "P6\n" << screenWidth_ << " " << screenHeight_ << "\n255\n";
				for (int y = screenHeight_ - 1; y >= 0; --y) {
					for (int x = 0; x < screenWidth_; ++x) {
						const unsigned char* p = &pixels[
							(static_cast<std::size_t>(y) * screenWidth_ + x) * 4];
						out.put(static_cast<char>(p[0]));
						out.put(static_cast<char>(p[1]));
						out.put(static_cast<char>(p[2]));
					}
				}
				::util::Logger::info("Client", "screenshot written to " +
				                     std::string(shotPath));
			}
		}
		profiler.swap("updateDisplay");
		window.swapBuffers();

		// Frame pacing: honor gameOptions_.maxFps (<=0 means uncapped). Sleep
		// until ~0.5ms before the deadline, then spin the remainder so the
		// cap is accurate despite sleep granularity. Java's "yield" section.
		profiler.swap("yield");
		if (gameOptions_.maxFps > 0) {
			const auto frameDuration =
				std::chrono::nanoseconds(1000000000LL / gameOptions_.maxFps);
			const auto now = std::chrono::steady_clock::now();
			if (now < frameDeadline) {
				std::this_thread::sleep_until(
					frameDeadline - std::chrono::microseconds(500));
				while (std::chrono::steady_clock::now() < frameDeadline)
					std::this_thread::yield();
			}
			frameDeadline = std::max(now, frameDeadline) + frameDuration;
		}
		profiler.pop();  // "yield"
		// Java's fpsUpdate section (fps counter bookkeeping) — ~0 here since
		// our FPS sampling lives inside the screen render.
		profiler.push("fpsUpdate");
		profiler.pop();

		// Show title screen after splash completes
		if (splashScreenCompleted_ && !currentScreen_) {
			splashScreenCompleted_ = false;
			// Clear overlay safely
			overlay_ = nullptr;
			// JS_AUTO_WORLD=<save dir name> skips the menus and loads the
			// world directly — used for automated render debugging.
			if (const char* autoWorld = std::getenv("JS_AUTO_WORLD")) {
				showInGameScreen(window, 0, 0.0, 80.0, 0.0, "", "", autoWorld);
			} else {
				showTitleScreen(window);
			}
		}
	}

	if (startupWorker.joinable()) startupWorker.join();
	openScreen(nullptr);
	renderer.shutdown();
	shutdown();
}

void MinecraftClient::initialize() {
	// Ensure minecraft directory exists
	const std::filesystem::path jsDir = util::javastoneDir(arguments_.gameDirectory);
	if (!std::filesystem::exists(jsDir)) {
		std::filesystem::create_directories(jsDir);
	}
	
	// Don't create splash screen here - do it after renderer is initialized
}

void MinecraftClient::tick() {
	if (currentScreen_) currentScreen_->tick();
	// When no world is loaded, service() never runs — pump the remote queue
	// here so ping/help/quit still answer and stale inputs get released.
	if (remoteControl_) remoteControl_->serviceMenu(remoteQuitHook_);
	// Non-pausing screens (inventory) keep the world simulating behind them.
	if (const auto inGame = activeInGameScreen_.lock()) {
		if (currentScreen_.get() != inGame.get() &&
			(!currentScreen_ || !currentScreen_->pausesGame())) {
			inGame->tick();
		}
		inGame->setClientViewDistance(gameOptions_.viewDistance);
	}
	
	// Update music tracker
	if (musicTracker_) {
		// Set music type based on current screen
		// For now, default to MENU music (will be enhanced when we have more screens)
		musicTracker_->setCurrentType(MusicType::MENU);
		musicTracker_->tick();
	}
}

void MinecraftClient::render() {
	// Render overlay first if it exists
	if (overlay_) {
		overlay_->render(drawContext_, mouseX_, mouseY_, 0.0f);
		// If overlay is active, don't render anything else including debug info
		return;
	}

	// If the current screen is not the in-game screen itself (e.g. the pause
	// menu is open), render the world behind it first so the semi-transparent
	// overlay shows terrain.
	if (currentScreen_) {
		const auto inGame = activeInGameScreen_.lock();
		if (inGame && inGame != currentScreen_) {
			inGame->renderWorld();
		}
		currentScreen_->render(drawContext_, mouseX_, mouseY_);
	}

	++framesInSample_;
	const auto now = std::chrono::steady_clock::now();
	const auto sampleDuration = now - performanceSampleTime_;
	if (sampleDuration >= std::chrono::seconds(1)) {
		const double seconds = std::chrono::duration<double>(sampleDuration).count();
		fps_ = static_cast<unsigned int>(framesInSample_ / seconds);
		framesInSample_ = 0;
		performanceSampleTime_ = now;
		memoryMegabytes_ = residentMemoryBytes() / (1024 * 1024);
	}

	// The in-game screen's F3 debug HUD carries this info itself — skip the
	// always-on box while it's up to avoid overlapping text.
	const bool showPerfOverlay = !currentScreen_ || currentScreen_->showsPerformanceOverlay();
	if (showPerfOverlay) {
		const std::string fpsText = "FPS: " + std::to_string(fps_);
		const std::string memoryText = "MEM: " + std::to_string(memoryMegabytes_) + " MB";
		const int debugTextWidth = std::max(
			drawContext_.textWidth ? drawContext_.textWidth(fpsText, 2) : static_cast<int>(fpsText.size()) * 12,
			drawContext_.textWidth ? drawContext_.textWidth(memoryText, 2) : static_cast<int>(memoryText.size()) * 12);
		if (drawContext_.fill) drawContext_.fill(8, 32, debugTextWidth + 16, 48, 0x99000000u);
		if (drawContext_.text) {
			drawContext_.text(fpsText, 14, 34, 0xffffffffu, false, 2);
			drawContext_.text(memoryText, 14, 54, 0xffffffffu, false, 2);
		}
	}
}

void MinecraftClient::shutdown() {
    if (remoteControl_) {
        client::remote::uninstallServer();
        remoteControl_->stop();
        remoteControl_.reset();
    }
    // Save game options before exit
    try {
        gameOptions_.save();
    } catch (const std::exception& e) {
        // Log error but don't crash - this is during shutdown
        ::util::Logger::error("Client", "Failed to save game options: " + std::string(e.what()));
    }
}

void MinecraftClient::openScreen(std::shared_ptr<Gui::Screen> screen) {
	if (currentScreen_) currentScreen_->removed();
	// Java threads options.advancedItemTooltips into every
	// ItemStack.getTooltip call as a TooltipContext; apply it to inventory
	// screens as they open (F3+H / options toggle takes effect immediately).
	if (auto inventoryScreen = std::dynamic_pointer_cast<
	        Gui::Screens::InGame::AbstractInventoryScreen>(screen)) {
		inventoryScreen->setTooltipContext(
			&client::item::tooltipContextFor(gameOptions_.advancedItemTooltips));
	}
	currentScreen_ = std::move(screen);
	if (currentScreen_) currentScreen_->init(screenWidth_, screenHeight_);
}

void MinecraftClient::scheduleScreen(std::function<void()> action) {
	pendingScreenAction_ = std::move(action);
}

std::shared_ptr<Gui::Screen> MinecraftClient::getCurrentScreen() const {
	return currentScreen_;
}

void MinecraftClient::setOverlay(std::shared_ptr<Gui::Overlay> overlay) {
	overlay_ = std::move(overlay);
}

std::shared_ptr<Gui::Overlay> MinecraftClient::getOverlay() const {
	return overlay_;
}

void MinecraftClient::showTitleScreen(Render::Window& window) {
	activeInGameScreen_.reset();
	auto titleScreen = std::make_shared<Gui::TitleScreen>([this, &window](Gui::TitleScreen::Action action) {
		if (action == Gui::TitleScreen::Action::Quit) {
			window.requestClose();
		} else if (action == Gui::TitleScreen::Action::Options) {
			auto settingsScreen = std::make_shared<Gui::SettingsScreen>(gameOptions_, [this, &window] {
				showTitleScreen(window);
			}, [this](std::shared_ptr<Gui::Screen> screen) {
				openScreen(screen);
			}, musicTracker_.get(), [&window](bool enabled) {
				window.setVSync(enabled);
			});
			openScreen(settingsScreen);
		} else if (action == Gui::TitleScreen::Action::Singleplayer) {
			auto singleplayerScreen = std::make_shared<Gui::SingleplayerScreen>(
				[this, &window] {
					// Back handler - return to title screen
					showTitleScreen(window);
				},
				[this, &window](const Gui::LevelSummary& level) {
					// Open the loading screen, then enter the world when done.
					// Deferred: this lambda is owned by SingleplayerScreen; openScreen
					// would destroy it mid-execution.
					scheduleScreen([this, &window, level]() {
						// Java startIntegratedServer: world prep (level.dat read,
						// chunk load/generate, safe-spawn search) runs while
						// LevelLoadingScreen renders live chunk progress.
						auto tracker = std::make_shared<world::WorldGenProgressTracker>();
						std::shared_future<PreparedWorldJoin> future =
							std::async(std::launch::async, [this, level, tracker]() {
								return prepareWorldJoin(0, 0.0, 80.0, 0.0,
								                        level.name, level.gameMode,
								                        level.levelId, tracker.get());
							}).share();
						auto loadingScreen = std::make_shared<Gui::LevelLoadingScreen>(
							[this, &window, future]() {
								auto prepared = future.get();
								if (!prepared.snapshot) {
									showTitleScreen(window);
									return;
								}
								showPreparedWorldScreen(window, std::move(prepared));
							},
							Gui::LevelLoadingScreen::Reason::LOAD_WORLD,
							level.name,
							level.gameMode,
							0,
							tracker,
							[future]() {
								return future.wait_for(std::chrono::seconds(0)) ==
								       std::future_status::ready;
							}
						);
						openScreen(loadingScreen);
					});
				},
				[this](std::shared_ptr<Gui::Screen> screen) {
					// Open screen handler - open a new screen
					openScreen(screen);
				},
				[this, &window](const world::WorldCreationOptions& creation) {
					// New world creation: deferred for the same reason as above.
					::util::Logger::info("World", "Creating world: " + creation.levelName
						+ " (seed: \"" + creation.seedText + "\", mode: " + creation.gameMode + ")");
					// Java CreateWorldScreen.createLevel() seed logic:
					//   blank      → new Random().nextLong() (truly random)
					//   valid long → parsed directly ("0" is a real seed)
					//   other text → String.hashCode() equivalent on parse failure
					std::int64_t seedVal;
					if (creation.seedText.empty()) {
						Random rng;
						seedVal = rng.nextLong();
					} else {
						seedVal = parseWorldSeedText(creation.seedText);
					}
					world::WorldCreationOptions options = creation;
					scheduleScreen([this, &window, seedVal, options]() mutable {
						// Same async world-entry flow as loading an existing
						// world: prep on a worker, progress on the screen.
						auto tracker = std::make_shared<world::WorldGenProgressTracker>();
						std::shared_future<PreparedWorldJoin> future =
							std::async(std::launch::async, [this, &window, seedVal, options, tracker]() mutable {
								return prepareWorldJoin(seedVal, 0.0, 80.0, 0.0,
								                        options.levelName, options.gameMode, "", tracker.get(),
								                        &options);
							}).share();
						auto loadingScreen = std::make_shared<Gui::LevelLoadingScreen>(
							[this, &window, future]() {
								auto prepared = future.get();
								if (!prepared.snapshot) {
									showTitleScreen(window);
									return;
								}
								showPreparedWorldScreen(window, std::move(prepared));
							},
							Gui::LevelLoadingScreen::Reason::NEW_WORLD,
							options.levelName,
							options.gameMode,
							seedVal,
							tracker,
							[future]() {
								return future.wait_for(std::chrono::seconds(0)) ==
								       std::future_status::ready;
							}
						);
						openScreen(loadingScreen);
					});
				}
				,
				util::javastoneDir(arguments_.gameDirectory) / "saves"
			);
			singleplayerScreen->setSelf(singleplayerScreen);
			openScreen(singleplayerScreen);
		} else if (action == Gui::TitleScreen::Action::Multiplayer) {
			// Capture the window reference for back handler
			Render::Window* windowPtr = &window;
			auto multiplayerScreen = std::make_shared<Gui::MultiplayerScreen>(
				[this, windowPtr] {
					// Back handler - return to title screen
					scheduleScreen([this, windowPtr] {
						showTitleScreen(*windowPtr);
					});
				},
				[this, &window](const Gui::ServerInfo& server) {
					// Select handler - connect to the selected server
					::util::Logger::info("Net", "Connecting to server: " + server.name + " at " + server.ip + ":" + std::to_string(server.port));
					// Open ConnectScreen for actual connection
					scheduleScreen([this, server, &window] {
						auto current = getCurrentScreen();
						if (!current) {
							::util::Logger::warn("Net", "Cannot open ConnectScreen: no current screen");
							return;
						}
						
						auto connectScreen = std::make_shared<Gui::ConnectScreen>(
							current, // parent screen
							server,
							arguments_.username, // Pass username
							[this, &window](bool success, const std::string& error,
								std::shared_ptr<network::ClientConnection> connection,
								const Gui::MultiplayerJoinData& join) {
								if (success && connection) {
									::util::Logger::info("Net", "Connected successfully! Entering world...");
									scheduleScreen([this, &window, connection, join] {
										showMultiplayerInGameScreen(window, connection, join);
									});
								} else {
									::util::Logger::warn("Net", "Connection failed: " + error);
									scheduleScreen([this, &window] {
										showTitleScreen(window);
									});
								}
							}
						);
						openScreen(connectScreen);
					});
				},
				[this](std::shared_ptr<Gui::Screen> screen) {
					// Screen open handler - allow MultiplayerScreen to open new screens
					openScreen(screen);
				}
			);
			multiplayerScreen->setSelf(multiplayerScreen);
			openScreen(multiplayerScreen);
		}
	}, assetRoot_, arguments_.username);
	openScreen(titleScreen);
}

PreparedWorldJoin MinecraftClient::prepareWorldJoin(
        std::int64_t worldSeed, double spawnX, double spawnY, double spawnZ,
        const std::string& worldName, const std::string& gameMode,
        const std::string& saveId,
        world::WorldGenProgressTracker* progress,
        const world::WorldCreationOptions* creation) {
    PreparedWorldJoin prepared;
    // Java startIntegratedServer: the world directory comes from the level
    // id (folder name), the display name from LevelInfo.
    const std::string saveName = !saveId.empty() ? saveId : worldName.empty() ? "World" : worldName;
    std::string levelName = worldName.empty() ? saveName : worldName;
    std::string selectedGameMode = gameMode;
    prepared.worldDir = util::javastoneDir(arguments_.gameDirectory) / "saves" / saveName;
	auto saveHandler = std::make_shared<world::WorldSaveHandler>(prepared.worldDir.string(), nullptr, nullptr);
	// Java LevelStorageAccess creation checks the session lock before the
	// world is touched (SessionLock.isLocked -> AlreadyLockedException).
	saveHandler->checkSessionLock();
	world::SavedWorldMetadata savedWorld;
	const bool hasWorldMetadata = saveHandler->loadWorldMetadata(savedWorld);
	if (hasWorldMetadata) {
		worldSeed = savedWorld.seed;
		if (!savedWorld.levelName.empty()) levelName = savedWorld.levelName;
		if (!savedWorld.gameMode.empty()) selectedGameMode = savedWorld.gameMode;
		spawnX = savedWorld.spawnX;
		spawnY = savedWorld.spawnY;
		spawnZ = savedWorld.spawnZ;
	}
	// Java CreateWorldScreen.createLevel -> LevelInfo + GeneratorOptions:
	// creation options become the pending level.dat metadata so worldgen,
	// the first save and later autosaves all see the same properties.
	world::SavedWorldMetadata creationMeta;
	if (creation && !hasWorldMetadata) {
		// Optional Nether-only seed: same text rules as the main seed
		// (empty = Nether follows the Overworld seed).
		if (!creation->netherSeedText.empty())
			creationMeta.netherSeed = parseWorldSeedText(creation->netherSeedText);
		creationMeta.levelName = creation->levelName;
		creationMeta.gameMode = creation->gameMode;
		creationMeta.difficulty = creation->difficulty;
		creationMeta.hardcore = creation->hardcore;
		creationMeta.allowCommands = creation->allowCommands;
		creationMeta.structures = creation->structures;
		creationMeta.bonusChest = creation->bonusChest;
		creationMeta.generatorType = creation->generatorType;
		creationMeta.flatOptions = creation->flat;
		creationMeta.buffetOptions = creation->buffet;
		creationMeta.serverBrands = {"vanilla"};
		saveHandler->setPendingWorldGen(creationMeta);
	}
	// Generator settings stored in level.dat (or pending creation values)
	// drive chunk generation for this world — Java LevelProperties.
	{
		const world::SavedWorldMetadata genMeta = saveHandler->worldGenSettings();
		world::WorldGenSettings genSettings;
		genSettings.type = genMeta.generatorType;
		genSettings.structures = genMeta.structures;
		genSettings.bonusChest = genMeta.bonusChest;
		genSettings.flat = genMeta.flatOptions;
		genSettings.buffet = genMeta.buffetOptions;
		world::setActiveWorldGenSettings(genSettings);
	}
	// Report chunk progress to the loading screen for the duration of prep.
	struct ProgressGuard {
		~ProgressGuard() {
			world::setActiveWorldGenProgress(nullptr);
			world::setActiveWorldGenProgressLogger(nullptr);
		}
	} progressGuard;
	if (progress) world::setActiveWorldGenProgress(progress);
	// Java WorldGenerationProgressLogger: console progress during spawn
	// prep, fed at the same call sites as the screen tracker.
	std::unique_ptr<world::WorldGenerationProgressLogger> progressLogger;

	prepared.saveHandler = saveHandler;
	prepared.worldSeed = worldSeed;
	prepared.playerUuid = world::resolvePlayerUuid(arguments_.username, arguments_.uuid.value_or(""));
	// World spawn comes from level.dat metadata (or the caller's fallback);
	// the player's entry position comes from their playerdata file.
	double worldSpawnX = spawnX;
	double worldSpawnY = spawnY;
	double worldSpawnZ = spawnZ;
	double playerX = spawnX;
	double playerY = spawnY;
	double playerZ = spawnZ;
	float playerYaw = 0.0f;
	float playerPitch = 0.0f;
	world::SavedPlayerPosition savedPosition;
	const bool hasSavedPosition = saveHandler->loadPlayerData(prepared.playerUuid, savedPosition);
	// Java player NBT Dimension tag: the player rejoins in the dimension
	// they last saved in (0=overworld, -1=nether).
	const world::Dimension playerDimension = hasSavedPosition
		? world::dimensionFromNbtId(savedPosition.dimension)
		: world::Dimension::Overworld;
	if (hasSavedPosition) {
		playerX = savedPosition.x;
		playerY = savedPosition.y;
		playerZ = savedPosition.z;
		playerYaw = savedPosition.yaw;
		playerPitch = savedPosition.pitch;
	} else if (playerY <= 64.0) {
		playerY = 80.0;
		::util::Logger::debug("World", "Using default spawn Y: " + std::to_string(playerY));
	}
	// Java ServerWorld.initServer: the integrated server prepares the
	// spawn region before the player is let in.
	::util::Logger::info("Server", std::string("Preparing start region for dimension ") +
		::world::dimensionName(playerDimension));
	const auto spawnPrepStart = std::chrono::steady_clock::now();
    auto snapshot = std::make_shared<network::WorldSnapshot>();
	const int clientViewDistance = world::ChunkDistance::clampClientViewDistance(gameOptions_.viewDistance);
	constexpr int initialChunkCount = 2;
	const int spawnChunkX = static_cast<int>(std::floor(playerX / 16.0));
	const int spawnChunkZ = static_cast<int>(std::floor(playerZ / 16.0));
	if (progress) {
		// Java WorldGenerationProgressTracker: grid centered on the spawn
		// chunk, radius ~= the view distance the client will request.
		const int progressRadius =
			std::max(4, std::min(clientViewDistance, 12));
		progress->start(spawnChunkX, spawnChunkZ, progressRadius);
		progressLogger =
			std::make_unique<world::WorldGenerationProgressLogger>(progressRadius);
		progressLogger->start(spawnChunkX, spawnChunkZ);
		world::setActiveWorldGenProgressLogger(progressLogger.get());
	}
	snapshot->originX = (spawnChunkX - 1) * 16;
	snapshot->originZ = (spawnChunkZ - 1) * 16;
	snapshot->minY = 0;
	snapshot->width = initialChunkCount * 16;
	snapshot->depth = initialChunkCount * 16;
	snapshot->height = 256;
	snapshot->blocks.resize(static_cast<std::size_t>(snapshot->width) * snapshot->depth * snapshot->height);
	snapshot->biomes.resize(static_cast<std::size_t>(snapshot->width) * snapshot->depth);
	if (!saveHandler->loadOrGenerateChunks(*snapshot, worldSeed, spawnChunkX, spawnChunkZ, 1, false,
										   {}, playerDimension)) {
		::util::Logger::error("World", "Could not load or save world chunks in " + prepared.worldDir.string());
		return prepared;
    }

	// Java ServerPlayerEntity.method_14245(): a player with no saved
	// position (first join) spawns at a safe surface column near the world
	// spawn — ServerWorld.init picked that spawn the same way for new
	// worlds. Only the Overworld has sky-light spawn logic; Nether/End
	// players keep their saved position.
	if (!hasSavedPosition && playerDimension == world::Dimension::Overworld) {
		// Spiral outward from the spawn chunk, generating chunks on demand,
		// until a safe dry-land column is found — no fixed scan range.
		const SafeSpawnPoint safeSpawn = findSafeSpawnPointStreaming(
			*saveHandler, worldSeed,
			static_cast<int>(std::floor(spawnX / 16.0)),
			static_cast<int>(std::floor(spawnZ / 16.0)),
			playerDimension);
		if (safeSpawn.found) {
			spawnX = safeSpawn.x;
			spawnY = safeSpawn.y;
			spawnZ = safeSpawn.z;
			worldSpawnX = spawnX;
			worldSpawnY = spawnY;
			worldSpawnZ = spawnZ;
			playerX = spawnX + 0.5;
			playerY = spawnY;
			playerZ = spawnZ + 0.5;
		}
	}
	if (progressLogger) {
		// Java WorldGenerationProgressLogger.stop(): logs the elapsed time.
		progressLogger->stop();
	} else {
		::util::Logger::info("Server", "Time elapsed: " +
			std::to_string(std::chrono::duration_cast<std::chrono::milliseconds>(
				std::chrono::steady_clock::now() - spawnPrepStart).count()) + " ms");
	}

	// Java MinecraftServer.setupSpawn: a new world created with the bonus
	// chest option gets one loot chest next to the spawn point (overworld
	// only; unavailable in hardcore, which the screen already enforces).
	if (creation && creation->bonusChest && !hasWorldMetadata &&
		playerDimension == world::Dimension::Overworld) {
		placeSpawnBonusChest(*saveHandler,
			static_cast<int>(std::floor(spawnX / 16.0)),
			static_cast<int>(std::floor(spawnZ / 16.0)),
			playerDimension, worldSeed);
	}

	if (hasWorldMetadata || !std::filesystem::exists(prepared.worldDir / "level.dat")) {
		// Java CreateWorldScreen.createLevel(): a debug world is written
		// with every game rule at its default except doDaylightCycle,
		// which is forced off.
		world::SavedWorldRuntimeState debugRuntime;
		const world::SavedWorldRuntimeState* runtimeState = nullptr;
		if (creation && creation->debugWorld && !hasWorldMetadata) {
			for (const auto& [name, value, type] : ::server::command::GameRule::defaults())
				debugRuntime.gameRules[name] = value;
			debugRuntime.gameRules["doDaylightCycle"] = "false";
			debugRuntime.initialized = true;
			runtimeState = &debugRuntime;
		}
		saveHandler->saveWorld(worldSeed, selectedGameMode, levelName,
						   static_cast<int>(std::floor(spawnX)),
						   static_cast<int>(std::floor(spawnY)),
						   static_cast<int>(std::floor(spawnZ)),
						   {}, nullptr,
						   // Java LevelInfo.difficulty for a new world;
						   // -1 preserves level.dat for existing ones.
						   hasWorldMetadata ? -1 : prepared.difficulty,
						   runtimeState);
	} else {
		::util::Logger::warn("World", "World seed unavailable in legacy save metadata; preserving existing level.dat");
	}

	prepared.snapshot = std::move(snapshot);
	prepared.levelName = levelName;
	prepared.selectedGameMode = selectedGameMode;
	prepared.worldSpawnX = worldSpawnX;
	prepared.worldSpawnY = worldSpawnY;
	prepared.worldSpawnZ = worldSpawnZ;
	prepared.playerX = playerX;
	prepared.playerY = playerY;
	prepared.playerZ = playerZ;
	prepared.playerYaw = playerYaw;
	prepared.playerPitch = playerPitch;
	if (hasSavedPosition) prepared.savedPosition = std::make_shared<world::SavedPlayerPosition>(savedPosition);
	prepared.playerDimension = playerDimension;
	prepared.clientViewDistance = clientViewDistance;
	// Java LevelInfo: creation options supply difficulty/hardcore for a new
	// world; existing worlds keep what level.dat stores.
	prepared.difficulty = hasWorldMetadata ? savedWorld.difficulty
		: (creation ? creation->difficulty : savedWorld.difficulty);
	prepared.hardcore = hasWorldMetadata ? savedWorld.hardcore
		: (creation ? creation->hardcore : false);
	prepared.hasWorldMetadata = hasWorldMetadata;
	prepared.savedMeta = hasWorldMetadata ? savedWorld : creationMeta;
	return prepared;
}

void MinecraftClient::showPreparedWorldScreen(Render::Window& window, PreparedWorldJoin prepared) {
    // 3. Build the GameRenderer (initialised once per world entry)
    auto gameRenderer = std::make_shared<Render::GameRenderer>();
    gameRenderer->initialize(assetRoot_);

	integratedGameSession_ = std::make_shared<client::IntegratedGameSession>();
	auto biomeLookup = [worldSeed = prepared.worldSeed](int worldX, int worldZ) -> const world::gen::BiomeDefinition& {
		const std::vector<std::uint8_t> biome =
			world::ChunkSerializer::generateBiomeMap(worldSeed, worldX, worldZ, 1, 1);
		return world::gen::BiomeRegistry::fromRawId(biome.front());
	};
	integratedGameSession_->start(prepared.worldSeed, biomeLookup, prepared.saveHandler, prepared.playerUuid,
		prepared.selectedGameMode, prepared.levelName,
		static_cast<int>(std::floor(prepared.worldSpawnX)),
		static_cast<int>(std::floor(prepared.worldSpawnY)),
		static_cast<int>(std::floor(prepared.worldSpawnZ)),
		prepared.playerX, prepared.playerY, prepared.playerZ, prepared.playerYaw, prepared.playerPitch,
		prepared.savedPosition.get(),
		prepared.playerDimension, prepared.difficulty,
		&prepared.savedMeta);

    // 4. Open the in-game screen
    auto inGameScreen = std::make_shared<Gui::InGameScreen>(
        window,
        std::move(gameRenderer),
		integratedGameSession_->getClient(),
        prepared.snapshot,
		prepared.saveHandler,
		gameOptions_,
		prepared.clientViewDistance,
        prepared.playerX, prepared.playerY, prepared.playerZ,
		prepared.playerYaw, prepared.playerPitch,
		prepared.playerUuid,
		prepared.selectedGameMode, prepared.levelName,
        prepared.worldSeed,
		static_cast<int>(std::floor(prepared.worldSpawnX)),
		static_cast<int>(std::floor(prepared.worldSpawnY)),
		static_cast<int>(std::floor(prepared.worldSpawnZ)),
		gameOptions_.mouseSensitivity, gameOptions_.invertYMouse,
		/* returnToTitle */ [this, &window]() {
            activeInGameScreen_.reset();
			integratedGameSession_.reset();
            showTitleScreen(window);
        },
        /* openScreen */    [this](std::shared_ptr<Gui::Screen> screen) {
            openScreen(screen);
        },
        prepared.savedPosition.get(),
        // Java GameRenderer.updateWorldIcon writes <level>/icon.png for the
        // world-select thumbnail; multiplayer sessions leave this empty.
        prepared.worldDir / "icon.png",
        prepared.hardcore,
        assetRoot_
    );
    activeInGameScreen_ = inGameScreen;
    openScreen(inGameScreen);
}

void MinecraftClient::showInGameScreen(Render::Window& window,
                                       std::int64_t worldSeed,
                                       double spawnX, double spawnY, double spawnZ,
                                       const std::string& worldName,
								   const std::string& gameMode,
								   const std::string& saveId) {
	// Synchronous entry (no loading screen): prepare inline, then join.
	// Callers that want the Java-style progress screen use the async path
	// in showTitleScreen instead.
	auto prepared = prepareWorldJoin(worldSeed, spawnX, spawnY, spawnZ,
	                                 worldName, gameMode, saveId, nullptr);
	if (!prepared.snapshot) {
		showTitleScreen(window);
		return;
	}
	showPreparedWorldScreen(window, std::move(prepared));
}

void MinecraftClient::showMultiplayerInGameScreen(Render::Window& window,
    std::shared_ptr<network::ClientConnection> connection,
    const Gui::MultiplayerJoinData& join) {
    // Multiplayer: the world is streamed from the server over the TCP socket,
    // not generated/loaded locally. Build an empty snapshot sized to the view
    // distance; chunk packets fill it in as the server sends them.
    const int clientViewDistance = world::ChunkDistance::clampClientViewDistance(join.viewDistance);
    const std::string levelName = join.levelName.empty() ? "Multiplayer" : join.levelName;

    auto gameModeString = [](int mode) -> std::string {
        switch (mode) {
            case 1: return "creative";
            case 2: return "adventure";
            case 3: return "spectator";
            default: return "survival";
        }
    };
    const std::string gameMode = gameModeString(join.gameMode);
    const std::string multiplayerName = join.playerName.empty() ? arguments_.username : join.playerName;
    const std::string playerUuid = join.playerUuid.empty()
        ? world::resolvePlayerUuid(multiplayerName, arguments_.uuid.value_or(""))
        : join.playerUuid;

    network::WorldSnapshot snapshot;
    const int radius = world::ChunkDistance::getServerWatchDistance(clientViewDistance);
    const int spawnChunkX = static_cast<int>(std::floor(join.spawnX / 16.0));
    const int spawnChunkZ = static_cast<int>(std::floor(join.spawnZ / 16.0));
    snapshot.originX = (spawnChunkX - radius) * 16;
    snapshot.originZ = (spawnChunkZ - radius) * 16;
    snapshot.minY = 0;
    snapshot.width = (radius * 2 + 1) * 16;
    snapshot.depth = (radius * 2 + 1) * 16;
    snapshot.height = 256;
    snapshot.blocks.assign(static_cast<std::size_t>(snapshot.width) * snapshot.depth * snapshot.height, 0);
    snapshot.biomes.assign(static_cast<std::size_t>(snapshot.width) * snapshot.depth, 0);
    snapshot.loadedChunks.assign(static_cast<std::size_t>(snapshot.width / 16) * (snapshot.depth / 16), 0);

    auto gameRenderer = std::make_shared<Render::GameRenderer>();
    gameRenderer->initialize(assetRoot_);

    // Wire the socket connection into the same client network handler used by
    // singleplayer, but routed over the real transport.
    auto remoteClient = std::make_shared<client::IntegratedClient>();
    remoteClient->connectToRemote(connection);
    multiplayerConnection_ = connection;
    connection->setDisconnectCallback([this, &window](const std::string& reason) {
        ::util::Logger::warn("Net", "Multiplayer connection closed: " + reason);
        scheduleScreen([this, &window]() {
            activeInGameScreen_.reset();
            if (multiplayerConnection_) multiplayerConnection_.reset();
            showTitleScreen(window);
        });
    });

    auto inGameScreen = std::make_shared<Gui::InGameScreen>(
        window,
        std::move(gameRenderer),
        remoteClient,
        std::make_shared<network::WorldSnapshot>(std::move(snapshot)),
        nullptr, // no local world saving in multiplayer
		gameOptions_,
        clientViewDistance,
        join.spawnX, join.spawnY, join.spawnZ,
        join.spawnYaw, join.spawnPitch, // spawn yaw/pitch
        playerUuid,
        gameMode, levelName,
        join.worldSeed,
        static_cast<int>(std::floor(join.spawnX)),
        static_cast<int>(std::floor(join.spawnY)),
        static_cast<int>(std::floor(join.spawnZ)),
        gameOptions_.mouseSensitivity, gameOptions_.invertYMouse,
        /* returnToTitle */ [this, &window]() {
            activeInGameScreen_.reset();
            if (multiplayerConnection_) multiplayerConnection_->disconnect("Leaving world");
            multiplayerConnection_.reset();
            showTitleScreen(window);
        },
        /* openScreen */ [this](std::shared_ptr<Gui::Screen> screen) {
            openScreen(screen);
        },
        nullptr, std::filesystem::path{}, false, assetRoot_
    );
    inGameScreen->setOwnEntityId(join.entityId);
    activeInGameScreen_ = inGameScreen;
    openScreen(inGameScreen);
}

}
