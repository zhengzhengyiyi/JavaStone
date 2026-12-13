#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace Client::Gui {

struct DrawContext {
    std::function<void(int, int, int, int, unsigned int)> fill;
    // Scissor-test rect in GUI pixels (top-left origin); resetClip() disables.
    // Used to clip list widgets to their bounds like Java's enableScissor.
    std::function<void(int, int, int, int)> clip;
    std::function<void()> resetClip;
    std::function<void(const std::string&, int, int, unsigned int, bool, int)> text;
    // Renderer::addRotatedText — see its comment for the transform order.
    // Args: text, pivotX, pivotY, angleDegrees, scale, color (0xAARRGGBB).
    std::function<void(const std::string&, float, float, float, float, unsigned int)> rotatedText;
    std::function<void(const std::string&, int, int, unsigned int, int, int, int, int, int)> clippedText;
    std::function<int(const std::string&, int)> textWidth;
    std::function<void(const std::string&, int, int, int, int, int, int, int, int, int, int, unsigned int)> image;
    // Java ItemRenderer.renderGlint: enchanted-item sparkle overlay drawn
    // over the [x,y,w,h] item rect with the rotated glint texture matrix
    // and additive (SRC_COLOR, ONE) blending. Args: x, y, w, h.
    std::function<void(int, int, int, int)> glint;
    std::function<void(const std::string&, const std::string&, const std::string&, int, int, int)> blockItem;
    // Java baked block-model item icon: renders the block's model elements
    // isometrically (frames, slabs, stairs) instead of the cube approx.
    // Arg: namespaced block name ("minecraft:end_portal_frame"), x, y, size.
    std::function<void(const std::string&, int, int, int)> blockModel;
    // Java BuiltinModelItemRenderer for GUI: items with a builtin/entity
    // model parent (shield, ...) have no sprite — render their entity
    // model cuboids isometrically. Arg: item id, x, y, size. No-op for
    // items without a builtin model.
    std::function<void(int, int, int, int)> builtinItem;
    // Vanilla crosshair: icons.png (0,0,15,15) at 3x with inverted blending.
    // Args: screen center x, y.
    std::function<void(int, int)> crosshair;
    // Renders the 3D player model into a screen-space rect (inventory preview).
    // Args: x, y, width, height (pixels), yawDegrees.
    std::function<void(int, int, int, int, float)> playerModel;
    std::function<void()> panorama;
};

class Widget {
public:
    virtual ~Widget() = default;

    virtual void render(const DrawContext& context, double mouseX, double mouseY) = 0;
    virtual bool mouseClicked(double mouseX, double mouseY, int button) = 0;
    virtual bool mouseMoved(double mouseX, double mouseY);
    virtual bool mouseReleased(double mouseX, double mouseY, int button);
    virtual bool keyPressed(int key) = 0;
    virtual bool charTyped(char character) { return false; }
    virtual bool changeFocus(bool focused) = 0;

    bool isMouseOver(double mouseX, double mouseY) const;
    void setBounds(int x, int y, int width, int height);
    void setVisible(bool visible);
    void setActive(bool active);
    bool isVisible() const;
    bool isActive() const;
    bool isFocused() const;

protected:
    int x_ = 0;
    int y_ = 0;
    int width_ = 0;
    int height_ = 0;
    bool visible_ = true;
    bool active_ = true;
    bool focused_ = false;
};

class ButtonWidget final : public Widget {
public:
    using PressAction = std::function<void()>;

    ButtonWidget(int x, int y, int width, int height, std::string label, PressAction action);
    void render(const DrawContext& context, double mouseX, double mouseY) override;
    bool mouseClicked(double mouseX, double mouseY, int button) override;
    bool keyPressed(int key) override;
    bool changeFocus(bool focused) override;

    const std::string& getLabel() const;
    void setLabel(std::string label);
    void setTextScale(int scale);
    void setMarquee(bool enabled);

private:
    std::string label_;
    PressAction action_;
    int textScale_ = 0;
    bool marquee_ = false;
};

class SliderWidget final : public Widget {
public:
    using ChangeAction = std::function<void(float)>;

    SliderWidget(int x, int y, int width, int height, std::string label,
                 float minimum, float maximum, float value, ChangeAction onChange = {});
    void render(const DrawContext& context, double mouseX, double mouseY) override;
    bool mouseClicked(double mouseX, double mouseY, int button) override;
    bool mouseMoved(double mouseX, double mouseY) override;
    bool mouseReleased(double mouseX, double mouseY, int button) override;
    bool keyPressed(int key) override;
    bool changeFocus(bool focused) override;

    float getValue() const;
    void setValue(float value);

private:
    void updateFromMouse(double mouseX);

    std::string label_;
    float minimum_;
    float maximum_;
    float value_;
    ChangeAction onChange_;
    bool dragging_ = false;
};

class ToggleWidget final : public Widget {
public:
    using ChangeAction = std::function<void(bool)>;

