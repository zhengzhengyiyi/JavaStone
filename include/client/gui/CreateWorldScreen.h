#pragma once

#include "client/gui/Screen.h"
#include "world/WorldGenSettings.h"

#include <functional>
#include <map>
#include <memory>
#include <string>

namespace Client::Gui {

class CustomizeFlatLevelScreen;

// Java CreateWorldScreen: a main view (world name, Game Mode, Difficulty,
// "More World Options...") and a customize view (seed, structures, world
// type, bonus chest, allow cheats). Esc toggles the view / exits;
// Enter creates the world.
class CreateWorldScreen final : public Screen {
public:
    using BackHandler = std::function<void()>;
    using CreateHandler = std::function<void(const world::WorldCreationOptions&)>;
    using OpenScreenHandler = std::function<void(std::shared_ptr<Screen>)>;

    explicit CreateWorldScreen(BackHandler backHandler = {},
                               CreateHandler createHandler = {},
                               OpenScreenHandler openScreen = {},
                               std::string savesDirectory = {});

    void setSelf(std::shared_ptr<Screen> self);
    // Java CreateWorldScreen.recreateLevel(LevelProperties): prefills the
    // form from an existing world's creation options. Must be called
    // before init().
    void recreateLevel(const world::WorldCreationOptions& options);
    void init(int width, int height) override;
    void render(const DrawContext& context, double mouseX, double mouseY) override;
    void removed() override;
    bool keyPressed(int key) override;

protected:
    void initWidgets() override;

private:
    DrawContext virtualContext(const DrawContext& context) const;
    // Java WorldCreationContext getters.
    world::WorldCreationOptions getOptions() const;

    void createWorld();
    void cancel();
    void setMoreOptionsOpen(bool open);
    void updateGameModeCycle();
    void updateDifficultyCycle();
    void updateWorldTypeButton();
    void tweakDefaultsTo(int modeIndex);
    void updateCheatsButton();
    void cycleGameMode();
    void cycleDifficulty();
    void cycleWorldType();
    void openCustomizeScreen();
    void openFlatCustomize();
    void openBuffetCustomize();
    void openDimensionSeeds();
    void setGeneratorType(world::WorldGeneratorType type);
    void updateSaveFolderName();

    static bool isSingleBiomeType(world::WorldGeneratorType type);
    static const char* singleBiomeChunkGeneratorName(world::WorldGeneratorType type);

    enum class GameMode { Survival, Hardcore, Creative };

    BackHandler backHandler_;
    CreateHandler createHandler_;
    OpenScreenHandler openScreen_;
    std::string savesDirectory_;
    std::weak_ptr<Screen> self_;

    // ---- Java CreateWorldScreen fields ----
    std::string levelName_ = "New World";
    std::string saveDirectoryName_;
    GameMode currentMode_ = GameMode::Survival;
    int difficultyChosen_ = 2;   // field_24289
    int difficultyShown_ = 2;    // field_24290
    bool cheatsEnabled_ = false; // field_24288
    bool tweakedCheats_ = false; // field_24291 — mode change already applied
    bool moreOptionsOpen_ = false;
    bool hardcore_ = false;      // set when mode == Hardcore
    // field_24275: seed field text (parsed at create time, like Java's
    // MoreOptionsDialog.getGeneratorOptions).
    std::string seedText_ = "";
    // Optional Nether-only seed (empty = Nether follows the Overworld
    // seed). Edited via the Dimension Seeds dialog.
    std::string netherSeedText_;
    bool structures_ = true;     // field_24278
    bool bonusChest_ = false;    // field_24279
    world::WorldGeneratorType generatorType_ = world::WorldGeneratorType::Default;
    world::FlatWorldOptions flatOptions_;
    world::BuffetWorldOptions buffetOptions_;
    // Legacy/custom generator types not in the cycle set store here so the
    // "World Type" button can show "Custom".
    bool customGenerator_ = false;

    // ---- widget handles (rebuilt on view switch) ----
    std::shared_ptr<TextFieldWidget> nameField_;
    std::shared_ptr<TextFieldWidget> seedField_;
    std::shared_ptr<ButtonWidget> gameModeButton_;
    std::shared_ptr<ButtonWidget> difficultyButton_;
    std::shared_ptr<ButtonWidget> cheatsButton_;
    std::shared_ptr<ButtonWidget> moreOptionsButton_;
    std::shared_ptr<ButtonWidget> mapFeaturesButton_;
    std::shared_ptr<ButtonWidget> mapTypeButton_;
    std::shared_ptr<ButtonWidget> customizeButton_;
    std::shared_ptr<ButtonWidget> bonusItemsButton_;
    std::shared_ptr<ButtonWidget> dimensionSeedsButton_;
    std::shared_ptr<ButtonWidget> createButton_;
    std::shared_ptr<ButtonWidget> cancelButton_;

    float uiScale_ = 1.0f;
    int uiWidth_ = 854;
    int uiHeight_ = 480;
    int uiTextScale() const { return std::max(1, static_cast<int>(std::lround(uiScale_))); }

    // Java field_24292: whether this instance was created via
    // recreateLevel() — suppresses the default-name assignment.
    bool recreating_ = false;
};

} // namespace Client::Gui
