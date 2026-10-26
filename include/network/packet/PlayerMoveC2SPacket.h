#pragma once

#include "network/Packet.h"

#include <cstdint>

namespace network::packet::c2s::play {

/**
 * Client-to-server player movement packet (base class)
 * Mirrors net.minecraft.network.packet.c2s.play.PlayerMoveC2SPacket
 */
class PlayerMoveC2SPacket : public Packet {
public:
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
    float yaw = 0.0f;
    float pitch = 0.0f;
    bool onGround = false;
    bool changePosition = false;
    bool changeLook = false;

    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
    int getId() const override { return 0x14; }

    double getX(double currentX) const { return changePosition ? x : currentX; }
    double getY(double currentY) const { return changePosition ? y : currentY; }
    double getZ(double currentZ) const { return changePosition ? z : currentZ; }
    float getYaw(float currentYaw) const { return changeLook ? yaw : currentYaw; }
    float getPitch(float currentPitch) const { return changeLook ? pitch : currentPitch; }
    bool isOnGround() const { return onGround; }
};

/**
 * Position only movement
 */
class PlayerMoveC2SPacket_PositionOnly : public PlayerMoveC2SPacket {
public:
    PlayerMoveC2SPacket_PositionOnly() { changePosition = true; }
    PlayerMoveC2SPacket_PositionOnly(double x, double y, double z, bool onGround) {
        this->x = x;
        this->y = y;
        this->z = z;
        this->onGround = onGround;
        changePosition = true;
    }

    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
    int getId() const override { return 0x15; }
};

/**
 * Look only movement
 */
class PlayerMoveC2SPacket_LookOnly : public PlayerMoveC2SPacket {
public:
    PlayerMoveC2SPacket_LookOnly() { changeLook = true; }
    PlayerMoveC2SPacket_LookOnly(float yaw, float pitch, bool onGround) {
        this->yaw = yaw;
        this->pitch = pitch;
        this->onGround = onGround;
        changeLook = true;
    }

    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
    int getId() const override { return 0x16; }
};

/**
 * Both position and look movement
 */
class PlayerMoveC2SPacket_Both : public PlayerMoveC2SPacket {
public:
    PlayerMoveC2SPacket_Both() {
        changePosition = true;
        changeLook = true;
    }
    PlayerMoveC2SPacket_Both(double x, double y, double z, float yaw, float pitch, bool onGround) {
        this->x = x;
        this->y = y;
        this->z = z;
        this->yaw = yaw;
        this->pitch = pitch;
        this->onGround = onGround;
        changePosition = true;
        changeLook = true;
    }

    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
    int getId() const override { return 0x17; }
};

} // namespace network::packet::c2s::play
