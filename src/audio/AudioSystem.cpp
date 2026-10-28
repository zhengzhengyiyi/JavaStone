#include "audio/AudioSystem.h"

#include <iostream>

namespace Audio {

SimpleAudioSystem::SimpleAudioSystem() {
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
}

void SimpleAudioSystem::stopMusic() {
    if (playing_) {
        playing_ = false;
        currentMusic_.clear();
        playTimer_ = 0;
    }
}

void SimpleAudioSystem::setMusicVolume(float volume) {
    volume_ = std::clamp(volume, 0.0f, 1.0f);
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
            playing_ = false;
            currentMusic_.clear();
            playTimer_ = 0;
        }
    }
}

}
