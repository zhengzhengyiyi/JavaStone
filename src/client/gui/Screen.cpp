#include "client/gui/Screen.h"
#include "render/Window.h"
#include "util/text/TextPackage.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <sstream>
#include <utility>

#include <GLFW/glfw3.h>

namespace Client::Gui {
namespace {

std::string translated(const std::string& key) {
    return Texts::TranslatableText(key).getString();
}

void renderWidgetText(const DrawContext& context, const std::string& text,
                      int x, int y, int width, int height,
                      unsigned int color, int scale, bool marquee) {
    if (!context.text) return;
    scale = std::max(scale, 1);
    const int availableWidth = std::max(0, width - 12);
    const int measuredWidth = context.textWidth ? context.textWidth(text, scale)
                                                : static_cast<int>(text.size()) * 8 * scale;
    const int textY = y + (height - 8 * scale) / 2;
    if (marquee && measuredWidth > availableWidth && context.clippedText) {
        static const auto marqueeEpoch = std::chrono::steady_clock::now();
        const double elapsed = std::chrono::duration<double>(
            std::chrono::steady_clock::now() - marqueeEpoch).count();
        const int travel = measuredWidth + availableWidth;
        const int offset = travel > 0 ? static_cast<int>(std::fmod(elapsed * 36.0, travel)) : 0;
        context.clippedText(text, x + 6 - measuredWidth + offset, textY, color, scale,
                            x + 6, y, availableWidth, height);
    } else {
        context.text(text, x + width / 2, textY, color, true, scale);
    }
}

}

bool Widget::isMouseOver(double mouseX, double mouseY) const {
    return active_ && visible_ && mouseX >= x_ && mouseY >= y_ &&
           mouseX < x_ + width_ && mouseY < y_ + height_;
}

bool Widget::mouseMoved(double, double) { return false; }
bool Widget::mouseReleased(double, double, int) { return false; }

void Widget::setBounds(int x, int y, int width, int height) {
    x_ = x;
    y_ = y;
    width_ = std::max(0, width);
    height_ = std::max(0, height);
}

void Widget::setVisible(bool visible) { visible_ = visible; }
void Widget::setActive(bool active) { active_ = active; }
bool Widget::isVisible() const { return visible_; }
bool Widget::isActive() const { return active_; }
bool Widget::isFocused() const { return focused_; }

ButtonWidget::ButtonWidget(int x, int y, int width, int height, std::string label, PressAction action)
    : label_(std::move(label)), action_(std::move(action)) {
    setBounds(x, y, width, height);
}

void ButtonWidget::render(const DrawContext& context, double mouseX, double mouseY) {
    if (!visible_) return;
    const bool hovered = isMouseOver(mouseX, mouseY) || focused_;
    if (context.image) {
        const int imageState = !active_ ? 0 : hovered ? 2 : 1;
        const int textureY = 46 + imageState * 20;
        context.image("minecraft/textures/gui/widgets.png", x_, y_, width_ / 2, height_,
                      0, textureY, 100, 20, 256, 256, 0xffffffffu);
        context.image("minecraft/textures/gui/widgets.png", x_ + width_ / 2, y_, width_ - width_ / 2, height_,
                      100, textureY, 100, 20, 256, 256, 0xffffffffu);
    } else if (context.fill) {
        const unsigned int background = !active_ ? 0xff555555u : hovered ? 0xff777777u : 0xff333333u;
        context.fill(x_, y_, width_, height_, background);
    }
    if (context.text) {
        const unsigned int color = active_ ? 0xffffffffu : 0xffaaaaaau;
        const int heightScale = std::max(1, height_ / 20);
        const int widthScale = label_.empty() ? heightScale : std::max(1, (width_ - 12) / (static_cast<int>(label_.size()) * 8));
        const int textScale = textScale_ > 0 ? textScale_ : std::min({6, heightScale, widthScale});
        renderWidgetText(context, label_, x_, y_, width_, height_, color, textScale, marquee_);
    }
}

bool ButtonWidget::mouseClicked(double mouseX, double mouseY, int button) {
    if (button != 0 || !isMouseOver(mouseX, mouseY)) return false;
    if (action_) action_();
    return true;
}

bool ButtonWidget::keyPressed(int key) {
    if (!active_ || !visible_ || !focused_ || (key != 257 && key != 32 && key != 335)) return false;
    if (action_) action_();
    return true;
}

bool ButtonWidget::changeFocus(bool focused) {
    if (!active_ || !visible_) return false;
    focused_ = focused;
    return focused_;
}

const std::string& ButtonWidget::getLabel() const { return label_; }
void ButtonWidget::setLabel(std::string label) { label_ = std::move(label); }
void ButtonWidget::setTextScale(int scale) { textScale_ = std::max(1, scale); }
void ButtonWidget::setMarquee(bool enabled) { marquee_ = enabled; }

SliderWidget::SliderWidget(int x, int y, int width, int height, std::string label,
                           float minimum, float maximum, float value, ChangeAction onChange)
    : label_(std::move(label)), minimum_(minimum), maximum_(maximum), value_(value),
      onChange_(std::move(onChange)) {
    setBounds(x, y, width, height);
    setValue(value);
}

void SliderWidget::render(const DrawContext& context, double mouseX, double mouseY) {
    if (!visible_) return;
    const bool hovered = isMouseOver(mouseX, mouseY) || focused_;
    const unsigned int background = !active_ ? 0xff555555u : hovered ? 0xff777777u : 0xff333333u;
    if (context.fill) context.fill(x_, y_, width_, height_, background);
    if (context.fill && maximum_ > minimum_) {
        const int trackWidth = std::max(0, width_ - 12);
        const int trackX = x_ + 6;
        const int trackY = y_ + height_ - 6;
        context.fill(trackX, trackY, trackWidth, 3, 0xff202020u);
        const float fraction = (value_ - minimum_) / (maximum_ - minimum_);
        context.fill(trackX, trackY, static_cast<int>(trackWidth * fraction), 3, 0xff70b5d9u);
    }
    if (context.text) {
        const std::string message = label_ + ": " + std::to_string(static_cast<int>(std::lround(value_)));
        renderWidgetText(context, message, x_, y_, width_, height_,
                         active_ ? 0xffffffffu : 0xffaaaaaau, 2, true);
    }
}

bool SliderWidget::mouseClicked(double mouseX, double mouseY, int button) {
    if (button != 0 || !isMouseOver(mouseX, mouseY)) return false;
    dragging_ = true;
    updateFromMouse(mouseX);
    return true;
}

bool SliderWidget::mouseMoved(double mouseX, double mouseY) {
    if (!dragging_) return false;
    updateFromMouse(mouseX);
    return true;
}

bool SliderWidget::mouseReleased(double, double, int button) {
    if (button != 0 || !dragging_) return false;
    dragging_ = false;
    return true;
}

bool SliderWidget::keyPressed(int key) {
    if (!active_ || !focused_ || (key != 263 && key != 262)) return false;
    setValue(value_ + (key == 263 ? -1.0f : 1.0f));
    return true;
}

bool SliderWidget::changeFocus(bool focused) {
    if (!active_ || !visible_) return false;
    focused_ = focused;
    return focused_;
}

float SliderWidget::getValue() const { return value_; }
void SliderWidget::setValue(float value) {
    const float clamped = std::clamp(value, minimum_, maximum_);
    if (clamped == value_) return;
    value_ = clamped;
    if (onChange_) onChange_(value_);
}

void SliderWidget::updateFromMouse(double mouseX) {
    if (width_ <= 12 || maximum_ <= minimum_) return;
    const double fraction = std::clamp((mouseX - (x_ + 6.0)) / (width_ - 12.0), 0.0, 1.0);
    setValue(minimum_ + static_cast<float>(fraction) * (maximum_ - minimum_));
}

ToggleWidget::ToggleWidget(int x, int y, int width, int height, std::string label,
                           bool value, ChangeAction onChange)
    : label_(std::move(label)), value_(value), onChange_(std::move(onChange)) {
    setBounds(x, y, width, height);
}

void ToggleWidget::render(const DrawContext& context, double mouseX, double mouseY) {
    if (!visible_) return;
    const bool hovered = isMouseOver(mouseX, mouseY) || focused_;
    const int imageState = !active_ ? 0 : hovered ? 2 : 1;
    const int textureY = 46 + imageState * 20;
    if (context.image) {
        context.image("minecraft/textures/gui/widgets.png", x_, y_, width_ / 2, height_,
                      0, textureY, 100, 20, 256, 256, 0xffffffffu);
        context.image("minecraft/textures/gui/widgets.png", x_ + width_ / 2, y_, width_ - width_ / 2, height_,
                      100, textureY, 100, 20, 256, 256, 0xffffffffu);
    } else if (context.fill) {
        context.fill(x_, y_, width_, height_, hovered ? 0xff777777u : 0xff333333u);
    }
    if (context.text) {
        const std::string message = label_ + ": " + translated(value_ ? "options.on" : "options.off");
        renderWidgetText(context, message, x_, y_, width_, height_,
                         active_ ? 0xffffffffu : 0xffaaaaaau, 2, true);
    }
}

bool ToggleWidget::mouseClicked(double mouseX, double mouseY, int button) {
    if (button != 0 || !isMouseOver(mouseX, mouseY)) return false;
    setValue(!value_);
    return true;
}

bool ToggleWidget::keyPressed(int key) {
    if (!active_ || !focused_ || (key != 257 && key != 32 && key != 335)) return false;
    setValue(!value_);
    return true;
}

bool ToggleWidget::changeFocus(bool focused) {
    if (!active_ || !visible_) return false;
    focused_ = focused;
    return focused_;
}

bool ToggleWidget::getValue() const { return value_; }
void ToggleWidget::setValue(bool value) {
    if (value_ == value) return;
    value_ = value;
    if (onChange_) onChange_(value_);
}

TextFieldWidget::TextFieldWidget(int x, int y, int width, int height, std::string label,
                                   std::string text, ChangeAction onChange)
    : label_(std::move(label)), text_(std::move(text)), onChange_(std::move(onChange)) {
    setBounds(x, y, width, height);
    cursorPosition_ = static_cast<int>(text_.size());
}

void TextFieldWidget::render(const DrawContext& context, double mouseX, double mouseY) {
    if (!visible_) return;
    const bool hovered = isMouseOver(mouseX, mouseY) || focused_;
    if (drawBackground_ && context.fill) {
        const unsigned int background = !active_ ? 0xff555555u : focused_ ? 0xff808080u : hovered ? 0xff777777u : 0xff333333u;
        context.fill(x_, y_, width_, height_, background);
    }

    if (context.text) {
        const int scale = std::max(textScale_, 1);
        const int textY = y_ + (height_ - 8 * scale) / 2;
        
        // Render label above the text field
        if (!label_.empty()) {
            context.text(label_, x_, y_ - 12, 0xffffffffu, false, 1);
        }
        
        // Render text
        const int availableWidth = width_ - 8;
        const int measuredWidth = context.textWidth ? context.textWidth(text_, scale) : static_cast<int>(text_.size()) * 8 * scale;

        // Calculate scroll offset
        int cursorX = context.textWidth ? context.textWidth(text_.substr(0, cursorPosition_), scale) : cursorPosition_ * 8 * scale;
        if (cursorX > availableWidth) {
            scrollOffset_ = cursorX - availableWidth;
        } else if (cursorX < scrollOffset_) {
            scrollOffset_ = cursorX;
        }
        
        // Render visible portion of text
        if (context.clippedText) {
            context.clippedText(text_, x_ + 4, textY, active_ ? 0xffffffffu : 0xffaaaaaau, scale,
                               x_ + 4, y_, availableWidth, height_);
        } else {
            context.text(text_, x_ + 4, textY, active_ ? 0xffffffffu : 0xffaaaaaau, false, scale);
        }

        // Render cursor if focused
        if (focused_ && context.fill) {
            const int cursorScreenX = x_ + 4 + cursorX - scrollOffset_;
            context.fill(cursorScreenX, textY + 2, 1, 6 * scale + 2, 0xffffffffu);
        }
    }
}

bool TextFieldWidget::mouseClicked(double mouseX, double mouseY, int button) {
    if (button != 0 || !isMouseOver(mouseX, mouseY)) return false;
    changeFocus(true);
    return true;
}

bool TextFieldWidget::keyPressed(int key) {
    if (!active_ || !visible_ || !focused_) return false;

    // Ctrl+C / Ctrl+X / Ctrl+V clipboard support (no selection range, so
    // copy/cut operate on the whole field contents).
    if (Render::Window::isControlDown()) {
        if (key == GLFW_KEY_C || key == GLFW_KEY_X) {
            Render::Window::setClipboardText(text_);
            if (key == GLFW_KEY_X) {
                text_.clear();
                cursorPosition_ = 0;
                if (onChange_) onChange_(text_);
            }
            return true;
        }
        if (key == GLFW_KEY_V) {
            std::string pasted = Render::Window::getClipboardText();
            // Keep printable bytes (incl. UTF-8 high bytes) — same range
            // charTyped accepts.
            pasted.erase(std::remove_if(pasted.begin(), pasted.end(),
                [](char c) {
                    const auto b = static_cast<unsigned char>(c);
                    return b < 32 || b == 127;
                }), pasted.end());
            if (!pasted.empty()) {
                text_.insert(static_cast<std::size_t>(cursorPosition_), pasted);
                cursorPosition_ += static_cast<int>(pasted.size());
                if (onChange_) onChange_(text_);
            }
            return true;
        }
    }

    // UTF-8 helpers: cursor positions must land on character boundaries,
    // never inside a multi-byte sequence.
    const auto isCont = [this](int i) {
        return i >= 0 && i < static_cast<int>(text_.size()) &&
               (static_cast<unsigned char>(text_[i]) & 0xC0) == 0x80;
    };

    if (key == 259) { // Backspace: delete the whole char before cursor
        if (cursorPosition_ > 0) {
            int start = cursorPosition_ - 1;
            while (start > 0 && isCont(start)) --start;
            text_.erase(static_cast<std::size_t>(start),
                        static_cast<std::size_t>(cursorPosition_ - start));
            cursorPosition_ = start;
            if (onChange_) onChange_(text_);
        }
        return true;
    }

    if (key == 261) { // Delete: delete the whole char at cursor
        if (cursorPosition_ < static_cast<int>(text_.size())) {
            int end = cursorPosition_ + 1;
            while (end < static_cast<int>(text_.size()) && isCont(end)) ++end;
            text_.erase(static_cast<std::size_t>(cursorPosition_),
                        static_cast<std::size_t>(end - cursorPosition_));
            if (onChange_) onChange_(text_);
        }
        return true;
    }

    if (key == 263) { // Left arrow: to the start of the previous char
        if (cursorPosition_ > 0) {
            int start = cursorPosition_ - 1;
            while (start > 0 && isCont(start)) --start;
            cursorPosition_ = start;
        }
        return true;
    }

    if (key == 262) { // Right arrow: past the next char
        if (cursorPosition_ < static_cast<int>(text_.size())) {
            int end = cursorPosition_ + 1;
            while (end < static_cast<int>(text_.size()) && isCont(end)) ++end;
            cursorPosition_ = end;
        }
        return true;
    }
    
    if (key == 268) { // Home
        cursorPosition_ = 0;
        return true;
    }
    
    if (key == 269) { // End
        cursorPosition_ = static_cast<int>(text_.size());
        return true;
    }
    
    return false;
}

bool TextFieldWidget::changeFocus(bool focused) {
    if (!active_ || !visible_) return false;
    focused_ = focused;
    return focused_;
}

bool TextFieldWidget::charTyped(char character) {
    if (!active_ || !visible_ || !focused_) return false;

    // Don't handle backspace or other control characters here. Bytes
    // >= 128 pass through so pasted/typed UTF-8 isn't dropped.
    const auto byte = static_cast<unsigned char>(character);
    if (byte < 32 || byte == 127) return false;

    text_.insert(cursorPosition_, 1, character);
    cursorPosition_++;
    if (onChange_) onChange_(text_);
    return true;
}

const std::string& TextFieldWidget::getText() const { return text_; }
void TextFieldWidget::setText(std::string text) {
    text_ = std::move(text);
    cursorPosition_ = static_cast<int>(text_.size());
    if (onChange_) onChange_(text_);
}
const std::string& TextFieldWidget::getLabel() const { return label_; }
void TextFieldWidget::setTextScale(int scale) { textScale_ = std::max(scale, 1); }
void TextFieldWidget::setDrawBackground(bool draw) { drawBackground_ = draw; }

PageTurnWidget::PageTurnWidget(int x, int y, int width, int height,
                               bool isNextPage, PressAction action)
    : isNextPage_(isNextPage), action_(std::move(action)) {
    setBounds(x, y, width, height);
}

void PageTurnWidget::render(const DrawContext& context, double mouseX,
                            double mouseY) {
    if (!visible_ || !context.image) return;
    // Java PageTurnWidget.renderButton: u = 0 (+23 hovered), v = 192 next /
    // 205 previous, sampled from book.png's 23x13 arrow region.
    const int u = isMouseOver(mouseX, mouseY) ? 23 : 0;
    const int v = isNextPage_ ? 192 : 205;
    context.image("minecraft/textures/gui/book.png", x_, y_, width_, height_,
                  u, v, 23, 13, 256, 256, 0xffffffffu);
}

bool PageTurnWidget::mouseClicked(double mouseX, double mouseY, int button) {
    if (button != 0 || !isMouseOver(mouseX, mouseY)) return false;
    if (action_) action_();
    return true;
}

bool PageTurnWidget::keyPressed(int key) {
    if (!active_ || !visible_ || !focused_ || (key != 257 && key != 32 && key != 335)) return false;
    if (action_) action_();
    return true;
}

bool PageTurnWidget::changeFocus(bool focused) {
    if (!active_ || !visible_) return false;
    focused_ = focused;
    return focused_;
}

// KeyBindWidget implementation
KeyBindWidget::KeyBindWidget(int x, int y, int width, int height, std::string label, int key, BindAction onBind)
    : label_(std::move(label)), key_(key), onBind_(std::move(onBind)) {
    setBounds(x, y, width, height);
}

void KeyBindWidget::render(const DrawContext& context, double mouseX, double mouseY) {
    if (!visible_ || !active_) return;
    
    const bool hovered = isMouseOver(mouseX, mouseY);
    const unsigned int color = focused_ ? 0xffffffffu : (hovered ? 0xffe0e0e0u : 0xffa0a0a0u);
    
    if (context.fill) {
        context.fill(x_, y_, width_, height_, focused_ ? 0xff800080u : (hovered ? 0xff606060u : 0xff505050u));
    }
    
    if (context.text) {
        std::string keyName;
        if (capturing_) {
            keyName = "> " + label_ + " <";
        } else {
            // Convert key code to name
            switch (key_) {
                case GLFW_KEY_LEFT_CONTROL: keyName = "L. CONTROL"; break;
                case GLFW_KEY_RIGHT_CONTROL: keyName = "R. CONTROL"; break;
                case GLFW_KEY_LEFT_SHIFT: keyName = "L. SHIFT"; break;
                case GLFW_KEY_RIGHT_SHIFT: keyName = "R. SHIFT"; break;
                case GLFW_KEY_LEFT_ALT: keyName = "L. ALT"; break;
                case GLFW_KEY_RIGHT_ALT: keyName = "R. ALT"; break;
                case GLFW_KEY_SPACE: keyName = "SPACE"; break;
                case GLFW_KEY_ESCAPE: keyName = "ESC"; break;
                case GLFW_KEY_ENTER: keyName = "ENTER"; break;
                case GLFW_KEY_TAB: keyName = "TAB"; break;
                case GLFW_KEY_BACKSPACE: keyName = "BACKSPACE"; break;
                case GLFW_KEY_DELETE: keyName = "DELETE"; break;
                case GLFW_KEY_INSERT: keyName = "INSERT"; break;
                case GLFW_KEY_HOME: keyName = "HOME"; break;
                case GLFW_KEY_END: keyName = "END"; break;
                case GLFW_KEY_PAGE_UP: keyName = "PG UP"; break;
                case GLFW_KEY_PAGE_DOWN: keyName = "PG DN"; break;
                default:
                    if (key_ >= GLFW_KEY_F1 && key_ <= GLFW_KEY_F25) {
                        keyName = "F" + std::to_string(key_ - GLFW_KEY_F1 + 1);
                    } else if (key_ >= GLFW_KEY_A && key_ <= GLFW_KEY_Z) {
                        keyName = std::string(1, 'A' + (key_ - GLFW_KEY_A));
                    } else if (key_ >= GLFW_KEY_0 && key_ <= GLFW_KEY_9) {
                        keyName = std::to_string(key_ - GLFW_KEY_0);
                    } else {
                        keyName = "KEY " + std::to_string(key_);
                    }
                    break;
            }
        }
        
        context.text(label_ + ": " + keyName, x_ + width_ / 2, y_ + height_ / 2, color, true, textScale_);
    }
}

bool KeyBindWidget::mouseClicked(double mouseX, double mouseY, int button) {
    if (!visible_ || !active_ || button != 0) return false;
    if (!isMouseOver(mouseX, mouseY)) return false;
    
    capturing_ = !capturing_;
    if (!capturing_) {
        // Cancel capture if clicked again
        return true;
    }
    
    focused_ = true;
    return true;
}

bool KeyBindWidget::keyPressed(int key) {
    if (!visible_ || !active_ || !focused_) return false;
    
    if (capturing_) {
        // Don't allow ESC to bind
        if (key == 256) { // ESC
            capturing_ = false;
            return true;
        }
        
        // Bind the key
        key_ = key;
        capturing_ = false;
        if (onBind_) onBind_(key_);
        return true;
    }
    
    // If not capturing, let parent handle
    return false;
}

bool KeyBindWidget::changeFocus(bool focused) {
    if (!active_ || !visible_) return false;
    if (!focused) capturing_ = false;
    focused_ = focused;
    return focused_;
}

int KeyBindWidget::getKey() const { return key_; }
void KeyBindWidget::setKey(int key) { key_ = key; }
const std::string& KeyBindWidget::getLabel() const { return label_; }

Screen::Screen(std::string title) : title_(std::move(title)) {}

void Screen::init(int width, int height) {
    width_ = std::max(0, width);
    height_ = std::max(0, height);
    children_.clear();
    focusableWidgets_.clear();
    focusedIndex_ = static_cast<std::size_t>(-1);
    initWidgets();
    initialized_ = true;
}

void Screen::tick() {}

void Screen::render(const DrawContext& context, double mouseX, double mouseY) {
    for (const auto& child : children_) child->render(context, mouseX, mouseY);
}

void Screen::renderDirtBackground(const DrawContext& context) const {
    constexpr const char* kBackgroundTexture =
        "minecraft/textures/gui/options_background.png";
    if (context.image) {
        for (int y = 0; y < height_; y += 32) {
            for (int x = 0; x < width_; x += 32) {
                context.image(kBackgroundTexture, x, y,
                              std::min(32, width_ - x), std::min(32, height_ - y),
                              0, 0, 16, 16, 16, 16, 0xffffffffu);
            }
        }
    } else if (context.fill) {
        context.fill(0, 0, width_, height_, 0xff202020u);
    }
}

void Screen::removed() {}
bool Screen::shouldCloseOnEscape() const { return true; }

bool Screen::mouseClicked(double mouseX, double mouseY, int button) {
    for (auto child = children_.rbegin(); child != children_.rend(); ++child) {
        if ((*child)->mouseClicked(mouseX, mouseY, button)) return true;
    }
    return false;
}

bool Screen::mouseMoved(double mouseX, double mouseY) {
    bool handled = false;
    for (const auto& child : children_) handled = child->mouseMoved(mouseX, mouseY) || handled;
    for (std::size_t index = 0; index < focusableWidgets_.size(); ++index) {
        if (focusableWidgets_[index]->isMouseOver(mouseX, mouseY)) {
            focusedIndex_ = index;
            for (std::size_t other = 0; other < focusableWidgets_.size(); ++other) {
                focusableWidgets_[other]->changeFocus(other == index);
            }
            return true;
        }
    }
    return handled;
}

bool Screen::mouseScrolled(double) {
    return false;
}

bool Screen::mouseReleased(double mouseX, double mouseY, int button) {
    bool handled = false;
    for (const auto& child : children_) handled = child->mouseReleased(mouseX, mouseY, button) || handled;
    return handled;
}

bool Screen::keyPressed(int key) {
    if (key == 256 && shouldCloseOnEscape()) {
        removed();
        return true;
    }
    if (key == 258 || key == 264) return changeFocus(true);
    if (key == 265) return changeFocus(false);
    if (focusedIndex_ < focusableWidgets_.size() && focusableWidgets_[focusedIndex_]->keyPressed(key)) return true;
    for (const auto& child : children_) {
        if (child->keyPressed(key)) return true;
    }
    return false;
}

bool Screen::charTyped(char character) {
    if (focusedIndex_ < focusableWidgets_.size() && focusableWidgets_[focusedIndex_]->charTyped(character)) return true;
    for (const auto& child : children_) {
        if (child->charTyped(character)) return true;
    }
    return false;
}

bool Screen::resize(int width, int height) {
    if (width < 0 || height < 0) return false;
    init(width, height);
    return true;
}

const std::string& Screen::getTitle() const { return title_; }
int Screen::getWidth() const { return width_; }
int Screen::getHeight() const { return height_; }
bool Screen::isInitialized() const { return initialized_; }
const std::vector<std::shared_ptr<Widget>>& Screen::getChildren() const { return children_; }

std::shared_ptr<Widget> Screen::addWidget(std::shared_ptr<Widget> widget) {
    children_.push_back(widget);
    focusableWidgets_.push_back(std::move(widget));
    return children_.back();
}

std::shared_ptr<ButtonWidget> Screen::addButton(std::shared_ptr<ButtonWidget> button) {
    addWidget(button);
    return button;
}

std::shared_ptr<TextFieldWidget> Screen::addTextField(std::shared_ptr<TextFieldWidget> textField) {
    addWidget(textField);
    return textField;
}

void Screen::initWidgets() {}

bool Screen::changeFocus(bool forward) {
    if (focusableWidgets_.empty()) return false;
    const std::size_t count = focusableWidgets_.size();
    for (std::size_t attempt = 0; attempt < count; ++attempt) {
        if (focusedIndex_ < count) focusableWidgets_[focusedIndex_]->changeFocus(false);
        if (focusedIndex_ >= count) focusedIndex_ = forward ? 0 : count - 1;
        else if (forward) focusedIndex_ = (focusedIndex_ + 1) % count;
        else focusedIndex_ = focusedIndex_ == 0 ? count - 1 : focusedIndex_ - 1;
        if (focusableWidgets_[focusedIndex_]->changeFocus(true)) return true;
    }
    focusedIndex_ = static_cast<std::size_t>(-1);
    return false;
}

}