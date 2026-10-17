#include "client/MusicTracker.h"

#include <algorithm>
#include <filesystem>
#include <iostream>

namespace Client {

MusicTracker::MusicTracker(std::shared_ptr<Audio::AudioSystem> audioSystem)
    : audioSystem_(std::move(audioSystem)), random_(std::random_device{}()) {
    // Initialize with default volumes
    audioSystem_->setMusicVolume(masterVolume_ * musicVolume_);
}

void MusicTracker::tick() {
    static int tickCount = 0;
    tickCount++;
    
    // Update audio system to check if music finished
    audioSystem_->update();
    
    if (audioSystem_->isPlaying()) {
        // Check if we need to change music type
        if (playingType_ != currentType_) {
            std::cout << "[MusicTracker] Music type changed from " << static_cast<int>(playingType_) 
                      << " to " << static_cast<int>(currentType_) << ", stopping current music" << std::endl;
            audioSystem_->stopMusic();
            timeUntilNextSong_ = randomInt(0, getMinDelay(currentType_) / 2);
        }
    }
    
    timeUntilNextSong_ = std::min(timeUntilNextSong_, getMaxDelay(currentType_));
    
    if (!audioSystem_->isPlaying() && timeUntilNextSong_-- <= 0) {
        std::cout << "[MusicTracker] Tick " << tickCount << ": Playing music (delay: " << timeUntilNextSong_ << ")" << std::endl;
        play(currentType_);
    }
}

void MusicTracker::play(MusicType type) {
    const auto musicFile = getMusicFile(type);
    std::cout << "[MusicTracker] Attempting to play music type " << static_cast<int>(type) 
              << " from file: " << musicFile << std::endl;
    
    // For now, play music even if file doesn't exist (placeholder behavior)
    // In a real implementation, this would only play if the file exists
    audioSystem_->playMusic(musicFile);
    playingType_ = type;
    timeUntilNextSong_ = INT_MAX;
}

void MusicTracker::stop() {
    if (audioSystem_->isPlaying()) {
        audioSystem_->stopMusic();
        playingType_ = MusicType::MENU;
        timeUntilNextSong_ = 0;
    }
}

bool MusicTracker::isPlayingType(MusicType type) const {
    return playingType_ == type && audioSystem_->isPlaying();
}

void MusicTracker::setCurrentType(MusicType type) {
    currentType_ = type;
}

void MusicTracker::setVolume(float volume) {
    masterVolume_ = volume;
    // Re-apply with current music volume
    audioSystem_->setMusicVolume(masterVolume_ * musicVolume_);
}

void MusicTracker::setMusicVolume(float volume) {
    musicVolume_ = volume;
    // Combined volume = master * music
    audioSystem_->setMusicVolume(masterVolume_ * musicVolume_);
}

void MusicTracker::setSoundVolume(float volume) {
    soundVolume_ = volume;
    // Sound effects volume (currently just stored, not applied)
}

std::filesystem::path MusicTracker::getMusicFile(MusicType type) const {
    // Based on Java's SoundEvents
    switch (type) {
        case MusicType::MENU:
            return "assets/minecraft/sounds/music/menu/menu1.ogg";
        case MusicType::GAME:
            return "assets/minecraft/sounds/music/game/calm1.ogg";
        case MusicType::CREATIVE:
            return "assets/minecraft/sounds/music/game/creative1.ogg";
        case MusicType::CREDITS:
            return "assets/minecraft/sounds/music/game/credits/end.ogg";
        case MusicType::NETHER:
            return "assets/minecraft/sounds/music/game/nether/nether1.ogg";
        case MusicType::END_BOSS:
            return "assets/minecraft/sounds/music/game/end/boss.ogg";
        case MusicType::END:
            return "assets/minecraft/sounds/music/game/end/end.ogg";
        case MusicType::UNDER_WATER:
            return "assets/minecraft/sounds/music/game/underwater/underwater1.ogg";
        default:
            return "assets/minecraft/sounds/music/menu/menu1.ogg";
    }
}

int MusicTracker::getMinDelay(MusicType type) const {
    // Based on Java's MusicType delays (in ticks)
    // Reduced for testing purposes
    switch (type) {
        case MusicType::MENU:
            return 5;  // Reduced from 20
        case MusicType::GAME:
            return 12000;
        case MusicType::CREATIVE:
            return 1200;
        case MusicType::CREDITS:
            return 0;
        case MusicType::NETHER:
            return 1200;
        case MusicType::END_BOSS:
            return 0;
        case MusicType::END:
            return 6000;
        case MusicType::UNDER_WATER:
            return 12000;
        default:
            return 5;
    }
}

int MusicTracker::getMaxDelay(MusicType type) const {
    // Based on Java's MusicType delays (in ticks)
    // Reduced for testing purposes
    switch (type) {
        case MusicType::MENU:
            return 50;  // Reduced from 600
        case MusicType::GAME:
            return 24000;
        case MusicType::CREATIVE:
            return 3600;
        case MusicType::CREDITS:
            return 0;
        case MusicType::NETHER:
            return 3600;
        case MusicType::END_BOSS:
            return 0;
        case MusicType::END:
            return 24000;
        case MusicType::UNDER_WATER:
            return 24000;
        default:
            return 50;
    }
}

int MusicTracker::randomInt(int min, int max) {
    std::uniform_int_distribution<int> dist(min, max);
    return dist(random_);
}

}
