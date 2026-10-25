#pragma once

#include "entity/Entity.h"

class LivingEntity : public Entity {
public:
    using Entity::Entity;

    bool isLiving() const override;
    float getHealth() const;
    float getMaxHealth() const;
    void setHealth(float health);
    bool isAlive() const;

protected:
    float health_ = 20.0f;
    float maxHealth_ = 20.0f;
};
