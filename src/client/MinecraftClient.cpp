#include "client/MinecraftClient.h"
#include "client/IntegratedClient.h"
#include "block/Blocks.h"
#include "client/gui/InGameScreen.h"
#include "client/gui/LevelLoadingScreen.h"
#include "client/gui/MultiplayerScreen.h"
#include "client/gui/SingleplayerScreen.h"
#include "client/gui/SplashScreen.h"
#include "audio/AudioSystem.h"
#include "render/GameRenderer.h"
#include "render/Renderer.h"
#include "render/Window.h"
#include "resource/ResourceReloadMonitor.h"
#include "util/Random.h"
#include "util/text/TranslationStorage.h"
#include "world/ChunkDistance.h"
#include "world/WorldSaveHandler.h"
#include "world/gen/BiomeRegistry.h"
#include "world/ChunkSerializer.h"

#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <thread>
#include <utility>

#if defined(__APPLE__)
#include <mach/mach.h>
#elif defined(_WIN32)
#include <windows.h>
#include <psapi.h>
#elif defined(__linux__)
#include <unistd.h>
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

}

MinecraftClient::MinecraftClient(MainArguments arguments) 
    : arguments_(std::move(arguments)), gameOptions_(arguments_.gameDirectory) {
    // Load game options on startup
    gameOptions_.load();
    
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
	Render::Renderer renderer;

	initialize();
	const std::filesystem::path assetRoot = arguments_.assetsDirectory.value_or(arguments_.gameDirectory / "assets");
	assetRoot_ = assetRoot;
	// Must be called before any world generation so block names like oak_log
	// are registered and ChunkSerializer can look them up by name.
	block::Blocks::initialize(assetRoot / "minecraft" / "blockstates");
	translationStorage_ = std::make_shared<Texts::TranslationStorage>();
	translationStorage_->load(assetRoot, "en_us");
	Texts::I18n::setStorage(translationStorage_);
	renderer.initialize(assetRoot);
	window.getFramebufferSize(screenWidth_, screenHeight_);
	drawContext_ = renderer.createDrawContext();
	performanceSampleTime_ = std::chrono::steady_clock::now();
	memoryMegabytes_ = residentMemoryBytes() / (1024 * 1024);

	// Initialize splash screen overlay
	auto reloadMonitor = std::make_shared<Resource::SimpleResourceReloadMonitor>();
	// Start with 0 progress and mark incomplete so splash screen shows
	reloadMonitor->setProgress(0.0f);
	reloadMonitor->setPrepareStageComplete(false);
	reloadMonitor->setApplyStageComplete(false);

	setOverlay(std::make_shared<Gui::SplashScreen>(
		this,
		reloadMonitor,
		[this, reloadMonitor]() {
			// This callback is called when reload is complete
			splashScreenCompleted_ = true;
		},
		true  // Enable fade effect for smooth transition
	));

	// Simulate resource loading - complete after 3 seconds
	// In a real implementation, this would be done by actual resource loading
	std::thread([reloadMonitor]() {
		std::this_thread::sleep_for(std::chrono::seconds(3));
		reloadMonitor->setProgress(1.0f);
		reloadMonitor->setPrepareStageComplete(true);
		reloadMonitor->setApplyStageComplete(true);
	}).detach();

	// Don't show title screen here - let splash screen show it when complete
	bool wasMouseDown = false;
	constexpr auto tickInterval = std::chrono::milliseconds(50);
	auto previousTickTime = std::chrono::steady_clock::now();
	auto tickAccumulator = std::chrono::steady_clock::duration::zero();

	while (!window.shouldClose()) {
		// Drain any deferred screen transition from the previous frame.
		// This avoids destroying the screen that owns the currently-executing callback.
		if (pendingScreenAction_) {
			auto action = std::move(pendingScreenAction_);
			pendingScreenAction_ = nullptr;
			action();
		}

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
		if (activeScreen) {
			activeScreen->mouseMoved(mouseX, mouseY);
			const bool mouseDown = window.isMouseButtonDown(GLFW_MOUSE_BUTTON_LEFT);
			if (mouseDown && !wasMouseDown) activeScreen->mouseClicked(mouseX, mouseY, 0);
			if (!mouseDown && wasMouseDown) activeScreen->mouseReleased(mouseX, mouseY, 0);
			wasMouseDown = mouseDown;
			for (const int key : window.consumeKeyPresses()) activeScreen->keyPressed(key);
			for (const char character : window.consumeCharacterInput()) activeScreen->charTyped(character);
		}
		const auto currentTickTime = std::chrono::steady_clock::now();
		auto elapsed = currentTickTime - previousTickTime;
		previousTickTime = currentTickTime;
		elapsed = std::min(elapsed, std::chrono::duration_cast<decltype(elapsed)>(std::chrono::milliseconds(250)));
		tickAccumulator += elapsed;
		while (tickAccumulator >= tickInterval) {
			tick();
			tickAccumulator -= tickInterval;
		}
		renderer.clear();
		renderer.beginGui(screenWidth_, screenHeight_);
		render();
		renderer.flushGui();
		window.swapBuffers();

		// Show title screen after splash completes
		if (splashScreenCompleted_ && !currentScreen_) {
			splashScreenCompleted_ = false;
			// Clear overlay safely
			overlay_ = nullptr;
			showTitleScreen(window);
		}
	}

	openScreen(nullptr);
	renderer.shutdown();
	shutdown();
}

