#pragma once

#include "client/gui/Screen.h"

#include <chrono>

namespace Client::Gui {

class Overlay {
public:
    virtual ~Overlay() = default;

    virtual void render(const DrawContext& context, double mouseX, double mouseY, float delta) = 0;
    virtual bool pausesGame() const { return true; }
};

}
