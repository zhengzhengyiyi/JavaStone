#pragma once

#include "audio/AudioSystem.h"

#include <filesystem>
#include <memory>
#include <random>

namespace Client {

enum class MusicType {
    MENU,
    GAME,
    CREATIVE,
    CREDITS,
    NETHER,
    END_BOSS,
    END,
    UNDER_WATER
};

class MusicTracker {
public:
    explicit MusicTracker(std::shared_ptr<Audio::AudioSystem> audioSystem);
    ~MusicTracker() = default;

    // Tick the music tracker (call each frame)
    void tick();

    // Play a specific music type
    void play(MusicType type);

    // Stop current music
    void stop();

    // Check if currently playing a specific type
    bool isPlayingType(MusicType type) const;

    // Set the current music type (based on game state)
    void setCurrentType(MusicType type);

    // Volume control
    void setVolume(float volume);
    void setMusicVolume(float volume);
    void setSoundVolume(float volume);

private:
    std::shared_ptr<Audio::AudioSystem> audioSystem_;
    MusicType currentType_ = MusicType::MENU;
    MusicType playingType_ = MusicType::MENU;
    int timeUntilNextSong_ = 100;
    std::mt19937 random_;
    float masterVolume_ = 1.0f;
    float musicVolume_ = 0.7f;
    float soundVolume_ = 1.0f;

    // Get music file path for a given type
    std::filesystem::path getMusicFile(MusicType type) const;

    // Get min delay for music type (in ticks)
    int getMinDelay(MusicType type) const;

    // Get max delay for music type (in ticks)
    int getMaxDelay(MusicType type) const;

    // Get random int in range [min, max]
    int randomInt(int min, int max);
};

}