void MinecraftClient::initialize() {
	// Ensure minecraft directory exists
	const std::filesystem::path minecraftDir = arguments_.gameDirectory / "minecraft";
	if (!std::filesystem::exists(minecraftDir)) {
		std::filesystem::create_directories(minecraftDir);
	}
	
	// Don't create splash screen here - do it after renderer is initialized
}

void MinecraftClient::tick() {
	if (currentScreen_) currentScreen_->tick();
	if (const auto inGame = activeInGameScreen_.lock()) {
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

	if (drawContext_.fill) drawContext_.fill(8, 8, 144, 30, 0x99000000u);
	if (drawContext_.text) {
		drawContext_.text("FPS: " + std::to_string(fps_), 14, 11, 0xffffffffu, false, 1);
		drawContext_.text("MEM: " + std::to_string(memoryMegabytes_) + " MB",
			14, 22, 0xffffffffu, false, 1);
	}
}

void MinecraftClient::shutdown() {
    // Save game options before exit
    try {
        gameOptions_.save();
    } catch (const std::exception& e) {
        // Log error but don't crash - this is during shutdown
        std::cerr << "Failed to save game options: " << e.what() << std::endl;
    }
}

void MinecraftClient::openScreen(std::shared_ptr<Gui::Screen> screen) {
	if (currentScreen_) currentScreen_->removed();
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
			}, musicTracker_.get());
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
						auto loadingScreen = std::make_shared<Gui::LevelLoadingScreen>(
							[this, &window, level]() {
								// TODO: Load actual seed from level.dat when NBT is implemented
								// For now, use 0 which will generate a random seed
								showInGameScreen(window, 0, 0.0, 80.0, 0.0, level.name, level.gameMode);
							},
							Gui::LevelLoadingScreen::Reason::LOAD_WORLD,
							level.name,
							level.gameMode,
							0  // TODO: Load from level.dat
						);
						openScreen(loadingScreen);
					});
				},
				[this](std::shared_ptr<Gui::Screen> screen) {
					// Open screen handler - open a new screen
					openScreen(screen);
				},
				[this, &window](const std::string& worldName, const std::string& seed, const std::string& gameMode, bool cheatsEnabled) {
					// New world creation: deferred for the same reason as above.
					std::cout << "Creating world: " << worldName << " (seed: " << seed << ", mode: " << gameMode << ")" << std::endl;
					// Match Java CreateWorldScreen.createLevel() seed logic exactly:
					//   blank      → new Random().nextLong() (truly random)
					//   valid long → parsed directly
					//   other text → string.hashCode() equivalent (djb2-style Java hash)
					std::int64_t seedVal;
					if (seed.empty()) {
						// Java: new Random().nextLong() — use a time-seeded random
						Random rng;  // default constructor uses std::time(nullptr) as seed
						seedVal = rng.nextLong();
					} else {
						try {
							seedVal = std::stoll(seed);
							if (seedVal == 0) {
								Random rng;
								seedVal = rng.nextLong();
							}
						} catch (...) {
							// Non-numeric: use Java String.hashCode() equivalent
							// Java: s[0]*31^(n-1) + s[1]*31^(n-2) + ... (signed 32-bit overflow)
							std::int32_t hash = 0;
							for (unsigned char c : seed) {
								hash = hash * 31 + static_cast<std::int32_t>(c);
							}
							seedVal = static_cast<std::int64_t>(hash);
						}
					}
					scheduleScreen([this, &window, seedVal, worldName, gameMode]() {
						auto loadingScreen = std::make_shared<Gui::LevelLoadingScreen>(
							[this, &window, seedVal, worldName, gameMode]() {
								showInGameScreen(window, seedVal, 0.0, 80.0, 0.0, worldName, gameMode);
							},
							Gui::LevelLoadingScreen::Reason::NEW_WORLD,
							worldName,
							gameMode,
							seedVal
						);
						openScreen(loadingScreen);
					});
				}
			);
			singleplayerScreen->setSelf(singleplayerScreen);
			openScreen(singleplayerScreen);
		} else if (action == Gui::TitleScreen::Action::Multiplayer) {
			auto multiplayerScreen = std::make_shared<Gui::MultiplayerScreen>(
				[this, &window] {
					// Back handler - return to title screen
					showTitleScreen(window);
				},
				[this](const Gui::ServerInfo& server) {
					// TODO: Connect to the selected server
					std::cout << "Connecting to server: " << server.name << " at " << server.ip << ":" << server.port << std::endl;
				}
			);
			multiplayerScreen->setSelf(multiplayerScreen);
			openScreen(multiplayerScreen);
		}
	});
	openScreen(titleScreen);
}