    ToggleWidget(int x, int y, int width, int height, std::string label,
                 bool value, ChangeAction onChange = {});
    void render(const DrawContext& context, double mouseX, double mouseY) override;
    bool mouseClicked(double mouseX, double mouseY, int button) override;
    bool keyPressed(int key) override;
    bool changeFocus(bool focused) override;

    bool getValue() const;
    void setValue(bool value);

private:
    std::string label_;
    bool value_;
    ChangeAction onChange_;
};

class TextFieldWidget final : public Widget {
public:
    using ChangeAction = std::function<void(const std::string&)>;

    TextFieldWidget(int x, int y, int width, int height, std::string label,
                    std::string text = "", ChangeAction onChange = {});
    void render(const DrawContext& context, double mouseX, double mouseY) override;
    bool mouseClicked(double mouseX, double mouseY, int button) override;
    bool keyPressed(int key) override;
    bool charTyped(char character) override;
    bool changeFocus(bool focused) override;

    const std::string& getText() const;
    void setText(std::string text);
    const std::string& getLabel() const;
    void setTextScale(int scale);
    // Java book screens show bare text on the page — no field background.
    void setDrawBackground(bool draw);

private:
    std::string label_;
    std::string text_;
    ChangeAction onChange_;
    int cursorPosition_ = 0;
    int scrollOffset_ = 0;
    int textScale_ = 2;
    bool drawBackground_ = true;
};

// Java PageTurnWidget: the book page arrows are 23x13 glyphs drawn from
// textures/gui/book.png (u=0/23 hover, v=192 next / 205 previous), not
// widgets.png buttons.
class PageTurnWidget final : public Widget {
public:
    using PressAction = std::function<void()>;

    PageTurnWidget(int x, int y, int width, int height, bool isNextPage,
                   PressAction action);
    void render(const DrawContext& context, double mouseX, double mouseY) override;
    bool mouseClicked(double mouseX, double mouseY, int button) override;
    bool keyPressed(int key) override;
    bool changeFocus(bool focused) override;

private:
    bool isNextPage_;
    PressAction action_;
};

class KeyBindWidget final : public Widget {
public:
    using BindAction = std::function<void(int)>;

    KeyBindWidget(int x, int y, int width, int height, std::string label, int key, BindAction onBind);
    void render(const DrawContext& context, double mouseX, double mouseY) override;
    bool mouseClicked(double mouseX, double mouseY, int button) override;
    bool keyPressed(int key) override;
    bool changeFocus(bool focused) override;

    int getKey() const;
    void setKey(int key);
    const std::string& getLabel() const;

private:
    std::string label_;
    int key_;
    BindAction onBind_;
    bool capturing_ = false;
    int textScale_ = 2;
};

class Screen : public std::enable_shared_from_this<Screen> {
public:
    explicit Screen(std::string title);
    virtual ~Screen() = default;

    virtual void init(int width, int height);
    virtual void tick();
    virtual void render(const DrawContext& context, double mouseX, double mouseY);
    virtual void removed();
    virtual bool shouldCloseOnEscape() const;
    // Mirrors Java's Screen.shouldPause(): when false the world keeps
    // simulating while this screen is open (e.g. inventory screens).
    virtual bool pausesGame() const { return true; }
    // When false MinecraftClient skips its always-on FPS/MEM overlay — the
    // in-game screen uses this to avoid doubling up with the F3 debug HUD.
    virtual bool showsPerformanceOverlay() const { return true; }

    virtual bool mouseClicked(double mouseX, double mouseY, int button);
    virtual bool mouseMoved(double mouseX, double mouseY);
    virtual bool mouseReleased(double mouseX, double mouseY, int button);
    virtual bool mouseScrolled(double amount);
    virtual bool keyPressed(int key);
    virtual bool charTyped(char character);
    bool resize(int width, int height);

    const std::string& getTitle() const;
    int getWidth() const;
    int getHeight() const;
    bool isInitialized() const;
    const std::vector<std::shared_ptr<Widget>>& getChildren() const;

protected:
    std::shared_ptr<Widget> addWidget(std::shared_ptr<Widget> widget);
    std::shared_ptr<ButtonWidget> addButton(std::shared_ptr<ButtonWidget> button);
    std::shared_ptr<TextFieldWidget> addTextField(std::shared_ptr<TextFieldWidget> textField);
    virtual void initWidgets();
    bool changeFocus(bool forward);
    // Java Screen.renderBackground(): tiled options_background dirt texture
    // (falls back to a dark fill when no image callback exists).
    void renderDirtBackground(const DrawContext& context) const;

    std::string title_;
    int width_ = 0;
    int height_ = 0;
    std::vector<std::shared_ptr<Widget>> children_;
    std::vector<std::shared_ptr<Widget>> focusableWidgets_;
    std::size_t focusedIndex_ = static_cast<std::size_t>(-1);
    bool initialized_ = false;
};

}