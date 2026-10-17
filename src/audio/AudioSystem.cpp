#include "audio/AudioSystem.h"

#include <iostream>

namespace Audio {

SimpleAudioSystem::SimpleAudioSystem() {
    std::cout << "[Audio] Audio system initialized" << std::endl;
}

SimpleAudioSystem::~SimpleAudioSystem() {
    if (playing_) {
        stopMusic();
    }
}

void SimpleAudioSystem::playMusic(const std::filesystem::path& musicFile) {
    currentMusic_ = musicFile.string();
    playing_ = true;
    playTimer_ = 0;
    std::cout << "[Audio] Playing music: " << currentMusic_ << " (volume: " << volume_ << ")" << std::endl;
}

void SimpleAudioSystem::stopMusic() {
    if (playing_) {
        std::cout << "[Audio] Stopping music: " << currentMusic_ << " (played for " << playTimer_ << " ticks)" << std::endl;
        playing_ = false;
        currentMusic_.clear();
        playTimer_ = 0;
    }
}

void SimpleAudioSystem::setMusicVolume(float volume) {
    volume_ = std::clamp(volume, 0.0f, 1.0f);
    std::cout << "[Audio] Music volume set to: " << volume_ << std::endl;
}

bool SimpleAudioSystem::isPlaying() const {
    return playing_;
}

void SimpleAudioSystem::update() {
    if (playing_) {
        playTimer_++;
        // Simulate music ending after ~12000 ticks (10 minutes at 20 ticks per second)
        // For testing, we'll make it shorter - say 600 ticks (30 seconds)
        if (playTimer_ > 600) {
            std::cout << "[Audio] Music finished naturally" << std::endl;
            playing_ = false;
            currentMusic_.clear();
            playTimer_ = 0;
        }
    }
}

}
