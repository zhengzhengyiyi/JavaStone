#pragma once

#include <filesystem>
#include <memory>
#include <string>

namespace Audio {

// Basic audio system interface for playing music and sounds
class AudioSystem {
public:
    AudioSystem() = default;
    virtual ~AudioSystem() = default;
    
    // Play a music file
    virtual void playMusic(const std::filesystem::path& musicFile) = 0;
    
    // Stop current music
    virtual void stopMusic() = 0;
    
    // Set music volume (0.0 to 1.0)
    virtual void setMusicVolume(float volume) = 0;
    
    // Check if music is currently playing
    virtual bool isPlaying() const = 0;
    
    // Update audio system (call each frame)
    virtual void update() = 0;
};

// Simple implementation that logs music events (placeholder for real audio)
class SimpleAudioSystem : public AudioSystem {
public:
    SimpleAudioSystem();
    ~SimpleAudioSystem() override;
    
    void playMusic(const std::filesystem::path& musicFile) override;
    void stopMusic() override;
    void setMusicVolume(float volume) override;
    bool isPlaying() const override;
    void update() override;
    
private:
    bool playing_ = false;
    float volume_ = 0.7f;
    std::string currentMusic_;
    int playTimer_ = 0; // Simulate music duration in ticks
};

}
