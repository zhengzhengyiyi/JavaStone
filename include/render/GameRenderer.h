#pragma once

namespace Render {

class GameRenderer {
public:
    GameRenderer();
    ~GameRenderer();

    void initialize();
    void render();
    void shutdown();

private:
};

}
