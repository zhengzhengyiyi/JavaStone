#pragma once

#include "entity/LivingEntity.h"

#include <string>

class PlayerEntity final : public LivingEntity {
public:
    explicit PlayerEntity(std::string name = "Player", std::int32_t id = 1);

    const std::string& getName() const;
    void setName(std::string name);
    int getChunkX() const;
    int getChunkZ() const;
    void look(double mouseDeltaX, double mouseDeltaY, double sensitivity, bool invertY);
    void tick() override;

private:
    std::string name_;
};
