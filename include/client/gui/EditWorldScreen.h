#pragma once

#include "client/gui/Screen.h"

#include <filesystem>
#include <functional>
#include <string>

namespace Client::Gui {

// Mirrors Java's EditWorldScreen. Only the world-name field and save/cancel
// are implemented — the icon/backup/optimize buttons depend on infrastructure
// (world icons, backup storage, chunk optimization) that does not exist yet.
// commit() performs LevelStorage.renameLevel(): rewrites Data.LevelName in
// level.dat and reports true so the parent can reload its world list.
class EditWorldScreen final : public Screen {
public:
    using Callback = std::function<void(bool)>;

    EditWorldScreen(Callback callback, std::filesystem::path levelDirectory,
                    std::string levelName);

    void init(int width, int height) override;
    void render(const DrawContext& context, double mouseX, double mouseY) override;
    bool mouseClicked(double mouseX, double mouseY, int button) override;

private:
    void commit();

    Callback callback_;
    std::filesystem::path levelDirectory_;
    std::string levelName_;
    std::shared_ptr<TextFieldWidget> nameField_;
    std::shared_ptr<ButtonWidget> saveButton_;
};

}
