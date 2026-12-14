#pragma once

#include "client/gui/Screen.h"

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <thread>

namespace Client::Gui {

// Dimension Seeds dialog opened from CreateWorldScreen: separate text
// fields for the Overworld and Nether seeds (End always follows the
// Overworld), plus an "Auto Speedrun Seed" toggle that runs
// world::SpeedrunSeedSearch on a worker thread and fills the fields
// with the first seed pair meeting the speedrun criteria. The search
// only finds seeds — world generation itself is unchanged.
class DimensionSeedsScreen final : public Screen {
public:
    using OpenScreenHandler = std::function<void(std::shared_ptr<Screen>)>;
    using SeedsHandler =
        std::function<void(const std::string& overworldSeedText,
                           const std::string& netherSeedText)>;

    DimensionSeedsScreen(std::shared_ptr<Screen> parent,
                         OpenScreenHandler openScreen,
                         std::string overworldSeedText,
                         std::string netherSeedText,
                         SeedsHandler onDone);
    ~DimensionSeedsScreen() override;

    void init(int width, int height) override;
    void render(const DrawContext& context, double mouseX, double mouseY) override;
    void removed() override;
    void tick() override;
    bool keyPressed(int key) override;

protected:
    void initWidgets() override;

private:
    DrawContext virtualContext(const DrawContext& context) const;
    void confirm();
    void cancel();
    void setAutoSearch(bool enabled);
    void updateAutoButton();
    void startSearch();
    void stopSearch();
    void applyFoundSeeds();

    std::shared_ptr<Screen> parent_;
    OpenScreenHandler openScreen_;
    SeedsHandler onDone_;
    std::string overworldSeedText_;
    std::string netherSeedText_;

    float uiScale_ = 1.0f;
    int uiWidth_ = 854;
    int uiHeight_ = 480;
    int uiTextScale() const { return std::max(1, static_cast<int>(std::lround(uiScale_))); }

    std::shared_ptr<TextFieldWidget> overworldField_;
    std::shared_ptr<TextFieldWidget> netherField_;
    std::shared_ptr<ButtonWidget> autoButton_;
    std::shared_ptr<ButtonWidget> confirmButton_;

    bool autoSearch_ = false;
    bool seedsApplied_ = false;

    // Worker-thread search state — atomics only; the thread never
    // touches widgets.
    std::thread searchThread_;
    std::atomic<bool> searchCancel_{false};
    std::atomic<bool> searchDone_{false};
    std::atomic<bool> searchFound_{false};
    std::atomic<std::int64_t> searchTried_{0};
    std::atomic<std::int64_t> foundOverworld_{0};
    std::atomic<std::int64_t> foundNether_{0};
};

} // namespace Client::Gui
