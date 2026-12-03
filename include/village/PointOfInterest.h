#pragma once

#include "village/VillagerData.h"

#include <string_view>

namespace village {

// Java PointOfInterestType -> VillagerProfession for job-site blocks.
// Returns VillagerProfession::None for non-job-site blocks (beds are HOME
// POIs and bells are MEETING POIs — neither assigns a profession).
VillagerProfession professionForJobBlock(std::string_view blockName);
bool isJobSiteBlock(std::string_view blockName);

} // namespace village
