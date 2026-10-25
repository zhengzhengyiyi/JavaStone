#include "entity/LivingEntity.h"

#include <algorithm>

bool LivingEntity::isLiving() const { return true; }
float LivingEntity::getHealth() const { return health_; }
float LivingEntity::getMaxHealth() const { return maxHealth_; }
void LivingEntity::setHealth(float health) { health_ = std::clamp(health, 0.0f, maxHealth_); }
bool LivingEntity::isAlive() const { return health_ > 0.0f; }