void MinecraftClient::showInGameScreen(Render::Window& window,
                                       std::int64_t worldSeed,
                                       double spawnX, double spawnY, double spawnZ,
                                       const std::string& worldName,
                                       const std::string& gameMode) {
    // Use a safe spawn height for now (above sea level)
    // TODO: Implement proper spawn height calculation on server side
    if (spawnY <= 64.0) {
        spawnY = 80.0;
        std::cout << "Using default spawn Y: " << spawnY << std::endl;
    }

	// 1. Load persisted chunks and generate only those absent from storage.
	const std::string saveName = worldName.empty() ? "World" : worldName;
	const std::filesystem::path worldDir = arguments_.gameDirectory / "minecraft" / "saves" / saveName;
	auto saveHandler = std::make_shared<world::WorldSaveHandler>(worldDir.string(), nullptr, nullptr);
    network::WorldSnapshot snapshot;
	const int clientViewDistance = world::ChunkDistance::clampClientViewDistance(gameOptions_.viewDistance);
	constexpr int initialChunkCount = 2;
	const int spawnChunkX = static_cast<int>(std::floor(spawnX / 16.0));
	const int spawnChunkZ = static_cast<int>(std::floor(spawnZ / 16.0));
	snapshot.originX = (spawnChunkX - 1) * 16;
	snapshot.originZ = (spawnChunkZ - 1) * 16;
	snapshot.minY = 0;
	snapshot.width = initialChunkCount * 16;
	snapshot.depth = initialChunkCount * 16;
	snapshot.height = 256;
	snapshot.blocks.resize(static_cast<std::size_t>(snapshot.width) * snapshot.depth * snapshot.height);
	snapshot.biomes.resize(static_cast<std::size_t>(snapshot.width) * snapshot.depth);
	if (!saveHandler->loadOrGenerateChunks(snapshot, worldSeed, spawnChunkX, spawnChunkZ, 1, false)) {
		std::cerr << "Could not load or save world chunks in " << worldDir.string() << std::endl;
        showTitleScreen(window);
        return;
    }

	saveHandler->saveWorld(nullptr);

    // 3. Build the GameRenderer (initialised once per world entry)
    auto gameRenderer = std::make_shared<Render::GameRenderer>();
    gameRenderer->initialize(assetRoot_);

	integratedGameSession_ = std::make_shared<client::IntegratedGameSession>();
	auto biomeLookup = [worldSeed](int worldX, int worldZ) -> const world::gen::BiomeDefinition& {
		const std::vector<std::uint8_t> biome =
			world::ChunkSerializer::generateBiomeMap(worldSeed, worldX, worldZ, 1, 1);
		return world::gen::BiomeRegistry::fromRawId(biome.front());
	};
	integratedGameSession_->start(worldSeed, biomeLookup);

    // 4. Open the in-game screen
    auto inGameScreen = std::make_shared<Gui::InGameScreen>(
        window,
        std::move(gameRenderer),
		integratedGameSession_->getClient(),
        std::make_shared<network::WorldSnapshot>(std::move(snapshot)),
		saveHandler,
		clientViewDistance,
        spawnX, spawnY, spawnZ,
        worldSeed,
		gameOptions_.mouseSensitivity, gameOptions_.invertYMouse,
		/* returnToTitle */ [this, &window]() {
            activeInGameScreen_.reset();
			integratedGameSession_.reset();
            showTitleScreen(window);
        },
        /* openScreen */    [this](std::shared_ptr<Gui::Screen> screen) {
            openScreen(screen);
        }
    );
    activeInGameScreen_ = inGameScreen;
    openScreen(inGameScreen);
}

}
