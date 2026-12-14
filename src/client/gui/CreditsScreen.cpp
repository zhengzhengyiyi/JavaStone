#include "client/gui/CreditsScreen.h"

#include <GLFW/glfw3.h>

#include <algorithm>
#include <cstdint>
#include <fstream>
#include <random>
#include <string>
#include <utility>

namespace Client::Gui {
namespace {

// §-format sequences are UTF-8 encoded (0xC2 0xA7 <code>) in the asset
// files; build them from bytes so the source stays encoding-agnostic.
std::string section(char code) {
    std::string out;
    out += static_cast<char>(0xC2);
    out += static_cast<char>(0xA7);
    out += code;
    return out;
}

// Java CreditsScreen.field_24260: WHITE + OBFUSCATED + GREEN + AQUA —
// the marker sequence in texts/end.txt that gets replaced by random
// obfuscated X's.
const std::string& obfuscationMarker() {
    static const std::string marker =
        section('f') + section('k') + section('a') + section('b') + section('3');
    return marker;
}

std::string replaceAll(std::string text, const std::string& from,
                       const std::string& to) {
    std::size_t pos = 0;
    while ((pos = text.find(from, pos)) != std::string::npos) {
        text.replace(pos, from.size(), to);
        pos += to.size();
    }
    return text;
}

// Active §-color code at the end of a line, carried onto wrapped
// continuations (Java Formatting.getFormatAtEnd — colors only).
std::string formatAtEnd(const std::string& text) {
    char active = 0;
    for (std::size_t i = 0; i + 2 < text.size();) {
        if (static_cast<unsigned char>(text[i]) == 0xC2 &&
            static_cast<unsigned char>(text[i + 1]) == 0xA7) {
            const char code = text[i + 2];
            if (code == 'r') active = 0;
            else if ((code >= '0' && code <= '9') ||
                     (code >= 'a' && code <= 'f')) active = code;
            i += 3;
        } else {
            ++i;
        }
    }
    return active ? section(active) : std::string();
}

// Java TextRenderer obfuscation (§k): every non-space char is drawn as
// a random glyph while the flag is active (§r clears it, color codes
// keep it). CreditsScreen reseeds the renderer's random per line per
// frame with m*4238972211 + time/4 — approximated here by substituting
// ASCII chars before draw (our renderer has no §k glyph path).
std::string obfuscateLine(const std::string& text, std::int64_t seed) {
    // Fast path: nothing to obfuscate without a §k code (UTF-8 C2 A7 6B).
    if (text.find("\xC2\xA7" "k") == std::string::npos &&
        text.find("\xA7" "k") == std::string::npos)
        return text;
    std::mt19937_64 rng(static_cast<std::uint64_t>(seed));
    static const char kChars[] =
        "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
    constexpr std::size_t kCharsLen = sizeof(kChars) - 1;
    std::string out;
    out.reserve(text.size());
    bool obfuscated = false;
    for (std::size_t i = 0; i < text.size();) {
        int len = 0;
        if (static_cast<unsigned char>(text[i]) == 0xC2 && i + 2 < text.size() &&
            static_cast<unsigned char>(text[i + 1]) == 0xA7) len = 2;
        else if (static_cast<unsigned char>(text[i]) == 0xA7) len = 1;
        if (len > 0 && i + len < text.size()) {
            const char code = text[i + len];
            const bool known =
                (code >= '0' && code <= '9') || (code >= 'a' && code <= 'f') ||
                code == 'k' || code == 'l' || code == 'm' || code == 'n' ||
                code == 'o' || code == 'r';
            if (known) {
                if (code == 'k') obfuscated = true;
                else if (code == 'r') obfuscated = false;
                out.append(text, i, len + 1);
                i += len + 1;
                continue;
            }
        }
        const unsigned char c = static_cast<unsigned char>(text[i]);
        if (obfuscated && c != ' ' && c < 0x80) {
            out += kChars[rng() % kCharsLen];
        } else {
            out += text[i];
        }
        ++i;
    }
    return out;
}

// Greedy word wrap at maxWidth pixels (§-sequences carry zero width in
// textWidth). Continuation lines inherit the previous line's §-color.
std::vector<std::string> wrapLine(const std::string& text, int maxWidth,
                                  const DrawContext& context) {
    std::vector<std::string> lines;
    const auto measure = [&](const std::string& s) {
        return context.textWidth ? context.textWidth(s, 1)
                                 : static_cast<int>(s.size()) * 6;
    };
    std::string current;
    std::size_t i = 0;
    auto flush = [&]() {
        lines.push_back(current);
        current = formatAtEnd(current);
    };
    while (i < text.size()) {
        // Next word: bytes up to the next ASCII space (§-codes stay
        // inside words — they never contain spaces).
        std::size_t j = i;
        while (j < text.size() && text[j] != ' ') ++j;
        std::string word = text.substr(i, j - i);
        i = j;
        if (i < text.size()) ++i;   // skip the separating space
        // Long unbreakable words get hard-split at the width limit.
        while (measure(word) > maxWidth && !word.empty()) {
            std::size_t cut = word.size();
            while (cut > 1 && measure(word.substr(0, cut)) > maxWidth) --cut;
            // Don't split a UTF-8/§ sequence.
            while (cut > 0 &&
                   (static_cast<unsigned char>(word[cut]) >= 0x80 ||
                    (cut + 2 < word.size() &&
                     static_cast<unsigned char>(word[cut]) == 0xC2 &&
                     static_cast<unsigned char>(word[cut + 1]) == 0xA7)))
                --cut;
            if (cut == 0) cut = 1;
            if (!current.empty()) flush();
            current += word.substr(0, cut);
            flush();
            word = word.substr(cut);
        }
        const std::string candidate =
            current.empty() ? word : current + " " + word;
        if (!current.empty() && measure(candidate) > maxWidth) {
            flush();
            current += word;
        } else {
            current = candidate;
        }
    }
    if (!current.empty() || lines.empty()) lines.push_back(current);
    return lines;
}

} // namespace

CreditsScreen::CreditsScreen(bool endCredits, std::string username,
                             std::filesystem::path assetsRoot,
                             CloseAction onClose)
    : Screen(""), endCredits_(endCredits), username_(std::move(username)),
      assetsRoot_(std::move(assetsRoot)), onClose_(std::move(onClose)) {
    if (!endCredits_) speed_ = 0.75f;
}

void CreditsScreen::init(int width, int height) {
    Screen::init(width, height);
    loadCredits();
}

void CreditsScreen::loadCredits() {
    if (creditsLoaded_) return;
    creditsLoaded_ = true;
    rawCredits_.clear();

    auto addWrapped = [&](const std::string& raw, bool centered) {
        // Store raw text; actual wrapping happens in wrapCredits() once
        // DrawContext::textWidth is available.
        if (raw.empty()) {
            rawCredits_.push_back({"", centered});
            return;
        }
        rawCredits_.push_back({raw, centered});
    };

    auto readLines = [&](const std::filesystem::path& path) {
        std::vector<std::string> out;
        std::ifstream file(path, std::ios::binary);
        std::string line;
        while (std::getline(file, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            out.push_back(line);
        }
        return out;
    };

    if (endCredits_) {
        // Java: texts/end.txt, PLAYERNAME substitution and the obfuscated
        // marker -> §f§k + 3-6 X's (Random seeded 8124371).
        const std::string marker = obfuscationMarker();
        const std::string whiteObf = section('f') + section('k');
        std::mt19937 rng(8124371u);
        std::uniform_int_distribution<int> xCount(3, 6);
        for (const std::string& raw :
             readLines(assetsRoot_ / "minecraft" / "texts" / "end.txt")) {
            std::string line = replaceAll(raw, "PLAYERNAME", username_);
            std::size_t pos = 0;
            while ((pos = line.find(marker, pos)) != std::string::npos) {
                std::string xes(static_cast<std::size_t>(xCount(rng)), 'X');
                line.replace(pos, marker.size(), whiteObf + xes);
                pos += whiteObf.size() + xes.size();
            }
            addWrapped(line, false);
            rawCredits_.push_back({"", false});
        }
        for (int i = 0; i < 8; ++i) rawCredits_.push_back({"", false});
    }

    // Java: texts/credits.txt always follows; "[C]" marks centered lines,
    // tabs expand to 4 spaces.
    for (std::string line :
         readLines(assetsRoot_ / "minecraft" / "texts" / "credits.txt")) {
        line = replaceAll(line, "PLAYERNAME", username_);
        line = replaceAll(line, "\t", "    ");
        bool centered = false;
        if (line.rfind("[C]", 0) == 0) {
            line = line.substr(3);
            centered = true;
        }
        addWrapped(line, centered);
        rawCredits_.push_back({"", centered});
    }
}

void CreditsScreen::wrapCredits(const DrawContext& context) {
    if (creditsWrapped_) return;
    creditsWrapped_ = true;
    credits_.clear();
    for (const CreditLine& raw : rawCredits_) {
        if (raw.text.empty()) {
            credits_.push_back({"", raw.centered});
            continue;
        }
        for (const std::string& piece : wrapLine(raw.text, 274, context)) {
            credits_.push_back({piece, raw.centered});
        }
    }
    creditsHeight_ = static_cast<int>(credits_.size()) * 12;
}

void CreditsScreen::tick() {
    // Java tick(): total scroll length / speed; close past the end.
    const float total =
        static_cast<float>(creditsHeight_ + height_ + height_ + 24) /
        speed_;
    time_ += 1.0f;
    if (time_ > total) close();
}

void CreditsScreen::close() {
    if (onClose_) onClose_();
}

void CreditsScreen::render(const DrawContext& context, double mouseX,
                           double mouseY) {
    wrapCredits(context);
    const int width = width_;
    const int height = height_;

    // Java renderBackground: options_background texture scrolling upward,
    // dimming toward black over the last stretch (the `j` factor).
    const float scroll = time_ * 0.5f * speed_;
    const int tile = 32;
    const int offset = static_cast<int>(scroll) % tile;
    if (context.image) {
        for (int y = -offset; y < height; y += tile) {
            for (int x = 0; x < width; x += tile) {
                context.image("minecraft/textures/gui/options_background.png",
                              x, y, std::min(tile, width - x),
                              std::min(tile, height - y),
                              0, 0, 16, 16, 16, 16, 0xffffffffu);
            }
        }
        // Java multiplies the background by j*96/255 — approximated with
        // a black overlay whose alpha follows the same curve.
        // Java: j = min(time*0.02, (k-20-time)*0.005), clamped to 1,
        // squared, *96/255 — the texture multiplier (fade-in, dim-out).
        const float k =
            static_cast<float>(creditsHeight_ + height + height + 24) /
            speed_;
        const float l = (k - 20.0f - time_) * 0.005f;
        float j = std::min(time_ * 0.02f, l);
        j = std::min(j, 1.0f);
        j = j * j * (96.0f / 255.0f);
        // Texture * j  ==  black overlay at alpha (1-j).
        const unsigned int dimAlpha = static_cast<unsigned int>(
            std::clamp((1.0f - j) * 255.0f, 0.0f, 255.0f));
        if (dimAlpha > 0 && context.fill) {
            context.fill(0, 0, width, height,
                         (dimAlpha << 24) | 0x000000u);
        }
    } else if (context.fill) {
        context.fill(0, 0, width, height, 0xff101418u);
    }

    // Java: whole content scrolls up by time*speed pixels.
    const float f = -time_ * speed_;
    const int logoX = width / 2 - 137;
    const int logoY = height + 50;
    const int textY = height + 150;

    if (context.image) {
        // Minecraft + edition title textures (same UVs as TitleScreen).
        context.image("minecraft/textures/gui/title/minecraft.png",
                      logoX, static_cast<int>(logoY + f), 155, 44,
                      0, 0, 155, 44, 256, 256, 0xffffffffu);
        context.image("minecraft/textures/gui/title/minecraft.png",
                      logoX + 155, static_cast<int>(logoY + f), 155, 44,
                      0, 45, 155, 44, 256, 256, 0xffffffffu);
        context.image("minecraft/textures/gui/title/edition.png",
                      logoX + 88, static_cast<int>(logoY + 37 + f), 98, 14,
                      0, 0, 98, 14, 128, 16, 0xffffffffu);
    }

    if (context.text) {
        for (std::size_t m = 0; m < credits_.size(); ++m) {
            const float y = textY + m * 12.0f + f;
            // Java visibility window: +20 bottom margin, top clipped.
            if (y + 12.0f + 8.0f <= 0.0f || y >= static_cast<float>(height))
                continue;
            const CreditLine& line = credits_[m];
            // Java: non-centered lines reseed the text RNG per frame so
            // §k sections shimmer; seed = m*4238972211 + time/4.
            const std::int64_t seed = static_cast<std::int64_t>(
                static_cast<float>(static_cast<std::int64_t>(m) * 4238972211LL) +
                time_ / 4.0f);
            const std::string display = obfuscateLine(line.text, seed);
            if (line.centered && context.textWidth) {
                const int w = context.textWidth(display, 1);
                context.text(display,
                             logoX + (274 - w) / 2,
                             static_cast<int>(y), 0xffffffffu, false, 1);
            } else {
                context.text(display, logoX, static_cast<int>(y),
                             0xffffffffu, false, 1);
            }
        }
    }

    Screen::render(context, mouseX, mouseY);
}

bool CreditsScreen::keyPressed(int key) {
    if (key == GLFW_KEY_ESCAPE) {
        close();
        return true;
    }
    return Screen::keyPressed(key);
}

} // namespace Client::Gui
