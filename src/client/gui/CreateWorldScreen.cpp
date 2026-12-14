#include "client/gui/CreateWorldScreen.h"

#include "client/gui/CustomizeBuffetLevelScreen.h"
#include "client/gui/CustomizeFlatLevelScreen.h"
#include "client/gui/DimensionSeedsScreen.h"
#include "render/Window.h"
#include "util/Logger.h"
#include "util/text/TextPackage.h"

#include <algorithm>
#include <filesystem>
#include <iterator>

namespace Client::Gui {
namespace {

std::string translated(const std::string& key) {
    return Texts::TranslatableText(key).getString();
}

// Java ScreenTexts.getToggleText: "options.on" / "options.off".
std::string toggleText(bool value) {
    return translated(value ? "options.on" : "options.off");
}

std::string sanitizeLevelName(const std::string& name) {
    // FileNameUtil.getNextUniqueName: INVALID_CHARS_LEVEL_NAME -> '_',
    // and [./"] -> '_'.
    std::string out;
    out.reserve(name.size());
    for (char c : name) {
        if (c == '/' || c == '.' || c == '"' || c == ':' || c == '*' ||
            c == '?' || c == '<' || c == '>' || c == '|' || c < 32)
            out += '_';
        else
            out += c;
    }
    return out;
}

} // namespace

// Java GeneratorType.VALUES cycle order.
static const world::WorldGeneratorType kTypeCycle[] = {
    world::WorldGeneratorType::Default,
    world::WorldGeneratorType::Flat,
    world::WorldGeneratorType::LargeBiomes,
    world::WorldGeneratorType::Amplified,
    world::WorldGeneratorType::SingleBiomeSurface,
    world::WorldGeneratorType::SingleBiomeCaves,
    world::WorldGeneratorType::SingleBiomeFloatingIslands,
    world::WorldGeneratorType::DebugAllBlockStates,
};

CreateWorldScreen::CreateWorldScreen(BackHandler backHandler,
                                     CreateHandler createHandler,
                                     OpenScreenHandler openScreen,
                                     std::string savesDirectory)
    : Screen("selectWorld.create"),
      backHandler_(std::move(backHandler)),
      createHandler_(std::move(createHandler)),
      openScreen_(std::move(openScreen)),
      savesDirectory_(std::move(savesDirectory)) {
    levelName_ = translated("selectWorld.newWorld");
    // Java FlatChunkGeneratorConfig.getDefaultConfig(): classic flat.
    const world::FlatPreset& preset = world::flatPresets().front();
    flatOptions_.layers = preset.layers;
    flatOptions_.biome = preset.biome;
    buffetOptions_.biomeSourceType = "fixed";
    buffetOptions_.biomes = {"minecraft:plains"};
    buffetOptions_.generatorType = "overworld";
}

void CreateWorldScreen::setSelf(std::shared_ptr<Screen> self) {
    self_ = self;
}

void CreateWorldScreen::recreateLevel(const world::WorldCreationOptions& options) {
    // Java CreateWorldScreen(Screen, LevelInfo, GeneratorOptions, ...) ctor:
    // prefill name/difficulty/mode; the generator type is recovered from
    // the options — only Flat and Debug are detectable (Java
    // method_29078), everything else shows "Custom" with an inactive
    // World Type button.
    recreating_ = true;
    levelName_ = options.levelName;
    seedText_ = options.seedText;
    netherSeedText_ = options.netherSeedText;
    difficultyChosen_ = difficultyShown_ = std::clamp(options.difficulty, 0, 3);
    cheatsEnabled_ = options.allowCommands;
    tweakedCheats_ = true;
    structures_ = options.structures;
    bonusChest_ = options.bonusChest;
    flatOptions_ = options.flat;
    buffetOptions_ = options.buffet;
    if (options.generatorType == world::WorldGeneratorType::Flat &&
        flatOptions_.layers.empty()) {
        // Java keeps the existing FlatChunkGeneratorConfig; a save without
        // layers falls back to the default preset.
        const world::FlatPreset& preset = world::flatPresets().front();
        flatOptions_.layers = preset.layers;
        flatOptions_.biome = preset.biome;
    }
    hardcore_ = options.hardcore;
    if (options.gameMode == "creative") currentMode_ = GameMode::Creative;
    else if (options.hardcore) currentMode_ = GameMode::Hardcore;
    else currentMode_ = GameMode::Survival;
    const world::WorldGeneratorType type = options.generatorType;
    if (type == world::WorldGeneratorType::Flat) {
        generatorType_ = type;
        customGenerator_ = false;
    } else if (type == world::WorldGeneratorType::DebugAllBlockStates) {
        generatorType_ = type;
        customGenerator_ = false;
    } else {
        generatorType_ = type;
        customGenerator_ = true;
    }
}

void CreateWorldScreen::init(int width, int height) {
    uiScale_ = std::max(0.5f, std::min(static_cast<float>(width) / 854.0f,
                                     static_cast<float>(height) / 480.0f));
    uiWidth_ = static_cast<int>(std::lround(width / uiScale_));
    uiHeight_ = static_cast<int>(std::lround(height / uiScale_));
    Screen::init(width, height);
}

DrawContext CreateWorldScreen::virtualContext(const DrawContext& context) const {
    DrawContext scaled = context;
    const float s = uiScale_;
    const int ts = uiTextScale();
    const auto X = [s](int v) { return static_cast<int>(std::lround(v * s)); };
    if (context.fill) {
        scaled.fill = [context, X](int x, int y, int w, int h, unsigned int color) {
            context.fill(X(x), X(y), X(w), X(h), color);
        };
    }
    if (context.image) {
        scaled.image = [context, X](const std::string& asset, int x, int y, int w, int h,
                                    int u, int v, int sw, int sh, int tw, int th,
                                    unsigned int tint) {
            context.image(asset, X(x), X(y), X(w), X(h), u, v, sw, sh, tw, th, tint);
        };
    }
    if (context.text) {
        scaled.text = [context, X, ts](const std::string& text, int x, int y,
                                       unsigned int color, bool centered, int scale) {
            context.text(text, X(x), X(y), color, centered, scale * ts);
        };
    }
    if (context.textWidth) {
        scaled.textWidth = [context, s, ts](const std::string& text, int scale) {
            return context.textWidth
                ? static_cast<int>(std::lround(context.textWidth(text, scale * ts) / s))
                : 0;
        };
    }
    if (context.clip) {
        scaled.clip = [context, X](int x, int y, int w, int h) {
            context.clip(X(x), X(y), X(w), X(h));
        };
    }
    if (context.resetClip) scaled.resetClip = context.resetClip;
    return scaled;
}

void CreateWorldScreen::removed() {
    // Java removed(): re-enable key repeat — our TextFieldWidget doesn't
    // need it; nothing to undo.
}

void CreateWorldScreen::initWidgets() {
    const auto S = [this](double v) { return static_cast<int>(std::lround(v * uiScale_)); };
    const int textScale = uiTextScale();
    const int cx = uiWidth_ / 2;

    // ---- Main view ----
    // Label is drawn by this screen's render() — "" keeps the widget
    // from drawing its own scale-1 label on top (double text).
    nameField_ = std::make_shared<TextFieldWidget>(
        S(cx - 100), S(60), S(200), S(20),
        "", levelName_,
        [this](const std::string& value) {
            levelName_ = value;
            if (createButton_) createButton_->setActive(!value.empty());
            updateSaveFolderName();
        });
    nameField_->setTextScale(textScale);
    addTextField(nameField_);

    gameModeButton_ = std::make_shared<ButtonWidget>(
        S(cx - 155), S(100), S(150), S(20),
        translated("selectWorld.gameMode"), [this] { cycleGameMode(); });
    gameModeButton_->setTextScale(textScale);
    addButton(gameModeButton_);

    difficultyButton_ = std::make_shared<ButtonWidget>(
        S(cx + 5), S(100), S(150), S(20),
        translated("options.difficulty"), [this] { cycleDifficulty(); });
    difficultyButton_->setTextScale(textScale);
    addButton(difficultyButton_);

    cheatsButton_ = std::make_shared<ButtonWidget>(
        S(cx - 155), S(151), S(150), S(20),
        translated("selectWorld.allowCommands"),
        [this] {
            tweakedCheats_ = true;
            cheatsEnabled_ = !cheatsEnabled_;
            updateCheatsButton();
        });
    cheatsButton_->setTextScale(textScale);
    addButton(cheatsButton_);

    moreOptionsButton_ = std::make_shared<ButtonWidget>(
        S(cx + 5), S(185), S(150), S(20),
        translated("selectWorld.moreWorldOptions"),
        [this] { setMoreOptionsOpen(!moreOptionsOpen_); });
    moreOptionsButton_->setTextScale(textScale);
    addButton(moreOptionsButton_);

    // Custom (non-Java) addition: per-dimension seed dialog — sits on the
    // main view under the options column, left of "More World Options...".
    dimensionSeedsButton_ = std::make_shared<ButtonWidget>(
        S(cx - 155), S(185), S(150), S(20),
        translated("selectWorld.dimensionSeeds"),
        [this] { openDimensionSeeds(); });
    dimensionSeedsButton_->setTextScale(textScale);
    addButton(dimensionSeedsButton_);

    createButton_ = std::make_shared<ButtonWidget>(
        S(cx - 155), S(uiHeight_ - 28), S(150), S(20),
        translated("selectWorld.create"), [this] { createWorld(); });
    createButton_->setTextScale(textScale);
    createButton_->setActive(!levelName_.empty());
    addButton(createButton_);

    cancelButton_ = std::make_shared<ButtonWidget>(
        S(cx + 5), S(uiHeight_ - 28), S(150), S(20),
        translated("gui.cancel"), [this] { cancel(); });
    cancelButton_->setTextScale(textScale);
    addButton(cancelButton_);

    // ---- More-options view (Java MoreOptionsDialog) ----
    seedField_ = std::make_shared<TextFieldWidget>(
        S(cx - 100), S(60), S(200), S(20),
        "", seedText_,
        [this](const std::string& value) { seedText_ = value; });
    seedField_->setTextScale(textScale);
    addTextField(seedField_);

    mapFeaturesButton_ = std::make_shared<ButtonWidget>(
        S(cx - 155), S(100), S(150), S(20),
        translated("selectWorld.mapFeatures"),
        [this] {
            structures_ = !structures_;
            updateWorldTypeButton();  // refreshes toggle labels too
        });
    mapFeaturesButton_->setTextScale(textScale);
    addButton(mapFeaturesButton_);

    mapTypeButton_ = std::make_shared<ButtonWidget>(
        S(cx + 5), S(100), S(150), S(20),
        translated("selectWorld.mapType"), [this] { cycleWorldType(); });
    mapTypeButton_->setTextScale(textScale);
    addButton(mapTypeButton_);

    customizeButton_ = std::make_shared<ButtonWidget>(
        S(cx + 5), S(120), S(150), S(20),
        translated("selectWorld.customizeType"),
        [this] { openCustomizeScreen(); });
    customizeButton_->setTextScale(textScale);
    addButton(customizeButton_);

    bonusItemsButton_ = std::make_shared<ButtonWidget>(
        S(cx - 155), S(151), S(150), S(20),
        translated("selectWorld.bonusItems"),
        [this] { bonusChest_ = !bonusChest_; updateWorldTypeButton(); });
    bonusItemsButton_->setTextScale(textScale);
    addButton(bonusItemsButton_);

    updateWorldTypeButton();
    updateSaveFolderName();
    setMoreOptionsOpen(moreOptionsOpen_);
    tweakDefaultsTo(static_cast<int>(currentMode_));
    if (nameField_) nameField_->changeFocus(true);
}

world::WorldCreationOptions CreateWorldScreen::getOptions() const {
    world::WorldCreationOptions options;
    options.levelName = levelName_;
    options.seedText = seedText_;
    options.netherSeedText = netherSeedText_;
    options.gameMode = currentMode_ == GameMode::Creative ? "creative"
        : currentMode_ == GameMode::Hardcore ? "survival" : "survival";
    options.hardcore = hardcore_;
    options.difficulty = difficultyShown_;
    options.allowCommands = cheatsEnabled_ && !hardcore_;
    options.structures = structures_;
    options.bonusChest = bonusChest_;
    options.generatorType = generatorType_;
    options.flat = flatOptions_;
    options.buffet = buffetOptions_;
    return options;
}

void CreateWorldScreen::updateSaveFolderName() {
    // Java updateSaveFolderName + FileNameUtil.getNextUniqueName:
    // sanitized trimmed name ("World" when empty), then "name (n)" while
    // the directory already exists.
    std::string name = sanitizeLevelName(levelName_);
    {
        std::size_t first = name.find_first_not_of(" \t");
        std::size_t last = name.find_last_not_of(" \t");
        name = first == std::string::npos ? "" : name.substr(first, last - first + 1);
    }
    if (name.empty()) name = "World";
    if (name.size() > 255) name.resize(255);
    saveDirectoryName_ = name;
    if (savesDirectory_.empty()) return;
    std::error_code ec;
    for (int i = 1;; ++i) {
        const std::filesystem::path candidate =
            std::filesystem::path(savesDirectory_) / saveDirectoryName_;
        if (!std::filesystem::exists(candidate, ec)) break;
        std::string suffix = " (" + std::to_string(i) + ")";
        std::string base = name;
        const std::size_t keep = 255 - suffix.size();
        if (base.size() > keep) base.resize(keep);
        saveDirectoryName_ = base + suffix;
    }
}

void CreateWorldScreen::createWorld() {
    if (levelName_.empty()) return;
    world::WorldCreationOptions options = getOptions();
    if (generatorType_ == world::WorldGeneratorType::DebugAllBlockStates) {
        // Java createLevel(): debug worlds are spectator/peaceful with
        // cheats and doDaylightCycle=false (carried via debugWorld).
        options.gameMode = "spectator";
        options.difficulty = 0;
        options.hardcore = false;
        options.allowCommands = true;
        options.debugWorld = true;
    }
    options.levelName = levelName_.empty() ? "World" : levelName_;
    // Java trims the displayed name for LevelInfo.
    {
        std::size_t first = options.levelName.find_first_not_of(" \t");
        std::size_t last = options.levelName.find_last_not_of(" \t");
        options.levelName = first == std::string::npos
            ? "World" : options.levelName.substr(first, last - first + 1);
    }
    ::util::Logger::info("World", "CreateWorldScreen::createWorld() name=" +
        options.levelName + " seed=\"" + options.seedText + "\" mode=" +
        options.gameMode + " gen=" + world::generatorTypeStoredName(options.generatorType));
    if (createHandler_) createHandler_(options);
}

void CreateWorldScreen::cancel() {
    // Java onClose(): Esc/close returns to the parent screen.
    if (backHandler_) backHandler_();
}

void CreateWorldScreen::setMoreOptionsOpen(bool open) {
    moreOptionsOpen_ = open;
    const bool debug = generatorType_ == world::WorldGeneratorType::DebugAllBlockStates;
    // Java setMoreOptionsOpen: main-view widgets hide, dialog widgets show.
    if (nameField_) nameField_->setVisible(!open);
    if (dimensionSeedsButton_) dimensionSeedsButton_->setVisible(!open);
    if (gameModeButton_) {
        gameModeButton_->setVisible(!open);
        // Java: debug worlds lock the game mode button entirely.
        gameModeButton_->setActive(!debug);
    }
    if (difficultyButton_) difficultyButton_->setVisible(!open);
    if (cheatsButton_) {
        // Java: enableCheatsButton.visible = !moreOptionsOpen, and hidden
        // entirely for debug worlds.
        cheatsButton_->setVisible(!open && !debug);
    }
    if (seedField_) seedField_->setVisible(open);
    if (mapFeaturesButton_) mapFeaturesButton_->setVisible(open && !debug);
    if (mapTypeButton_) mapTypeButton_->setVisible(open);
    if (customizeButton_) {
        customizeButton_->setVisible(open && !debug &&
            (generatorType_ == world::WorldGeneratorType::Flat ||
             isSingleBiomeType(generatorType_)));
    }
    if (bonusItemsButton_) bonusItemsButton_->setVisible(open && !debug);
    if (moreOptionsButton_) {
        moreOptionsButton_->setLabel(open
            ? translated("gui.done")
            : translated("selectWorld.moreWorldOptions"));
    }
    updateWorldTypeButton();
}

void CreateWorldScreen::tweakDefaultsTo(int modeIndex) {
    // Java tweakDefaultsTo: first mode change seeds cheats from creative;
    // hardcore locks cheats/difficulty/bonus chest.
    if (!tweakedCheats_) {
        cheatsEnabled_ = (modeIndex == static_cast<int>(GameMode::Creative));
    }
    if (modeIndex == static_cast<int>(GameMode::Hardcore)) {
        hardcore_ = true;
        if (cheatsButton_) cheatsButton_->setActive(false);
        if (bonusItemsButton_) bonusItemsButton_->setActive(false);
        difficultyShown_ = 3;
        if (difficultyButton_) difficultyButton_->setActive(false);
    } else {
        hardcore_ = false;
        if (cheatsButton_) cheatsButton_->setActive(true);
        if (bonusItemsButton_) bonusItemsButton_->setActive(true);
        difficultyShown_ = difficultyChosen_;
        if (difficultyButton_) difficultyButton_->setActive(true);
    }
    currentMode_ = static_cast<GameMode>(modeIndex);
    updateGameModeCycle();
    updateDifficultyCycle();
    updateCheatsButton();
}

void CreateWorldScreen::cycleGameMode() {
    int next = static_cast<int>(currentMode_) + 1;
    if (next > static_cast<int>(GameMode::Creative)) next = 0;
    tweakDefaultsTo(next);
}

void CreateWorldScreen::cycleDifficulty() {
    if (hardcore_) return;
    difficultyChosen_ = difficultyShown_ = (difficultyChosen_ + 1) % 4;
    updateDifficultyCycle();
}

void CreateWorldScreen::updateGameModeCycle() {
    if (!gameModeButton_) return;
    static const char* const suffixes[] = {
        "survival", "hardcore", "creative",
    };
    const int idx = std::clamp(static_cast<int>(currentMode_), 0, 2);
    gameModeButton_->setLabel(translated("selectWorld.gameMode") + ": " +
        translated(std::string("selectWorld.gameMode.") + suffixes[idx]));
}

void CreateWorldScreen::updateDifficultyCycle() {
    if (!difficultyButton_) return;
    static const char* const names[] = {
        "peaceful", "easy", "normal", "hard",
    };
    difficultyButton_->setLabel(translated("options.difficulty") + ": " +
        translated(std::string("options.difficulty.") +
                   names[std::clamp(difficultyShown_, 0, 3)]));
}

void CreateWorldScreen::updateCheatsButton() {
    if (!cheatsButton_) return;
    cheatsButton_->setLabel(translated("selectWorld.allowCommands") + " " +
        toggleText(cheatsEnabled_ && !hardcore_));
}

bool CreateWorldScreen::isSingleBiomeType(world::WorldGeneratorType type) {
    return type == world::WorldGeneratorType::SingleBiomeSurface ||
           type == world::WorldGeneratorType::SingleBiomeCaves ||
           type == world::WorldGeneratorType::SingleBiomeFloatingIslands;
}

const char* CreateWorldScreen::singleBiomeChunkGeneratorName(
        world::WorldGeneratorType type) {
    switch (type) {
        case world::WorldGeneratorType::SingleBiomeCaves:
            return "caves";
        case world::WorldGeneratorType::SingleBiomeFloatingIslands:
            return "floating_islands";
        default:
            return "overworld";   // Java Preset.OVERWORLD
    }
}

void CreateWorldScreen::setGeneratorType(world::WorldGeneratorType type) {
    // Java method_29077: switching generator type rebuilds the options with
    // the new generator, preserving seed/structures/bonusChest.
    generatorType_ = type;
    customGenerator_ = false;
    if (type == world::WorldGeneratorType::Flat) {
        // Java FlatChunkGeneratorConfig.getDefaultConfig() when the
        // generator has no flat config yet.
        flatOptions_.layers = world::flatPresets().front().layers;
        flatOptions_.biome = world::flatPresets().front().biome;
    } else if (isSingleBiomeType(type)) {
        // FixedBiomeSource: keep the previously chosen biome (Java
        // method_29083), defaulting to plains.
        buffetOptions_.biomeSourceType = "fixed";
        if (buffetOptions_.biomes.empty())
            buffetOptions_.biomes = {"minecraft:plains"};
        buffetOptions_.generatorType = singleBiomeChunkGeneratorName(type);
    }
}

void CreateWorldScreen::cycleWorldType() {
    if (customGenerator_) return;   // Java: inactive "Custom" button
    // Advance through VALUES; Java skips DEBUG_ALL_BLOCK_STATES unless
    // shift is held — here alt (either side) unlocks it.
    const bool debugAllowed = Render::Window::isKeyDownGlobal(GLFW_KEY_LEFT_ALT) ||
                              Render::Window::isKeyDownGlobal(GLFW_KEY_RIGHT_ALT);
    int index = -1;
    for (std::size_t i = 0; i < std::size(kTypeCycle); ++i)
        if (kTypeCycle[i] == generatorType_) { index = static_cast<int>(i); break; }
    if (index < 0) index = 0;
    world::WorldGeneratorType next;
    do {
        index = (index + 1) % static_cast<int>(std::size(kTypeCycle));
        next = kTypeCycle[index];
    } while (next == world::WorldGeneratorType::DebugAllBlockStates && !debugAllowed);
    setGeneratorType(next);
    updateWorldTypeButton();
}

void CreateWorldScreen::updateWorldTypeButton() {
    if (!mapTypeButton_) return;
    std::string label = translated("selectWorld.mapType") + ": ";
    if (customGenerator_) {
        label += translated("generator.custom");
        mapTypeButton_->setActive(false);
    } else {
        label += translated(world::generatorTypeTranslationKey(generatorType_));
        mapTypeButton_->setActive(true);
    }
    mapTypeButton_->setLabel(label);
    // Toggle buttons: "<key> <ON|OFF>" like Java getMessage().
    if (mapFeaturesButton_) {
        mapFeaturesButton_->setLabel(translated("selectWorld.mapFeatures") +
            " " + toggleText(structures_));
    }
    if (bonusItemsButton_) {
        bonusItemsButton_->setLabel(translated("selectWorld.bonusItems") +
            " " + toggleText(bonusChest_ && !hardcore_));
    }
}

void CreateWorldScreen::openCustomizeScreen() {
    auto self = self_.lock();
    if (!self || !openScreen_) return;
    if (generatorType_ == world::WorldGeneratorType::Flat) {
        openFlatCustomize();
        return;
    }
    openBuffetCustomize();
}

void CreateWorldScreen::openFlatCustomize() {
    auto self = self_.lock();
    if (!self || !openScreen_) return;
    auto screen = std::make_shared<CustomizeFlatLevelScreen>(
        self, openScreen_, flatOptions_,
        [this](const world::FlatWorldOptions& config) {
            flatOptions_ = config;
            // Java method_29054 -> setGeneratorOptions keeps type Flat.
        });
    screen->setSelf(screen);
    openScreen_(screen);
}

void CreateWorldScreen::openDimensionSeeds() {
    auto self = self_.lock();
    if (!self || !openScreen_) return;
    auto screen = std::make_shared<DimensionSeedsScreen>(
        self, openScreen_, seedText_, netherSeedText_,
        [this](const std::string& overworld, const std::string& nether) {
            seedText_ = overworld;
            netherSeedText_ = nether;
            if (seedField_) seedField_->setText(overworld);
        });
    openScreen_(screen);
}

void CreateWorldScreen::openBuffetCustomize() {
    auto self = self_.lock();
    if (!self || !openScreen_) return;
    // Java method_29083: current biome = first FixedBiomeSource biome,
    // defaulting to plains.
    std::string biome = buffetOptions_.biomes.empty()
        ? "minecraft:plains" : buffetOptions_.biomes.front();
    const world::WorldGeneratorType type = generatorType_;
    auto screen = std::make_shared<CustomizeBuffetLevelScreen>(
        self, openScreen_, biome,
        [this, type](const std::string& chosen) {
            buffetOptions_.biomeSourceType = "fixed";
            buffetOptions_.biomes = {chosen};
            buffetOptions_.generatorType = singleBiomeChunkGeneratorName(type);
        });
    openScreen_(screen);
}

void CreateWorldScreen::render(const DrawContext& context,
                               double mouseX, double mouseY) {
    renderDirtBackground(context);
    const DrawContext v = virtualContext(context);

    if (v.text) {
        v.text(getTitle(), uiWidth_ / 2, 20, 0xffffffffu, true, 1);
        const int cx = uiWidth_ / 2;
        if (moreOptionsOpen_) {
            // Java MoreOptionsDialog labels.
            v.text(translated("selectWorld.enterSeed"), cx - 100, 47,
                   0xffa0a0a0u, false, 1);
            v.text(translated("selectWorld.seedInfo"), cx - 100, 85,
                   0xffa0a0a0u, false, 1);
            if (mapFeaturesButton_ && mapFeaturesButton_->isVisible()) {
                v.text(translated("selectWorld.mapFeatures.info"), cx - 150,
                       122, 0xffa0a0a0u, false, 1);
            }
            if (generatorType_ == world::WorldGeneratorType::Amplified &&
                mapTypeButton_ && mapTypeButton_->isVisible()) {
                const std::string info = translated("generator.amplified.info");
                const int infoW = v.textWidth ? v.textWidth(info, 1) : 0;
                v.text(info, cx + 5 + 2, 122, 0xa0a0a0u, false, 1);
                (void)infoW;
            }
        } else {
            v.text(translated("selectWorld.enterName"), cx - 100, 47,
                   0xffa0a0a0u, false, 1);
            v.text(translated("selectWorld.resultFolder") + " " + saveDirectoryName_,
                   cx - 100, 85, 0xffa0a0a0u, false, 1);
            // Game mode description lines.
            static const char* const suffixes[] = {
                "survival", "hardcore", "creative",
            };
            const int idx = std::clamp(static_cast<int>(currentMode_), 0, 2);
            const std::string sfx = suffixes[idx];
            v.text(translated("selectWorld.gameMode." + sfx + ".line1"),
                   cx - 150, 122, 0xffa0a0a0u, false, 1);
            v.text(translated("selectWorld.gameMode." + sfx + ".line2"),
                   cx - 150, 134, 0xffa0a0a0u, false, 1);
            if (cheatsButton_ && cheatsButton_->isVisible()) {
                v.text(translated("selectWorld.allowCommands.info"),
                       cx - 150, 172, 0xffa0a0a0u, false, 1);
            }
        }
    }
    Screen::render(context, mouseX, mouseY);
}

bool CreateWorldScreen::keyPressed(int key) {
    // Java keyPressed: Enter always creates the world; onClose (ESC)
    // collapses the more-options view before leaving the screen.
    if (key == 257 || key == 335) {
        createWorld();
        return true;
    }
    if (key == 256) {
        if (moreOptionsOpen_) {
            setMoreOptionsOpen(false);
        } else {
            cancel();
        }
        return true;
    }
    return Screen::keyPressed(key);
}

} // namespace Client::Gui
