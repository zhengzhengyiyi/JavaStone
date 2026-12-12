#pragma once

#include "client/gui/Screen.h"
#include "render/FontProvider.h"
#include "render/PlayerEntityRenderer.h"
#include "render/TextureManager.h"

#include <chrono>
#include <memory>
#include <filesystem>
#include <string>
#include <vector>

namespace Render {

class ShaderProgram;

class Renderer {
public:
    Renderer();
    ~Renderer();

    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    void initialize(const std::filesystem::path& assetRoot = "assets");
    void shutdown();
    void clear();
    void beginGui(int width, int height);
    Client::Gui::DrawContext createDrawContext();
    void flushGui();

private:
    void flushGuiImpl(unsigned int srcRGB, unsigned int dstRGB,
                      unsigned int srcA, unsigned int dstA);
    void drawCrosshair(int cx, int cy);
    void addRectangle(float x, float y, float width, float height, unsigned int color);
    void addImage(const std::string& asset, int x, int y, int width, int height,
                  int u, int v, int sourceWidth, int sourceHeight,
                  int textureWidth, int textureHeight, unsigned int tint);
    void addBlockItem(const std::string& topTexture, const std::string& xSideTexture,
                      const std::string& zSideTexture, int x, int y, int size);
    // Java ItemRenderer.renderGuiItem for block items: bakes the block
    // model's elements into an isometric icon (13px frames, slabs, ...)
    // instead of the addBlockItem cube approximation. Falls back to the
    // cube when the model has no elements.
    void addBlockModelItem(const std::string& blockName, int x, int y, int size);
    // Java BuiltinModelItemRenderer in GUI: builtin/entity items (the
    // shield) have no baked sprite; emit their entity-model cuboids into
    // the isometric GUI batch, far-to-near like addBlockModelItem.
    // Arg: item id, x, y, size. No-op for items without a builtin model.
    void addBuiltinItemModel(int itemId, int x, int y, int size);
    // Java ItemRenderer.renderGlint port: two additive passes of the
    // enchanted_item_glint texture over the item rect under rotated,
    // scrolling texture transforms.
    void drawGlint(int x, int y, int width, int height);
    void addText(const std::string& text, int x, int y, unsigned int color, bool centered, int scale);
    // Java RenderSystem pushMatrix/translate/rotate/scale text effects
    // (e.g. the title-screen splash): draws `text` centered on the local
    // origin's 8px line, then maps local pixels through
    // pivot + rotate(angleDegrees) * scale. `color` is 0xAARRGGBB.
    void addRotatedText(const std::string& text, float pivotX, float pivotY,
                        float angleDegrees, float scale, unsigned int color);
    unsigned int loadTexture(const std::string& asset);
    void loadPanorama();
    void updatePanoramaVertices(float panoramaTime);
    void renderPanorama();

    std::unique_ptr<ShaderProgram> guiProgram_;
    std::unique_ptr<ShaderProgram> panoramaProgram_;
    std::unique_ptr<TextureManager> textureManager_;
    FontProvider fontProvider_;
    std::unique_ptr<PlayerEntityRenderer> playerPreviewRenderer_;
    unsigned int guiVertexArray_ = 0;
    unsigned int guiVertexBuffer_ = 0;
    unsigned int panoramaVertexArray_ = 0;
    unsigned int panoramaVertexBuffer_ = 0;
    std::vector<float> guiVertices_;
    std::filesystem::path assetRoot_;
    int batchTexture_ = -1;
    std::string batchTextureKey_;
    bool panoramaLoaded_ = false;
    int guiWidth_ = 0;
    int guiHeight_ = 0;
    std::chrono::steady_clock::time_point panoramaStart_{};
};

}
