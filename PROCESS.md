# Java to C++ Port Status — Remaining Work by Feature

Only features with unfinished work are listed. COMPLETE and N/A files are omitted, except sections marked done below (e.g. Biomes — finished and verified against the 1.16.1 Java sources).

Features are ordered by how much the corresponding Java files changed between Minecraft 1.14.4 and 1.16.1 (per `minecraftsource/compare_ondemand.html`, most-changed first).

Status legend: `PARTIAL` = ported with documented gaps (notes in parentheses), `NOT_STARTED` = no C++ counterpart yet.

---

## Structures

**12 files** (12 COMPLETE / 0 PARTIAL / 0 NOT_STARTED)

| Component | C++ Header | C++ Source | Status |
|-----------|------------|------------|--------|
| Ocean Monument Generator | `world/structure/OceanMonumentGenerator.h` | `world/structure/OceanMonumentGenerator.cpp` | COMPLETE |
| Ruined Portal Generator | `world/structure/RuinedPortalGenerator.h` | `world/structure/RuinedPortalGenerator.cpp + world/structure/StructureManager.cpp (overworld) + world/ChunkSerializer.cpp (nether) | COMPLETE |
| Nether Fossil Generator | `world/structure/NetherFossilGenerator.h` | `world/structure/NetherFossilGenerator.cpp + world/ChunkSerializer.cpp` | COMPLETE |
| Nether Fortress Generator | `-` | `world/structure/NetherFortressGenerator.h` | COMPLETE |
| Woodland Mansion Generator | `world/structure/WoodlandMansionGenerator.h` | `world/structure/WoodlandMansionGenerator.cpp + world/structure/StructureTemplate.cpp (mirror) | COMPLETE |
| Desert Temple Generator | `world/structure/DesertTempleGenerator.h` | `world/structure/DesertTempleGenerator.cpp + world/structure/PieceGen.{h,cpp}` | COMPLETE |
| Jungle Temple Generator | `world/structure/JungleTempleGenerator.h` | `world/structure/JungleTempleGenerator.cpp + world/structure/PieceGen.{h,cpp}` | COMPLETE |
| Swamp Hut Generator | `world/structure/SwampHutGenerator.h` | `world/structure/SwampHutGenerator.cpp + world/structure/PieceGen.{h,cpp}` | COMPLETE |
| Structure Start | `-` | `world/structure/StructureFeature.cpp (getSpacedStartChunk) + per-generator start loops` | COMPLETE |
| Ocean Ruin Generator | `-` | `world/structure/UnderwaterRuinGenerator.cpp + world/structure/StructureTemplate.cpp (placeAnchored integrity)` | COMPLETE |
| Simple Structure Piece | `world/structure/StructureTemplate.h` | `world/structure/StructureTemplate.cpp (placeAnchored + BlockRot integrity + handleMetadata)` | COMPLETE |
| End City Generator | `world/structure/EndCityGenerator.h` | `world/ChunkSerializer.cpp (createPart overlap rejection, ship/tower graph)` | COMPLETE |

---

## Server Core

**4 files** (4 PARTIAL / 0 NOT_STARTED)

| Component | C++ Header | C++ Source | Status |
|-----------|------------|------------|--------|
| Minecraft Server | `-` | `-` | PARTIAL |
| Player Manager | `-` | `-` | PARTIAL |
| Server Advancement Loader | `-` | `-` | PARTIAL |
| Server Metadata | `-` | `-` | PARTIAL |

---

## Server Networking

**3 files** (3 PARTIAL / 0 NOT_STARTED)

| Component | C++ Header | C++ Source | Status |
|-----------|------------|------------|--------|
| Server Player Entity | `-` | `-` | PARTIAL |
| Server Player Interaction Manager | `-` | `-` | PARTIAL |
| Server Item Cooldown Manager | `-` | `-` | PARTIAL |

---

## World Storage

**6 files** (6 COMPLETE / 0 PARTIAL)

| Component | C++ Header | C++ Source | Status |
|-----------|------------|------------|--------|
| Level Properties | `world/level/LevelProperties.h` | `world/level/LevelProperties.cpp` + `world/WorldSaveHandler.cpp` | COMPLETE |
| Level Storage | `-` (behavior in `world/WorldSaveHandler.h`) | `world/WorldSaveHandler.cpp` | COMPLETE |
| Level Generator Type | `world/WorldGenSettings.h` | `world/WorldGenSettings.cpp` + `world/ChunkSerializer.cpp` | COMPLETE |
| Unmodifiable Level Properties | `world/level/UnmodifiableLevelProperties.h` | `world/level/LevelProperties.cpp` | COMPLETE |
| Level Info | `world/level/LevelInfo.h` | `world/level/LevelInfo.cpp` | COMPLETE |
| Level Storage Exception | `world/level/storage/LevelStorageException.h` | `world/level/storage/LevelStorageException.cpp` | COMPLETE |

---

## GUI Screens

**34 files** (31 PARTIAL / 3 COMPLETE)

| Component | C++ Header | C++ Source | Status |
|-----------|------------|------------|--------|
| Create World Screen | `client/gui/CreateWorldScreen.h` | `client/gui/CreateWorldScreen.cpp + client/gui/PresetsScreen.cpp + client/gui/CustomizeFlatLevelScreen.cpp + client/gui/CustomizeBuffetLevelScreen.cpp + client/gui/GuiListBox.cpp` | PARTIAL (Data Packs / Game Rules / Import Worldgen Settings buttons not implemented) |
| Presets Screen | `client/gui/PresetsScreen.h` | `client/gui/PresetsScreen.cpp` | COMPLETE |
| Customize Flat Level Screen | `client/gui/CustomizeFlatLevelScreen.h` | `client/gui/CustomizeFlatLevelScreen.cpp` | COMPLETE |
| Customize Buffet Level Screen | `client/gui/CustomizeBuffetLevelScreen.h` | `client/gui/CustomizeBuffetLevelScreen.cpp` | COMPLETE |
| Text Field Widget | `-` | `-` | PARTIAL |
| Debug Hud | `-` | `-` | PARTIAL |
| Chat Hud | `-` | `-` | PARTIAL |
| Player List Hud | `-` | `-` | PARTIAL |
| Edit World Screen | `client/gui/EditWorldScreen.h` | `client/gui/EditWorldScreen.cpp` | PARTIAL |
| Map Renderer | `-` | `-` | PARTIAL |
| Cube Map Renderer | `-` | `-` | PARTIAL |
| Spectator Hud | `-` | `-` | PARTIAL |
| Add Server Screen | `-` | `-` | PARTIAL |
| Hopper Screen | `client/gui/screen/ingame/HopperScreen.h` | `client/gui/screen/ingame/HopperScreen.cpp + server/container/HopperContainer.cpp + src/server/world/WorldTick.cpp + src/server/redstone/RedstoneEngine.cpp` | PARTIAL |
| Checkbox Widget | `-` | `-` | PARTIAL |
| Boss Bar Hud | `-` | `-` | PARTIAL |
| Slider Widget | `-` | `-` | PARTIAL |
| Button Widget | `-` | `-` | PARTIAL |
| Confirm Chat Link Screen | `-` | `-` | PARTIAL |
| Lock Button Widget | `-` | `-` | PARTIAL |
| Textured Button Widget | `-` | `-` | PARTIAL |
| Sound Slider Widget | `-` | `-` | PARTIAL |
| Toggle Button Widget | `-` | `-` | PARTIAL |
| Page Turn Widget | `-` | `-` | PARTIAL |
| Chat Hud Line | `-` | `-` | PARTIAL |
| Blast Furnace Screen | `client/gui/screen/ingame/FurnaceScreen.h` | `client/gui/screen/ingame/FurnaceScreen.cpp` | PARTIAL |
| Smoker Screen | `client/gui/screen/ingame/FurnaceScreen.h` | `client/gui/screen/ingame/FurnaceScreen.cpp` | PARTIAL |
| Downloading Terrain Screen | `-` | `client/gui/LevelLoadingScreen.cpp` | PARTIAL |
| Option Button Widget | `-` | `-` | PARTIAL |
| Rotating Cube Map Renderer | `-` | `-` | PARTIAL |
| Client Boss Bar | `-` | `-` | PARTIAL |
| Container Screen | `-` | `-` | PARTIAL |
| Game Option Slider Widget | `-` | `-` | PARTIAL |
| Overlay | `-` | `client/gui/Overlay.h` | PARTIAL |

---

## Client Rendering

**117 files** (117 PARTIAL / 0 NOT_STARTED)

| Component | C++ Header | C++ Source | Status |
|-----------|------------|------------|--------|
| Held Item Renderer | `-` | `-` | PARTIAL |
| Ender Dragon Entity Renderer | `render/DragonModel.h` | `render/DragonModel.cpp + render/DragonBeamRenderer.cpp` | PARTIAL |
| Block Model Renderer | `-` | `-` | PARTIAL |
| Background Renderer | `-` | `-` | PARTIAL |
| Item Renderer | `-` | `-` | PARTIAL |
| Fluid Renderer | `-` | `-` | PARTIAL |
| Illager Entity Model | `-` | `render/EntityModel.cpp` | PARTIAL |
| Horse Entity Model | `-` | `render/EntityModel.cpp (horseModel/horseSaddleModel/horseReinsModel) | PARTIAL |
| Rabbit Entity Model | `-` | `assets/minecraft/entities/rabbit.json` | PARTIAL |
| Dragon Entity Model | `-` | `render/DragonModel.cpp` | PARTIAL |
| End Portal Block Entity Renderer | `-` | `render/BlockRenderer.cpp (renderEndPortals)` | PARTIAL |
| Wolf Entity Model | `-` | `assets/minecraft/entities/wolf.json` | PARTIAL |
| Spider Entity Model | `-` | `render/EntityModel.cpp` | PARTIAL |
| Llama Entity Model | `-` | `-` | PARTIAL |
| Fishing Bobber Entity Renderer | `-` | `render/PassiveAnimalRenderer.cpp` | PARTIAL |
| Builtin Model Item Renderer | `-` | `-` | PARTIAL |
| Item Entity Renderer | `render/ItemEntityRenderer.h` | `render/ItemEntityRenderer.cpp` | PARTIAL |
| Bat Entity Model | `-` | `assets/minecraft/entities/bat.json` | PARTIAL |
| Iron Golem Entity Model | `-` | `render/EntityModel.cpp` | PARTIAL |
| Player Entity Model | `-` | `render/PlayerEntityRenderer.cpp` | PARTIAL |
| Ravager Entity Model | `-` | `render/EntityModel.cpp` | PARTIAL |
| Chicken Entity Model | `-` | `assets/minecraft/entities/chicken.json` | PARTIAL |
| Trident Entity Renderer | `-` | `render/PassiveAnimalRenderer.cpp` | PARTIAL |
| Bed Block Entity Renderer | `-` | `-` | PARTIAL |
| Phantom Entity Model | `-` | `render/EntityModel.cpp` | PARTIAL |
| Gl Matrix Frustum | `-` | `-` | PARTIAL |
| Experience Orb Entity Renderer | `-` | `render/ItemEntityRenderer.cpp` | PARTIAL |
| Turtle Entity Model | `-` | `assets/minecraft/entities/turtle.json` | PARTIAL |
| Guardian Entity Model | `-` | `assets/minecraft/entities/guardian.json` | PARTIAL |
| Polar Bear Entity Model | `-` | `assets/minecraft/entities/polar_bear.json` | PARTIAL |
| Panda Entity Model | `-` | `assets/minecraft/entities/panda.json` | PARTIAL |
| Boat Entity Model | `-` | `assets/minecraft/entities/boat.json` | PARTIAL |
| Salmon Entity Model | `-` | `assets/minecraft/entities/salmon.json` | PARTIAL |
| Snowman Entity Model | `-` | `assets/minecraft/entities/snow_golem.json` | PARTIAL |
| Ender Dragon Death Feature Renderer | `render/DragonBeamRenderer.h` | `render/DragonBeamRenderer.cpp` | PARTIAL |
| Boat Entity Renderer | `-` | `assets/minecraft/entities/boat.json` | PARTIAL |
| Ender Crystal Entity Renderer | `-` | `render/PassiveAnimalRenderer.cpp (JSON model)` | PARTIAL |
| Dolphin Entity Model | `-` | `assets/minecraft/entities/dolphin.json` | PARTIAL |
| Cod Entity Model | `-` | `assets/minecraft/entities/cod.json` | PARTIAL |
| Creeper Entity Model | `-` | `render/PassiveAnimalRenderer.cpp (data-driven model)` | PARTIAL |
| Vex Entity Model | `-` | `render/EntityModel.cpp` | PARTIAL |
| Dragon Fireball Entity Renderer | `-` | `render/PassiveAnimalRenderer.cpp (renderFireball)` | PARTIAL |
| Enchanting Table Block Entity Renderer | `-` | `render/EnchantBookRenderer.cpp` | PARTIAL |
| Frustum | `-` | `-` | PARTIAL |
| Blaze Entity Model | `-` | `assets/minecraft/entities JSON` | PARTIAL |
| Shulker Bullet Entity Renderer | `-` | `render/PassiveAnimalRenderer.cpp` | PARTIAL |
| End Crystal Entity Model | `-` | `assets/minecraft/entities JSON` | PARTIAL |
| Zombie Villager Entity Model | `-` | `render/EntityModel.cpp` | PARTIAL |
| Wither Skull Entity Renderer | `-` | `render/PassiveAnimalRenderer.cpp` | PARTIAL |
| Slime Entity Model | `-` | `render/EntityModel.cpp` | PARTIAL |
| Large Pufferfish Entity Model | `-` | `assets/minecraft/entities/pufferfish.json` | PARTIAL |
| Ghast Entity Model | `-` | `assets/minecraft/entities JSON` | PARTIAL |
| Horse Armor Feature Renderer | `-` | `-` | PARTIAL |
| Medium Pufferfish Entity Model | `-` | `assets/minecraft/entities/pufferfish.json` | PARTIAL |
| Frustum With Origin | `-` | `-` | PARTIAL |
| Skeleton Entity Model | `-` | `render/EntityModel.cpp` | PARTIAL |
| Evoker Fangs Entity Renderer | `-` | `render/PassiveAnimalRenderer.cpp` | PARTIAL |
| Witch Entity Model | `-` | `render/EntityModel.cpp` | PARTIAL |
| Donkey Entity Model | `-` | `render/EntityModel.cpp (horseModel)` | PARTIAL |
| Silverfish Entity Model | `-` | `assets/minecraft/entities JSON` | PARTIAL |
| Magma Cube Entity Model | `-` | `render/EntityModel.cpp` | PARTIAL |
| Llama Spit Entity Renderer | `-` | `render/PassiveAnimalRenderer.cpp` | PARTIAL |
| Pillager Entity Model | `-` | `render/EntityModel.cpp` | PARTIAL |
| Squid Entity Model | `-` | `assets/minecraft/entities/squid.json` | PARTIAL |
| Small Pufferfish Entity Model | `-` | `assets/minecraft/entities/pufferfish.json` | PARTIAL |
| Zombie Pigman Entity Renderer | `-` | `render/PassiveAnimalRenderer.cpp (JSON model)` | PARTIAL |
| Block Breaking Info | `-` | `-` | PARTIAL |
| Illusioner Entity Renderer | `-` | `render/PassiveAnimalRenderer.cpp` | PARTIAL |
| Creeper Entity Renderer | `-` | `render/PassiveAnimalRenderer.cpp (swell + flash)` | PARTIAL |
| Drowned Entity Model | `-` | `render/EntityModel.cpp` | PARTIAL |
| Horse Entity Renderer | `-` | `render/PassiveAnimalRenderer.cpp + render/EntityModel.cpp (horseModel) | PARTIAL |
| Zombie Villager Entity Renderer | `-` | `render/PassiveAnimalRenderer.cpp` | PARTIAL |
| Enderman Entity Model | `-` | `assets/minecraft/entities JSON` | PARTIAL |
| Llama Decor Feature Renderer | `-` | `render/PassiveAnimalRenderer.cpp (composite decor)` | PARTIAL |
| Enderman Entity Renderer | `-` | `render/PassiveAnimalRenderer.cpp (JSON model)` | PARTIAL |
| Slime Entity Renderer | `-` | `render/PassiveAnimalRenderer.cpp (builtin model)` | PARTIAL |
| Villager Entity Renderer | `-` | `render/PassiveAnimalRenderer.cpp (JSON model)` | PARTIAL |
| Phantom Entity Renderer | `-` | `render/PassiveAnimalRenderer.cpp (builtin model)` | PARTIAL |
| Drowned Entity Renderer | `-` | `render/PassiveAnimalRenderer.cpp (builtin model)` | PARTIAL |
| Witch Entity Renderer | `-` | `render/PassiveAnimalRenderer.cpp (builtin model)` | PARTIAL |
| Magma Cube Entity Renderer | `-` | `render/PassiveAnimalRenderer.cpp (builtin model)` | PARTIAL |
| Iron Golem Entity Renderer | `-` | `render/PassiveAnimalRenderer.cpp (builtin model)` | PARTIAL |
| Ghast Entity Renderer | `-` | `render/PassiveAnimalRenderer.cpp (JSON model)` | PARTIAL |
| Chicken Entity Renderer | `-` | `render/PassiveAnimalRenderer.cpp` | PARTIAL |
| Cow Entity Model | `-` | `render/EntityModel.cpp` | PARTIAL |
| Vex Entity Renderer | `-` | `render/PassiveAnimalRenderer.cpp (builtin model)` | PARTIAL |
| Cave Spider Entity Renderer | `-` | `render/PassiveAnimalRenderer.cpp (builtin model)` | PARTIAL |
| Donkey Entity Renderer | `-` | `-` | PARTIAL |
| Horse Base Entity Renderer | `-` | `-` | PARTIAL |
| Husk Entity Renderer | `-` | `render/PassiveAnimalRenderer.cpp (builtin model)` | PARTIAL |
| Sheep Entity Model | `-` | `render/EntityModel.cpp` | PARTIAL |
| Zombie Entity Model | `-` | `render/EntityModel.cpp` | PARTIAL |
| Blaze Entity Renderer | `-` | `render/PassiveAnimalRenderer.cpp (JSON model)` | PARTIAL |
| Spider Entity Renderer | `-` | `render/PassiveAnimalRenderer.cpp (builtin model)` | PARTIAL |
| Vindicator Entity Renderer | `-` | `render/PassiveAnimalRenderer.cpp (builtin model)` | PARTIAL |
| Wither Skeleton Entity Renderer | `-` | `render/PassiveAnimalRenderer.cpp (builtin model)` | PARTIAL |
| Skeleton Entity Renderer | `-` | `render/PassiveAnimalRenderer.cpp (builtin model)` | PARTIAL |
| Pig Entity Renderer | `-` | `render/PassiveAnimalRenderer.cpp (builtin model)` | PARTIAL |
| Pillager Entity Renderer | `-` | `render/PassiveAnimalRenderer.cpp (builtin model)` | PARTIAL |
| Zombie Horse Entity Renderer | `-` | `-` | PARTIAL |
| Arrow Entity Renderer | `-` | `render/PassiveAnimalRenderer.cpp (renderArrow)` | PARTIAL |
| Silverfish Entity Renderer | `-` | `render/PassiveAnimalRenderer.cpp (JSON model)` | PARTIAL |
| Villager Resource Metadata | `-` | `render/PassiveAnimalRenderer.cpp` | PARTIAL |
| Pig Entity Model | `-` | `render/EntityModel.cpp` | PARTIAL |
| Cow Entity Renderer | `-` | `render/PassiveAnimalRenderer.cpp (builtin model)` | PARTIAL |
| Mooshroom Entity Renderer | `-` | `render/PassiveAnimalRenderer.cpp` | PARTIAL |
| Ravager Entity Renderer | `-` | `render/PassiveAnimalRenderer.cpp (builtin model)` | PARTIAL |
| Sheep Entity Renderer | `-` | `render/PassiveAnimalRenderer.cpp (builtin model)` | PARTIAL |
| Snow Golem Entity Renderer | `-` | `render/PassiveAnimalRenderer.cpp` | PARTIAL |
| Spectral Arrow Entity Renderer | `-` | `render/PassiveAnimalRenderer.cpp` | PARTIAL |
| Stray Entity Renderer | `-` | `render/PassiveAnimalRenderer.cpp (builtin model)` | PARTIAL |
| Llama Entity Renderer | `-` | `-` | PARTIAL |
| Zombie Entity Renderer | `-` | `render/PassiveAnimalRenderer.cpp (builtin model)` | PARTIAL |
| Item Models | `-` | `-` | PARTIAL |
| Block Models | `-` | `-` | PARTIAL |
| Evoker Illager Entity Renderer | `-` | `render/PassiveAnimalRenderer.cpp` | PARTIAL |
| Villager Resource Metadata Reader | `-` | `render/PassiveAnimalRenderer.cpp` | PARTIAL |

---

## Bosses

**22 files** (22 PARTIAL / 0 NOT_STARTED)

| Component | C++ Header | C++ Source | Status |
|-----------|------------|------------|--------|
| Ender Dragon Entity | `-` | `server/DragonFight.cpp + server/entity/boss/dragon/EnderDragonFight.cpp` | PARTIAL |
| Strafe Player Phase | `-` | `server/DragonFight.cpp (tickStrafePlayer)` | PARTIAL |
| Ender Dragon Spawn State | `-` | `server/DragonFight.cpp` | PARTIAL |
| Landing Approach Phase | `-` | `server/DragonFight.cpp (tickLandingApproach)` | PARTIAL |
| Sitting Flaming Phase | `-` | `server/DragonFight.cpp (tickSittingFlaming)` | PARTIAL |
| Holding Pattern Phase | `-` | `server/DragonFight.cpp (tickHoldingPattern)` | PARTIAL |
| Landing Phase | `-` | `server/DragonFight.cpp (tickLanding)` | PARTIAL |
| Sitting Scanning Phase | `-` | `server/DragonFight.cpp (tickSittingScanning)` | PARTIAL |
| Takeoff Phase | `-` | `server/DragonFight.cpp (tickTakeoff)` | PARTIAL |
| Dying Phase | `-` | `server/DragonFight.cpp (tickDying)` | PARTIAL |
| Hover Phase | `-` | `server/DragonFight.cpp (tickHover)` | PARTIAL |
| Abstract Sitting Phase | `-` | `server/DragonFight.cpp (sitting phase shared state)` | PARTIAL |
| Abstract Phase | `-` | `server/DragonFight.cpp (phase base semantics)` | PARTIAL |
| Charging Player Phase | `-` | `server/DragonFight.cpp (tickChargingPlayer)` | PARTIAL |
| Phase | `-` | `server/DragonFight.cpp` | PARTIAL |
| Boss Bar Manager | `-` | `server/entity/boss/dragon/EnderDragonFight.cpp` | PARTIAL |
| Sitting Attacking Phase | `-` | `server/DragonFight.cpp (tickSittingAttacking)` | PARTIAL |
| Server Boss Bar | `-` | `server/entity/boss/dragon/EnderDragonFight.cpp` | PARTIAL |
| Boss Bar | `-` | `server/entity/boss/dragon/EnderDragonFight.cpp` | PARTIAL |
| Ender Dragon Part | `-` | `server/DragonFight.cpp (single hitbox approximation)` | PARTIAL |
| Phase Manager | `-` | `server/DragonFight.cpp (setPhase/beginPhase/endPhase)` | PARTIAL |
| Phase Type | `-` | `server/DragonFight.cpp (DragonPhase enum)` | PARTIAL |

---

## Client Textures

**19 files** (19 PARTIAL / 0 NOT_STARTED)

| Component | C++ Header | C++ Source | Status |
|-----------|------------|------------|--------|
| Sprite | `-` | `-` | PARTIAL |
| Native Image | `-` | `-` | PARTIAL |
| Player Skin Texture | `-` | `-` | PARTIAL |
| Sprite Atlas Texture | `-` | `-` | PARTIAL |
| Layered Texture | `-` | `-` | PARTIAL |
| Texture Cache | `-` | `-` | PARTIAL |
| Skin Remapping Image Filter | `-` | `-` | PARTIAL |
| Banner Texture | `-` | `-` | PARTIAL |
| Player Skin Provider | `-` | `-` | PARTIAL |
| Abstract Texture | `-` | `-` | PARTIAL |
| Resource Texture | `-` | `-` | PARTIAL |
| Texture | `-` | `-` | PARTIAL |
| Missing Sprite | `-` | `-` | PARTIAL |
| Native Image Backed Texture | `-` | `-` | PARTIAL |
| Sprite Atlas Holder | `-` | `-` | PARTIAL |
| Painting Manager | `-` | `-` | PARTIAL |
| Async Texture | `-` | `-` | PARTIAL |
| Status Effect Sprite Manager | `-` | `-` | PARTIAL |
| Image Filter | `-` | `-` | PARTIAL |

---

## Blocks

**139 files** (139 PARTIAL / 0 NOT_STARTED)

| Component | C++ Header | C++ Source | Status |
|-----------|------------|------------|--------|
| Redstone Wire Block | `-` | `-` | PARTIAL |
| Wall Block | `-` | `-` | PARTIAL |
| Chest Block | `server/IntegratedServer.h` | `server/container/ChestContainer.cpp + client/gui/ChestScreen.cpp` | PARTIAL |
| Fire Block | `-` | `-` | PARTIAL |
| Bed Block | `-` | `-` | PARTIAL |
| Composter Block | `-` | `-` | PARTIAL |
| Piston Block | `-` | `-` | PARTIAL |
| Campfire Block | `-` | `-` | PARTIAL |
| Fluid Block | `-` | `-` | PARTIAL |
| Kelp Block | `-` | `-` | PARTIAL |
| Door Block | `block/BlockClass.h` | `block/BlockClass.cpp` | PARTIAL |
| Nether Portal Block | `-` | `-` | PARTIAL |
| Stairs Block | `block/BlockClass.h` | `block/BlockClass.cpp` | PARTIAL |
| Vine Block | `-` | `-` | PARTIAL |
| Kelp Plant Block | `-` | `-` | PARTIAL |
| Leaves Block | `-` | `-` | PARTIAL |
| Anvil Block | `-` | `-` | PARTIAL |
| Chorus Flower Block | `-` | `-` | PARTIAL |
| Ender Chest Block | `-` | `-` | PARTIAL |
| Snow Block | `-` | `-` | PARTIAL |
| Magma Block | `-` | `-` | PARTIAL |
| Tall Plant Block | `-` | `-` | PARTIAL |
| Fence Gate Block | `-` | `-` | PARTIAL |
| Piston Head Block | `-` | `-` | PARTIAL |
| Sea Pickle Block | `-` | `-` | PARTIAL |
| Abstract Button Block | `block/BlockClass.h` | `block/BlockClass.cpp` | PARTIAL |
| Cauldron Block | `-` | `-` | PARTIAL |
| Soul Sand Block | `-` | `-` | PARTIAL |
| Tripwire Hook Block | `-` | `-` | PARTIAL |
| Hopper Block | `-` | `src/server/network/PlayPacketHandlers.cpp + src/server/world/WorldTick.cpp + src/server/redstone/RedstoneEngine.cpp` | PARTIAL |
| Cactus Block | `-` | `-` | PARTIAL |
| Trapdoor Block | `-` | `-` | PARTIAL |
| Redstone Torch Block | `-` | `-` | PARTIAL |
| Lever Block | `-` | `-` | PARTIAL |
| Scaffolding Block | `-` | `-` | PARTIAL |
| Dispenser Block | `-` | `-` | PARTIAL |
| Piston Extension Block | `-` | `-` | PARTIAL |
| Sugar Cane Block | `-` | `-` | PARTIAL |
| Chorus Plant Block | `-` | `-` | PARTIAL |
| Tnt Block | `-` | `-` | PARTIAL |
| Brewing Stand Block | `-` | `-` | PARTIAL |
| Detector Rail Block | `-` | `-` | PARTIAL |
| Tripwire Block | `-` | `-` | PARTIAL |
| Pane Block | `block/BlockClass.h` | `block/BlockClass.cpp` | PARTIAL |
| Farmland Block | `-` | `-` | PARTIAL |
| Frosted Ice Block | `-` | `-` | PARTIAL |
| Fence Block | `-` | `-` | PARTIAL |
| Sweet Berry Bush Block | `-` | `-` | PARTIAL |
| Slab Block | `block/BlockClass.h` | `block/BlockClass.cpp` | PARTIAL |
| End Portal Block | `-` | `-` | PARTIAL |
| Enchanting Table Block | `-` | `-` | PARTIAL |
| Redstone Ore Block | `-` | `-` | PARTIAL |
| Flower Pot Block | `-` | `-` | PARTIAL |
| Tall Seagrass Block | `-` | `-` | PARTIAL |
| Ladder Block | `-` | `-` | PARTIAL |
| Observer Block | `-` | `-` | PARTIAL |
| Wall Redstone Torch Block | `-` | `-` | PARTIAL |
| Torch Block | `block/BlockClass.h` | `block/BlockClass.cpp` | PARTIAL |
| Coral Parent Block | `-` | `-` | PARTIAL |
| Lantern Block | `-` | `-` | PARTIAL |
| Repeater Block | `-` | `-` | PARTIAL |
| Slime Block | `-` | `-` | PARTIAL |
| Seagrass Block | `-` | `-` | PARTIAL |
| Log Block | `-` | `-` | PARTIAL |
| Crafting Table Block | `-` | `-` | PARTIAL |
| Grass Path Block | `-` | `-` | PARTIAL |
| Grass Block | `-` | `-` | PARTIAL |
| Note Block | `-` | `-` | PARTIAL |
| Wall Sign Block | `-` | `-` | PARTIAL |
| Wall Torch Block | `block/BlockClass.h` | `block/BlockClass.cpp` | PARTIAL |
| Stem Block | `-` | `-` | PARTIAL |
| End Gateway Block | `-` | `block/Blocks.cpp + server/world/WorldTick.cpp` | PARTIAL |
| Daylight Detector Block | `-` | `-` | PARTIAL |
| Wither Skull Block | `-` | `-` | PARTIAL |
| Ice Block | `-` | `-` | PARTIAL |
| Banner Block | `-` | `-` | PARTIAL |
| Wall Banner Block | `-` | `-` | PARTIAL |
| Bedrock Block | `-` | `-` | PARTIAL |
| Sapling Block | `-` | `-` | PARTIAL |
| Nether Wart Block | `-` | `-` | PARTIAL |
| Dead Coral Wall Fan Block | `-` | `-` | PARTIAL |
| End Rod Block | `-` | `block/Blocks.cpp` | PARTIAL |
| Redstone Lamp Block | `-` | `-` | PARTIAL |
| Coral Block | `-` | `-` | PARTIAL |
| Lily Pad Block | `-` | `-` | PARTIAL |
| Attached Stem Block | `-` | `-` | PARTIAL |
| Dragon Egg Block | `-` | `-` | PARTIAL |
| Trapped Chest Block | `-` | `-` | PARTIAL |
| Sign Block | `-` | `-` | PARTIAL |
| Barrier Block | `-` | `-` | PARTIAL |
| Carpet Block | `-` | `-` | PARTIAL |
| Coral Fan Block | `-` | `-` | PARTIAL |
| Coral Wall Fan Block | `-` | `-` | PARTIAL |
| Coral Block Block | `-` | `-` | PARTIAL |
| Wither Rose Block | `-` | `-` | PARTIAL |
| Fern Block | `-` | `-` | PARTIAL |
| Flower Block | `-` | `-` | PARTIAL |
| Mushroom Block | `-` | `-` | PARTIAL |
| Pressure Plate Block | `-` | `-` | PARTIAL |
| Beetroots Block | `-` | `-` | PARTIAL |
| Blast Furnace Block | `-` | `-` | PARTIAL |
| Dropper Block | `-` | `-` | PARTIAL |
| Furnace Block | `-` | `-` | PARTIAL |
| Smoker Block | `-` | `-` | PARTIAL |
| Weighted Pressure Plate Block | `-` | `-` | PARTIAL |
| Air Block | `-` | `-` | PARTIAL |
| Spawner Block | `-` | `-` | PARTIAL |
| End Portal Frame Block | `block/BlockClass.h` | `block/BlockClass.cpp` | PARTIAL |
| Pumpkin Block | `-` | `-` | PARTIAL |
| Glass Block | `-` | `-` | PARTIAL |
| Stained Glass Block | `-` | `-` | PARTIAL |
| Stained Glass Pane Block | `-` | `-` | PARTIAL |
| Dead Bush Block | `-` | `-` | PARTIAL |
| Fletching Table Block | `-` | `-` | PARTIAL |
| Skull Block | `-` | `-` | PARTIAL |
| Structure Void Block | `-` | `-` | PARTIAL |
| Tall Flower Block | `-` | `-` | PARTIAL |
| Cobweb Block | `-` | `-` | PARTIAL |
| Gravel Block | `-` | `-` | PARTIAL |
| Sand Block | `-` | `-` | PARTIAL |
| Carrots Block | `-` | `-` | PARTIAL |
| Dead Coral Block | `-` | `-` | PARTIAL |
| Dead Coral Fan Block | `-` | `-` | PARTIAL |
| Potatoes Block | `-` | `-` | PARTIAL |
| Wall Skull Block | `-` | `-` | PARTIAL |
| Mycelium Block | `-` | `-` | PARTIAL |
| Powered Rail Block | `-` | `-` | PARTIAL |
| Rail Block | `-` | `-` | PARTIAL |
| Redstone Block | `-` | `-` | PARTIAL |
| Hay Block | `-` | `-` | PARTIAL |
| Melon Block | `-` | `-` | PARTIAL |
| Player Skull Block | `-` | `-` | PARTIAL |
| Stone Button Block | `block/BlockClass.h` | `block/BlockClass.cpp` | PARTIAL |
| Wall Player Skull Block | `-` | `-` | PARTIAL |
| Wall Wither Skull Block | `-` | `-` | PARTIAL |
| Wood Button Block | `block/BlockClass.h` | `block/BlockClass.cpp` | PARTIAL |
| Facing Block | `-` | `-` | PARTIAL |
| Horizontal Facing Block | `block/BlockClass.h` | `block/BlockClass.cpp` | PARTIAL |
| Pillar Block | `-` | `-` | PARTIAL |

---

## Biomes

**78 files** (78 COMPLETE / 0 PARTIAL / 0 NOT_STARTED)

| Component | C++ Header | C++ Source | Status |
|-----------|------------|------------|--------|
| Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Default Biome Features | `-` | `world/gen/feature/VanillaFeatures.cpp` | COMPLETE |
| The End Biome Source | `-` | `world/ChunkSerializer.cpp` | COMPLETE |
| Deep Frozen Ocean Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Frozen Ocean Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Flower Forest Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Bamboo Jungle Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Bamboo Jungle Hills Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Jungle Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Warm Ocean Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Plains Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Dark Forest Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Dark Forest Hills Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Snowy Tundra Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Swamp Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Sunflower Plains Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Taiga Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Deep Lukewarm Ocean Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Desert Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Ocean Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Jungle Hills Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Savanna Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Nether Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Snowy Taiga Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Deep Cold Ocean Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Deep Ocean Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Lukewarm Ocean Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Giant Spruce Taiga Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Giant Spruce Taiga Hills Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Giant Tree Taiga Hills Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Swamp Hills Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Deep Warm Ocean Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Giant Tree Taiga Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Modified Jungle Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Savanna Plateau Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Snowy Taiga Hills Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Snowy Taiga Mountains Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Taiga Hills Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Taiga Mountains Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Birch Forest Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Birch Forest Hills Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Cold Ocean Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Shattered Savanna Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Shattered Savanna Plateau Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Beach Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Forest Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Wooded Hills Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Ice Spikes Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Gravelly Mountains Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Jungle Edge Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Modified Gravelly Mountains Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Modified Jungle Edge Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Mountain Edge Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Mountains Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Wooded Mountains Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Badlands Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Badlands Plateau Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Snowy Mountains Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Tall Birch Forest Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Tall Birch Hills Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Desert Hills Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| River Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Eroded Badlands Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Modified Badlands Plateau Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Modified Wooded Badlands Plateau Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Wooded Badlands Plateau Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Frozen River Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Desert Lakes Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Snowy Beach Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Stone Shore Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| End Highlands Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Mushroom Field Shore Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Mushroom Fields Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| End Midlands Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| End Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| End Islands Small Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| End Barrens Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |
| Void Biome | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | COMPLETE |

---

## World

**17 files** (17 PARTIAL / 0 NOT_STARTED)

| Component | C++ Header | C++ Source | Status |
|-----------|------------|------------|--------|
| Spawn Helper | `-` | `-` | PARTIAL |
| Game Rules | `-` | `-` | PARTIAL |
| Portal Forcer | `-` | `-` | PARTIAL |
| Mob Spawner Logic | `-` | `-` | PARTIAL |
| Loot Condition | `-` | `world/loot/LootManager.cpp` | PARTIAL |
| Ray Trace Context | `-` | `-` | PARTIAL |
| Chunk Tick Scheduler | `server/world/ServerWorld.h` | `server/world/ServerWorld.cpp scheduleBlockTick` | PARTIAL |
| Local Difficulty | `-` | `-` | PARTIAL |
| Player Save Handler | `-` | `-` | PARTIAL |
| Mob Spawner Entry | `-` | `-` | PARTIAL |
| Structure Holder | `-` | `-` | PARTIAL |
| Scheduled Tick | `-` | `-` | PARTIAL |
| Difficulty | `-` | `-` | PARTIAL |
| Game Mode | `-` | `-` | PARTIAL |
| Multi Tick Scheduler | `-` | `-` | PARTIAL |
| Tick Scheduler | `-` | `-` | PARTIAL |
| Id Counts State | `-` | `-` | PARTIAL |

---

## Passive Mobs

**29 files** (29 PARTIAL / 0 NOT_STARTED)

| Component | C++ Header | C++ Source | Status |
|-----------|------------|------------|--------|
| Villager Entity | `-` | `-` | PARTIAL |
| Horse Base Entity | `-` | `-` | PARTIAL |
| Wolf Entity | `-` | `src/entity/PassiveAnimalEntity.cpp + src/entity/EntityType.cpp + assets/minecraft/entities/wolf.json` | PARTIAL |
| Pig Entity | `-` | `-` | PARTIAL |
| Iron Golem Entity | `-` | `-` | PARTIAL |
| Horse Entity | `entity/HorseEntity.h` | `entity/HorseEntity.cpp + server/entity/EntityManager.cpp (saddle/armor interact) | PARTIAL |
| Llama Entity | `-` | `-` | PARTIAL |
| Panda Entity | `-` | `src/entity/PassiveAnimalEntity.cpp + src/entity/EntityType.cpp + assets/minecraft/entities/panda.json` | PARTIAL |
| Rabbit Entity | `-` | `src/entity/PassiveAnimalEntity.cpp + src/entity/EntityType.cpp + assets/minecraft/entities/rabbit.json` | PARTIAL |
| Dolphin Entity | `-` | `src/entity/PassiveAnimalEntity.cpp + src/entity/EntityType.cpp + assets/minecraft/entities/dolphin.json` | PARTIAL |
| Sheep Entity | `-` | `-` | PARTIAL |
| Turtle Entity | `-` | `src/entity/PassiveAnimalEntity.cpp + src/entity/EntityType.cpp + assets/minecraft/entities/turtle.json` | PARTIAL |
| Mooshroom Entity | `-` | `src/entity/PassiveAnimalEntity.cpp + src/entity/EntityType.cpp + assets/minecraft/entities/mooshroom.json` | PARTIAL |
| Polar Bear Entity | `-` | `src/entity/PassiveAnimalEntity.cpp + src/entity/EntityType.cpp + assets/minecraft/entities/polar_bear.json` | PARTIAL |
| Snow Golem Entity | `-` | `src/entity/PassiveAnimalEntity.cpp + src/entity/EntityType.cpp + assets/minecraft/entities/snow_golem.json` | PARTIAL |
| Abstract Donkey Entity | `-` | `-` | PARTIAL |
| Abstract Trader Entity | `-` | `-` | PARTIAL |
| Bat Entity | `-` | `src/entity/PassiveAnimalEntity.cpp + src/entity/EntityType.cpp + assets/minecraft/entities/bat.json` | PARTIAL |
| Chicken Entity | `-` | `src/entity/PassiveAnimalEntity.cpp + src/entity/EntityType.cpp + assets/minecraft/entities/chicken.json` | PARTIAL |
| Squid Entity | `-` | `src/entity/PassiveAnimalEntity.cpp + src/entity/EntityType.cpp + assets/minecraft/entities/squid.json` | PARTIAL |
| Pufferfish Entity | `-` | `src/entity/PassiveAnimalEntity.cpp + src/entity/EntityType.cpp + assets/minecraft/entities/pufferfish.json` | PARTIAL |
| Tropical Fish Entity | `-` | `src/entity/PassiveAnimalEntity.cpp + src/entity/EntityType.cpp + assets/minecraft/entities/tropical_fish.json` | PARTIAL |
| Wandering Trader Entity | `-` | `src/entity/PassiveAnimalEntity.cpp + src/entity/EntityType.cpp + assets/minecraft/entities/wandering_trader.json` | PARTIAL |
| Cow Entity | `-` | `-` | PARTIAL |
| Trader Llama Entity | `-` | `-` | PARTIAL |
| Mule Entity | `-` | `-` | PARTIAL |
| Donkey Entity | `-` | `-` | PARTIAL |
| Cod Entity | `-` | `src/entity/PassiveAnimalEntity.cpp + src/entity/EntityType.cpp + assets/minecraft/entities/cod.json` | PARTIAL |
| Salmon Entity | `-` | `src/entity/PassiveAnimalEntity.cpp + src/entity/EntityType.cpp + assets/minecraft/entities/salmon.json` | PARTIAL |

---

## Client Block Models

**4 files** (4 PARTIAL / 0 NOT_STARTED)

| Component | C++ Header | C++ Source | Status |
|-----------|------------|------------|--------|
| Model Part | `-` | `-` | PARTIAL |
| Quad | `-` | `-` | PARTIAL |
| Vertex | `-` | `-` | PARTIAL |
| Model | `-` | `-` | PARTIAL |

---

## World Generation

**74 files** (74 PARTIAL / 0 NOT_STARTED)

| Component | C++ Header | C++ Source | Status |
|-----------|------------|------------|--------|
| Feature | `world/gen/feature/Feature.h` | `world/gen/feature/Features.cpp` | PARTIAL |
| Structure Feature | `world/structure/StructureFeature.h` | `world/structure/StructureFeature.cpp` | PARTIAL |
| Abstract Tree Feature | `-` | `src/world/gen/feature/TreeFeature.cpp + src/world/gen/feature/VanillaFeatures.cpp` | PARTIAL |
| Oak Tree Feature | `-` | `src/world/gen/feature/TreeFeature.cpp + src/world/gen/feature/VanillaFeatures.cpp` | PARTIAL |
| Chunk Generator Type | `-` | `world/ChunkSerializer.cpp (NoiseConfig presets: single-biome surface/caves/floating_islands + DebugChunkGenerator)` | COMPLETE |
| Dark Oak Tree Feature | `-` | `world/gen/feature/TreeFeature.cpp` | PARTIAL |
| Swamp Tree Feature | `-` | `src/world/gen/feature/TreeFeature.cpp + src/world/gen/feature/VanillaFeatures.cpp` | PARTIAL |
| Woodland Mansion Feature | `world/structure/WoodlandMansionGenerator.h` | `world/structure/WoodlandMansionGenerator.cpp + world/structure/StructureManager.cpp (locate) | PARTIAL |
| Huge Red Mushroom Feature | - | - | PARTIAL (src/world/gen/feature/Features.cpp) |
| Iceberg Feature | - | - | PARTIAL (src/world/gen/feature/Features.cpp) |
| Spruce Tree Feature | `-` | `src/world/gen/feature/TreeFeature.cpp + src/world/gen/feature/VanillaFeatures.cpp` | PARTIAL |
| Huge Brown Mushroom Feature | - | - | PARTIAL (src/world/gen/feature/Features.cpp) |
| Birch Tree Feature | `-` | `src/world/gen/feature/TreeFeature.cpp + src/world/gen/feature/VanillaFeatures.cpp` | PARTIAL |
| Pine Tree Feature | `-` | `src/world/gen/feature/TreeFeature.cpp + src/world/gen/feature/VanillaFeatures.cpp` | PARTIAL |
| Bonus Chest Feature | `-` | `world/gen/feature/Features.cpp (loot table unwired)` | PARTIAL |
| Simple Block Feature Config | - | - | PARTIAL (include/world/gen/feature/Feature.h) |
| Jungle Ground Bush Feature | - | - | PARTIAL (src/world/gen/feature/VanillaFeatures.cpp) |
| Spring Feature | - | - | PARTIAL (src/world/gen/feature/Features.cpp) |
| Jungle Grass Feature | - | - | PARTIAL (src/world/gen/feature/VanillaFeatures.cpp (lush grass)) |
| Dungeon Feature | - | - | PARTIAL (src/world/gen/feature/Features.cpp + spawner mob prop) |
| Desert Well Feature | - | - | PARTIAL (src/world/gen/feature/Features.cpp) |
| Random Feature Entry | - | - | PARTIAL (include/world/gen/feature/Feature.h) |
| Dead Bush Feature | - | - | PARTIAL (src/world/gen/feature/Features.cpp (via random_patch)) |
| Random Feature Config | - | - | PARTIAL (include/world/gen/feature/Feature.h) |
| Spring Feature Config | - | - | PARTIAL (include/world/gen/feature/Feature.h) |
| Grass Feature | - | - | PARTIAL (src/world/gen/feature/Features.cpp (via random_patch)) |
| Bamboo Feature | - | - | PARTIAL (src/world/gen/feature/Features.cpp) |
| Random Boolean Feature Config | - | - | PARTIAL (include/world/gen/feature/Feature.h) |
| Random Random Feature Config | - | - | PARTIAL (include/world/gen/feature/Feature.h) |
| Flower Feature | - | - | PARTIAL (src/world/gen/feature/Features.cpp (via random_patch)) |
| Cactus Feature | - | - | PARTIAL (src/world/gen/feature/Features.cpp (random_patch placer=2)) |
| Bush Feature | - | - | PARTIAL (src/world/gen/feature/Features.cpp (via random_patch)) |
| Forest Flower Feature | - | - | PARTIAL (src/world/gen/feature/VanillaFeatures.cpp) |
| Blue Ice Feature | - | - | PARTIAL (src/world/gen/feature/Features.cpp) |
| Double Plant Feature | - | - | PARTIAL (src/world/gen/feature/Features.cpp (random_patch placer=1)) |
| Melon Feature | - | - | PARTIAL (src/world/gen/feature/Features.cpp (via random_patch)) |
| Default Flower Feature | - | - | PARTIAL (src/world/gen/feature/Features.cpp (via random_patch)) |
| Ice Spike Feature | - | - | PARTIAL (src/world/gen/feature/Features.cpp) |
| Iceberg Feature Config | - | - | PARTIAL (include/world/gen/feature/Feature.h (SingleStateFeatureConfig)) |
| Simple Random Feature Config | - | - | PARTIAL (include/world/gen/feature/Feature.h) |
| Coral Feature | - | - | PARTIAL (src/world/gen/feature/Features.cpp) |
| Freeze Top Layer Feature | - | - | PARTIAL (src/world/gen/feature/Features.cpp) |
| Coral Claw Feature | - | - | PARTIAL (src/world/gen/feature/Features.cpp) |
| Hay Pile Feature | - | - | PARTIAL (src/world/gen/feature/Features.cpp (via random_patch)) |
| Kelp Feature | - | - | PARTIAL (src/world/gen/feature/Features.cpp) |
| Seagrass Feature | - | - | PARTIAL (src/world/gen/feature/Features.cpp) |
| General Forest Flower Feature | - | - | PARTIAL (src/world/gen/feature/VanillaFeatures.cpp) |
| Fill Layer Feature Config | - | - | PARTIAL (include/world/gen/feature/Feature.h) |
| Melon Pile Feature | - | - | PARTIAL (src/world/gen/feature/Features.cpp (via random_patch)) |
| Seagrass Feature Config | - | - | PARTIAL (include/world/gen/feature/Feature.h) |
| Jungle Tree Feature | `-` | `src/world/gen/feature/TreeFeature.cpp + src/world/gen/feature/VanillaFeatures.cpp` | PARTIAL |
| Forest Rock Feature | - | - | PARTIAL (src/world/gen/feature/Features.cpp) |
| Ice Patch Feature | - | - | PARTIAL (src/world/gen/feature/Features.cpp) |
| Vines Feature | - | - | PARTIAL (src/world/gen/feature/Features.cpp) |
| Coral Tree Feature | - | - | PARTIAL (src/world/gen/feature/Features.cpp) |
| Random Feature | - | - | PARTIAL (src/world/gen/feature/Features.cpp) |
| Single State Feature Config | - | - | PARTIAL (include/world/gen/feature/Feature.h) |
| Sea Pickle Feature | - | - | PARTIAL (src/world/gen/feature/Features.cpp) |
| Ice Patch Feature Config | - | - | PARTIAL (include/world/gen/feature/Feature.h) |
| Sea Pickle Feature Config | - | - | PARTIAL (include/world/gen/feature/Feature.h) |
| Fill Layer Feature | - | - | PARTIAL (src/world/gen/feature/Features.cpp) |
| Random Boolean Feature | - | - | PARTIAL (src/world/gen/feature/Features.cpp) |
| Random Random Feature | - | - | PARTIAL (src/world/gen/feature/Features.cpp) |
| Simple Block Feature | - | - | PARTIAL (src/world/gen/feature/Features.cpp) |
| Simple Random Feature | - | - | PARTIAL (src/world/gen/feature/Features.cpp) |
| End Gateway Decorator | `-` | `world/gen/decorator/Decorators.cpp` | PARTIAL |
| Coral Mushroom Feature | - | - | PARTIAL (src/world/gen/feature/Features.cpp) |
| Default Feature Config | `-` | `world/gen/feature/Feature.h` | PARTIAL |
| Chunk Generator Factory | `-` | `world/ChunkSerializer.cpp` | PARTIAL |
| Configured Carver | `-` | `world/ChunkSerializer.cpp` | PARTIAL |
| Feature Config | `-` | `world/gen/feature/Feature.h` | PARTIAL |
| Decorated Flower Feature | - | - | PARTIAL (src/world/gen/feature/Features.cpp (via random_patch)) |
| Default Carver Config | `-` | `world/ChunkSerializer.cpp` | PARTIAL |
| Carver Config | `-` | `world/ChunkSerializer.cpp` | PARTIAL |

---

## Dispensers

**6 files** (6 PARTIAL / 0 NOT_STARTED)

| Component | C++ Header | C++ Source | Status |
|-----------|------------|------------|--------|
| Dispenser Behavior | `-` | `-` | PARTIAL |
| Item Dispenser Behavior | `-` | `-` | PARTIAL |
| Projectile Dispenser Behavior | `-` | `-` | PARTIAL |
| Fallible Item Dispenser Behavior | `-` | `-` | PARTIAL |
| Boat Dispenser Behavior | `-` | `-` | PARTIAL |
| Block Placement Dispenser Behavior | `-` | `-` | PARTIAL |

---

## Vehicles

**1 files** (1 PARTIAL / 0 NOT_STARTED)

| Component | C++ Header | C++ Source | Status |
|-----------|------------|------------|--------|
| Boat Entity | `entity/BoatEntity.h` | `entity/BoatEntity.cpp` | PARTIAL |

---

## Predicates

**9 files** (9 PARTIAL / 0 NOT_STARTED)

| Component | C++ Header | C++ Source | Status |
|-----------|------------|------------|--------|
| Entity Predicate | `server/advancement/AdvancementManager.h` | `server/advancement/AdvancementManager.cpp` | PARTIAL |
| Location Predicate | `-` | `server/advancement/AdvancementManager.cpp (dimension only) | PARTIAL |
| Number Range | `-` | `server/advancement/AdvancementManager.cpp (count/distance min bounds) | PARTIAL |
| Item Predicate | `server/advancement/AdvancementManager.h` | `server/advancement/AdvancementManager.cpp` | PARTIAL |
| Entity Equipment Predicate | `-` | `server/advancement/AdvancementManager.cpp (presence flag only) | PARTIAL |
| Damage Source Predicate | `-` | `server/advancement/AdvancementManager.cpp (killing_blow/source_entity) | PARTIAL |
| Entity Type Predicate | `-` | `server/advancement/AdvancementManager.cpp (type/tag match) | PARTIAL |
| Distance Predicate | `-` | `server/advancement/AdvancementManager.cpp (EntityPredicate.distance) | PARTIAL |
| Damage Predicate | `server/advancement/AdvancementManager.h` | `server/advancement/AdvancementManager.cpp (parseDamageLike) | PARTIAL |

---

## Dimensions

**5 files** (5 PARTIAL / 0 NOT_STARTED)

| Component | C++ Header | C++ Source | Status |
|-----------|------------|------------|--------|
| Dimension Type | `-` | `world/ChunkSerializer.cpp` | PARTIAL |
| Overworld Dimension | `-` | `world/ChunkSerializer.cpp` | PARTIAL |
| The End Dimension | `-` | `server/IntegratedServer.cpp` | PARTIAL |
| Dimension | `-` | `world/ChunkSerializer.cpp` | PARTIAL |
| The Nether Dimension | `-` | `world/ChunkSerializer.cpp` | PARTIAL |

---

## Tags

**8 files** (8 PARTIAL / 0 NOT_STARTED)

| Component | C++ Header | C++ Source | Status |
|-----------|------------|------------|--------|
| Tag | `-` | `nbt/Tag.h` | PARTIAL |
| Block Tags | `-` | `-` | PARTIAL |
| Item Tags | `-` | `-` | PARTIAL |
| Tag Container | `-` | `-` | PARTIAL |
| Entity Type Tags | `-` | `-` | PARTIAL |
| Fluid Tags | `-` | `-` | PARTIAL |
| Registry Tag Manager | `-` | `-` | PARTIAL |
| Registry Tag Container | `-` | `-` | PARTIAL |

---

## Mobs

**29 files** (29 PARTIAL / 0 NOT_STARTED)

| Component | C++ Header | C++ Source | Status |
|-----------|------------|------------|--------|
| Zombie Pigman Entity | `-` | `-` | PARTIAL |
| Enderman Entity | `-` | `-` | PARTIAL |
| Zombie Entity | `-` | `-` | PARTIAL |
| Phantom Entity | `-` | `-` | PARTIAL |
| Slime Entity | `-` | `-` | PARTIAL |
| Pillager Entity | `entity/PassiveAnimalEntity.cpp + render/PassiveAnimalRenderer.cpp` | `entity/PassiveAnimalEntity.cpp + entity/ai/goal/HostileRangedGoal.cpp + render/PassiveAnimalRenderer.cpp` | PARTIAL |
| Drowned Entity | `-` | `-` | PARTIAL |
| Blaze Entity | `-` | `-` | PARTIAL |
| Zombie Villager Entity | `-` | `-` | PARTIAL |
| Ghast Entity | `-` | `-` | PARTIAL |
| Ravager Entity | `-` | `-` | PARTIAL |
| Guardian Entity | `-` | `src/entity/PassiveAnimalEntity.cpp + src/entity/EntityType.cpp + assets/minecraft/entities/guardian.json` | PARTIAL |
| Abstract Skeleton Entity | `entity/PassiveAnimalEntity.cpp + render/PassiveAnimalRenderer.cpp` | `entity/PassiveAnimalEntity.cpp + entity/ai/goal/HostileRangedGoal.cpp + render/PassiveAnimalRenderer.cpp` | PARTIAL |
| Witch Entity | `-` | `-` | PARTIAL |
| Illusioner Entity | `-` | `-` | PARTIAL |
| Evoker Entity | `-` | `-` | PARTIAL |
| Vindicator Entity | `-` | `-` | PARTIAL |
| Magma Cube Entity | `-` | `-` | PARTIAL |
| Silverfish Entity | `-` | `-` | PARTIAL |
| Creeper Entity | `-` | `entity/PassiveAnimalEntity.cpp + entity/ai/goal/CreeperFuseGoal.cpp` | PARTIAL |
| Spider Entity | `-` | `-` | PARTIAL |
| Vex Entity | `-` | `-` | PARTIAL |
| Skeleton Horse Entity | `-` | `-` | PARTIAL |
| Zombie Horse Entity | `-` | `-` | PARTIAL |
| Wither Skeleton Entity | `-` | `-` | PARTIAL |
| Stray Entity | `entity/PassiveAnimalEntity.cpp + render/PassiveAnimalRenderer.cpp` | `entity/PassiveAnimalEntity.cpp + entity/ai/goal/HostileRangedGoal.cpp + render/PassiveAnimalRenderer.cpp` | PARTIAL |
| Husk Entity | `-` | `-` | PARTIAL |
| Cave Spider Entity | `-` | `-` | PARTIAL |
| Skeleton Entity | `entity/PassiveAnimalEntity.cpp + render/PassiveAnimalRenderer.cpp` | `entity/PassiveAnimalEntity.cpp + entity/ai/goal/HostileRangedGoal.cpp + render/PassiveAnimalRenderer.cpp` | PARTIAL |

---

## Block Entities

**26 files** (26 PARTIAL / 0 NOT_STARTED)

| Component | C++ Header | C++ Source | Status |
|-----------|------------|------------|--------|
| Piston Block Entity | `-` | `-` | PARTIAL |
| Abstract Furnace Block Entity | `-` | `-` | PARTIAL |
| Banner Pattern | `-` | `-` | PARTIAL |
| Banner Block Entity | `-` | `-` | PARTIAL |
| Hopper Block Entity | `-` | `src/server/world/WorldTick.cpp + src/server/redstone/RedstoneEngine.cpp + src/server/container/HopperContainer.cpp + client/gui/screen/ingame/HopperScreen.cpp` | PARTIAL |
| End Gateway Block Entity | `server/IntegratedServer.h` | `server/world/WorldTick.cpp` | PARTIAL |
| Sign Block Entity | `-` | `-` | PARTIAL |
| Chest Block Entity | `world/ChestLoot.h` | `world/ChestLoot.cpp` | PARTIAL |
| Brewing Stand Block Entity | `-` | `-` | PARTIAL |
| Lootable Container Block Entity | `-` | `-` | PARTIAL |
| Skull Block Entity | `-` | `-` | PARTIAL |
| Dispenser Block Entity | `-` | `-` | PARTIAL |
| Campfire Block Entity | `-` | `-` | PARTIAL |
| Ender Chest Block Entity | `-` | `-` | PARTIAL |
| Mob Spawner Block Entity | `-` | `-` | PARTIAL |
| Enchanting Table Block Entity | `-` | `-` | PARTIAL |
| Blast Furnace Block Entity | `-` | `-` | PARTIAL |
| Furnace Block Entity | `-` | `-` | PARTIAL |
| Smoker Block Entity | `-` | `-` | PARTIAL |
| Comparator Block Entity | `-` | `-` | PARTIAL |
| Bed Block Entity | `-` | `-` | PARTIAL |
| Dropper Block Entity | `-` | `-` | PARTIAL |
| Daylight Detector Block Entity | `-` | `-` | PARTIAL |
| End Portal Block Entity | `-` | `-` | PARTIAL |
| Hopper | `-` | `src/server/redstone/RedstoneEngine.cpp + src/server/world/WorldTick.cpp + src/server/container/HopperContainer.cpp` | PARTIAL |
| Trapped Chest Block Entity | `-` | `-` | PARTIAL |

---

## Client Particles

**42 files** (42 PARTIAL / 0 NOT_STARTED)

| Component | C++ Header | C++ Source | Status |
|-----------|------------|------------|--------|
| Block Leak Particle | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| Particle Manager | `-` | `client/ClientFx.{h,cpp}` (spawn dispatch + particle list) | PARTIAL |
| Item Pickup Particle | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| Elder Guardian Appearance Particle | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| Fireworks Spark Particle | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| Fire Smoke Particle | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| Water Suspend Particle | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| Flame Particle | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| Suspend Particle | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| Crack Particle | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| Block Dust Particle | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| Cloud Particle | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| Portal Particle | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| Damage Particle | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| Spell Particle | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| Campfire Smoke Particle | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| Dragon Breath Particle | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| Current Down Particle | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| Emotion Particle | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| Enchant Glyph Particle | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| Block Falling Dust Particle | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| Bubble Column Up Particle | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| Bubble Pop Particle | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| Emitter Particle | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| Explosion Large Particle | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| Explosion Smoke Particle | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| Rain Splash Particle | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| Large Fire Smoke Particle | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| Lava Ember Particle | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| No Render Particle | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| Note Particle | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| Water Bubble Particle | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| End Rod Particle | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| Fishing Particle | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| Sweep Attack Particle | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| Water Splash Particle | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| Barrier Particle | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| Explosion Emitter Particle | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| Red Dust Particle | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| Spit Particle | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| Squid Ink Particle | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| Totem Particle | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |

---

## Client Utilities

**14 files** (14 PARTIAL / 0 NOT_STARTED)

| Component | C++ Header | C++ Source | Status |
|-----------|------------|------------|--------|
| Selection Manager | `-` | `-` | PARTIAL |
| Input Util | `-` | `-` | PARTIAL |
| Png File | `-` | `-` | PARTIAL |
| Texts | `-` | `-` | PARTIAL |
| Text Format | `-` | `-` | PARTIAL |
| Screenshot Utils | `-` | `-` | PARTIAL |
| Clipboard | `-` | `-` | PARTIAL |
| Smooth Util | `-` | `-` | PARTIAL |
| Session | `-` | `-` | PARTIAL (offline --username session; official-account fields deferred) |
| Model Identifier | `-` | `-` | PARTIAL |
| Glfw Util | `-` | `-` | PARTIAL |
| Network Utils | `-` | `-` | PARTIAL |
| Default Skin Helper | `-` | `-` | PARTIAL |
| Raw Texture Data Loader | `-` | `-` | PARTIAL |

---

## Dedicated Server

**5 files** (5 PARTIAL / 0 NOT_STARTED)

| Component | C++ Header | C++ Source | Status |
|-----------|------------|------------|--------|
| Minecraft Dedicated Server | `-` | `-` | PARTIAL |
| Save All Command | `include/server/command/ServerCommands.h` | `src/server/command/ServerCommands.cpp + WorldPersistence.cpp (saveBasicData)` | PARTIAL |
| Save Off Command | `include/server/command/ServerCommands.h` | `src/server/command/ServerCommands.cpp + IntegratedServer.cpp (autosaveEnabled_)` | PARTIAL |
| Save On Command | `include/server/command/ServerCommands.h` | `src/server/command/ServerCommands.cpp + IntegratedServer.cpp (autosaveEnabled_)` | PARTIAL |
| Set Idle Timeout Command | `include/server/command/ServerCommands.h` | `src/server/command/ServerCommands.cpp + IntegratedServer.h (idleTimeoutMinutes_)` | PARTIAL |

---

## Advancements

**43 files** (43 PARTIAL / 0 NOT_STARTED)

| Component | C++ Header | C++ Source | Status |
|-----------|------------|------------|--------|
| Inventory Changed Criterion | `-` | `-` | PARTIAL |
| Placed Block Criterion | `-` | `-` | PARTIAL |
| Enter Block Criterion | `-` | `-` | PARTIAL |
| Killed By Crossbow Criterion | `-` | `-` | PARTIAL |
| Bred Animals Criterion | `-` | `-` | PARTIAL |
| Fishing Rod Hooked Criterion | `-` | `-` | PARTIAL |
| On Killed Criterion | `-` | `-` | PARTIAL |
| Nether Travel Criterion | `-` | `-` | PARTIAL |
| Changed Dimension Criterion | `-` | `-` | PARTIAL |
| Villager Trade Criterion | `-` | `-` | PARTIAL |
| Cured Zombie Villager Criterion | `-` | `-` | PARTIAL |
| Player Hurt Entity Criterion | `-` | `-` | PARTIAL |
| Tame Animal Criterion | `-` | `-` | PARTIAL |
| Channeled Lightning Criterion | `-` | `-` | PARTIAL |
| Summoned Entity Criterion | `-` | `-` | PARTIAL |
| Location Arrival Criterion | `-` | `-` | PARTIAL |
| Item Durability Changed Criterion | `-` | `-` | PARTIAL |
| Levitation Criterion | `-` | `-` | PARTIAL |
| Construct Beacon Criterion | `-` | `-` | PARTIAL |
| Effects Changed Criterion | `-` | `-` | PARTIAL |
| Entity Hurt Player Criterion | `-` | `-` | PARTIAL |
| Shot Crossbow Criterion | `-` | `-` | PARTIAL |
| Used Totem Criterion | `-` | `-` | PARTIAL |
| Enchanted Item Criterion | `-` | `-` | PARTIAL |
| Recipe Unlocked Criterion | `-` | `-` | PARTIAL |
| Consume Item Criterion | `-` | `-` | PARTIAL |
| Filled Bucket Criterion | `-` | `-` | PARTIAL |
| Player Advancement Tracker | `-` | `-` | PARTIAL |
| Tick Criterion | `-` | `-` | PARTIAL |
| Advancement Rewards | `-` | `-` | PARTIAL |
| Advancement | `-` | `-` | PARTIAL |
| Advancement Display | `-` | `-` | PARTIAL |
| Advancement Criterion | `-` | `-` | PARTIAL |
| Abstract Criterion Conditions | `-` | `-` | PARTIAL |
| Advancement Progress | `-` | `-` | PARTIAL |
| Criterion Progress | `-` | `-` | PARTIAL |
| Criterion Conditions | `-` | `-` | PARTIAL |
| Criterion | `-` | `-` | PARTIAL |
| Advancement Manager | `-` | `-` | PARTIAL |
| Advancement Frame | `-` | `-` | PARTIAL |
| Advancement Positioner | `-` | `-` | PARTIAL |
| Criteria Merger | `-` | `-` | PARTIAL |
| Criterions | `-` | `-` | PARTIAL |

---

## Loot Tables

**39 files** (39 PARTIAL / 0 NOT_STARTED)

| Component | C++ Header | C++ Source | Status |
|-----------|------------|------------|--------|
| Loot Conditions | `include/world/LootTables.h` | `world/LootTables.cpp (condition registry folded into conditionsPass)` | PARTIAL |
| Loot Functions | `-` | `-` | PARTIAL |
| Loot Entry | `include/world/LootTables.h` | `world/LootTables.cpp (rollEntry)` | PARTIAL |
| Loot Entries | `include/world/LootTables.h` | `world/LootTables.cpp (entry dispatch in rollEntry)` | PARTIAL |
| Loot Pool | `-` | `world/LootTables.cpp` | PARTIAL |
| Loot Context | `-` | `-` | PARTIAL |
| Combined Entry | `include/world/LootTables.h` | `world/LootTables.cpp (rollEntry)` | PARTIAL |
| Loot Manager | `-` | `server/loot/LootManager.cpp + world/LootTables.cpp` | PARTIAL |
| Loot Table | `world/LootTables.h` | `world/LootTables.cpp` | PARTIAL |
| Leaf Entry | `include/world/LootTables.h` | `world/LootTables.cpp (rollEntry)` | PARTIAL |
| Alternative Entry | `include/world/LootTables.h` | `world/LootTables.cpp (rollEntry alternatives/group/sequence/tag/dynamic)` | PARTIAL |
| Loot Table Entry | `include/world/LootTables.h` | `world/LootTables.cpp (rollEntry loot_table)` | PARTIAL |
| Alternative Loot Condition | `include/world/LootTables.h` | `world/LootTables.cpp (conditionsPass)` | PARTIAL |
| Loot Function | `-` | `-` | PARTIAL |
| Conditional Loot Function | `include/world/LootTables.h` | `world/LootTables.cpp (applyFunctions fn.condition)` | PARTIAL |
| Tag Entry | `include/world/LootTables.h` | `world/LootTables.cpp (rollEntry tag -> itemTagMembers)` | PARTIAL |
| Inverted Loot Condition | `include/world/LootTables.h` | `world/LootTables.cpp (conditionsPass)` | PARTIAL |
| Sequence Entry | `include/world/LootTables.h` | `world/LootTables.cpp (rollEntry sequence)` | PARTIAL |
| Group Entry | `include/world/LootTables.h` | `world/LootTables.cpp (rollEntry group)` | PARTIAL |
| Item Entry | `-` | `-` | PARTIAL |
| Dynamic Entry | `include/world/LootTables.h` | `world/LootTables.cpp (recognized; context-dependent, produces nothing)` | PARTIAL |
| Killed By Player Loot Condition | `include/world/LootTables.h` | `world/LootTables.cpp (conditionsPass)` | PARTIAL |
| Match Tool Loot Condition | `include/world/LootTables.h` | `world/LootTables.cpp (conditionsPass, ctx.tool)` | PARTIAL |
| Random Chance Loot Condition | `include/world/LootTables.h` | `world/LootTables.cpp (conditionsPass)` | PARTIAL |
| Random Chance With Looting Loot Condition | `include/world/LootTables.h` | `world/LootTables.cpp (conditionsPass)` | PARTIAL |
| Survives Explosion Loot Condition | `include/world/LootTables.h` | `world/LootTables.cpp (conditionsPass, ctx.explosion)` | PARTIAL |
| Table Bonus Loot Condition | `include/world/LootTables.h` | `world/LootTables.cpp (conditionsPass, ctx.lootingLevel)` | PARTIAL |
| Empty Entry | `include/world/LootTables.h` | `world/LootTables.cpp (produces nothing)` | PARTIAL |
| Limit Count Loot Function | `include/world/LootTables.h` | `world/LootTables.cpp (applyFunctions limit_count)` | PARTIAL |
| Explosion Decay Loot Function | `include/world/LootTables.h` | `world/LootTables.cpp (applyFunctions explosion_decay)` | PARTIAL |
| Looting Enchant Loot Function | `include/world/LootTables.h` | `world/LootTables.cpp (applyFunctions looting_enchant approx)` | PARTIAL |
| Set Count Loot Function | `-` | `-` | PARTIAL |
| Apply Bonus Loot Function | `include/world/LootTables.h` | `world/LootTables.cpp (applyFunctions looting_enchant/apply_bonus approx)` | PARTIAL |
| Loot Table Ranges | `-` | `world/LootTables.cpp` | PARTIAL |
| Loot Tables | `-` | `-` | PARTIAL |
| Binomial Loot Table Range | `-` | `-` | PARTIAL |
| Constant Loot Table Range | `-` | `-` | PARTIAL |
| Loot Table Range | `-` | `world/LootTables.cpp` | PARTIAL |
| Uniform Loot Table Range | `-` | `-` | PARTIAL |

---

## Items

**56 files** (56 PARTIAL / 0 NOT_STARTED)

| Component | C++ Header | C++ Source | Status |
|-----------|------------|------------|--------|
| Item Stack | `-` | `inventory/ItemStack.h` | PARTIAL |
| Items | `-` | `-` | PARTIAL |
| Item | `-` | `-` | PARTIAL |
| Spawn Egg Item | `-` | `-` | PARTIAL |
| Flint And Steel Item | `item/FlintAndSteelItem.h` | `item/FlintAndSteelItem.cpp` | PARTIAL |
| Filled Map Item | `-` | `-` | PARTIAL |
| Bow Item | `item/BowItem.h` | `item/BowItem.cpp + server/network/ServerPlayerEntity.cpp` | PARTIAL |
| Lily Pad Item | `-` | `-` | PARTIAL |
| Ender Eye Item | `-` | `-` | PARTIAL |
| Hoe Item | `-` | `-` | PARTIAL |
| Fire Charge Item | `-` | `-` | PARTIAL |
| Enchanted Book Item | `-` | `-` | PARTIAL |
| Glass Bottle Item | `-` | `-` | PARTIAL |
| Armor Materials | `-` | `-` | PARTIAL |
| Scaffolding Item | `-` | `-` | PARTIAL |
| Fish Bucket Item | `-` | `-` | PARTIAL |
| Chorus Fruit Item | `-` | `-` | PARTIAL |
| Saddle Item | `-` | `-` | PARTIAL |
| Firework Charge Item | `-` | `-` | PARTIAL |
| Dye Item | `-` | `-` | PARTIAL |
| Tool Materials | `-` | `-` | PARTIAL |
| Empty Map Item | `-` | `-` | PARTIAL |
| Banner Item | `-` | `-` | PARTIAL |
| Milk Bucket Item | `-` | `-` | PARTIAL |
| Enchanted Golden Apple Item | `-` | `-` | PARTIAL |
| Nether Star Item | `-` | `-` | PARTIAL |
| Item Placement Context | `-` | `-` | PARTIAL |
| Wall Standing Block Item | `-` | `-` | PARTIAL |
| Decoration Item | `-` | `-` | PARTIAL |
| Mushroom Stew Item | `-` | `-` | PARTIAL |
| Suspicious Stew Item | `-` | `-` | PARTIAL |
| Item Group | `-` | `-` | PARTIAL |
| Item Usage Context | `-` | `-` | PARTIAL |
| Banner Pattern Item | `-` | `-` | PARTIAL |
| Arrow Item | `-` | `-` | PARTIAL |
| Food Component | `-` | `-` | PARTIAL |
| Skull Item | `-` | `-` | PARTIAL |
| Spectral Arrow Item | `-` | `-` | PARTIAL |
| Tipped Arrow Item | `-` | `-` | PARTIAL |
| Armor Material | `-` | `-` | PARTIAL |
| Ranged Weapon Item | `-` | `-` | PARTIAL |
| Automatic Item Placement Context | `-` | `-` | PARTIAL |
| Tool Material | `-` | `-` | PARTIAL |
| Food Components | `-` | `-` | PARTIAL |
| Air Block Item | `-` | `-` | PARTIAL |
| Aliased Block Item | `-` | `-` | PARTIAL |
| Bed Item | `-` | `-` | PARTIAL |
| Book Item | `-` | `-` | PARTIAL |
| Dyeable Armor Item | `-` | `-` | PARTIAL |
| Dyeable Horse Armor Item | `-` | `-` | PARTIAL |
| Dyeable Item | `-` | `-` | PARTIAL |
| Horse Armor Item | `-` | `-` | PARTIAL |
| Item Frame Item | `-` | `-` | PARTIAL |
| Sign Item | `-` | `-` | PARTIAL |
| Tall Block Item | `-` | `-` | PARTIAL |
| Tool Item | `item/ToolItem.h` | `item/ToolItem.cpp` | PARTIAL |

---

## Entities

**12 files** (12 PARTIAL / 0 NOT_STARTED)

| Component | C++ Header | C++ Source | Status |
|-----------|------------|------------|--------|
| Spawn Restriction | `-` | `-` | PARTIAL |
| Entity Category | `entity/EntityType.h` | `-` | PARTIAL |
| Tnt Entity | `-` | `server/redstone/RedstoneEngine.cpp` | PARTIAL |
| Entity Pose | `-` | `-` | PARTIAL |
| Damage Util | `-` | `-` | PARTIAL |
| Ender Eye Entity | `entity/ItemEntity.h` | `entity/ItemEntity.cpp + server/entity/ProjectileManager.cpp` | PARTIAL |
| Entity Dimensions | `entity/EntityType.h` | `-` | PARTIAL |
| Entity Group | `enchantment/Enchantment.h` | `-` | PARTIAL |
| Equipment Slot | `-` | `-` | PARTIAL |
| Firework Entity | `-` | `server/entity/ProjectileManager.cpp` | PARTIAL |
| Projectile Util | `-` | `-` | PARTIAL |
| Spawn Type | `-` | `-` | PARTIAL |

---

## Chunks

**14 files** (14 PARTIAL / 0 NOT_STARTED)

| Component | C++ Header | C++ Source | Status |
|-----------|------------|------------|--------|
| Light Storage | `-` | `world/LightEngine.cpp` | PARTIAL |
| Chunk Status | `-` | `client/ClientChunkManager.cpp + world/ChunkSerializer.cpp` | PARTIAL |
| Sky Light Storage | `-` | `world/LightEngine.cpp` | PARTIAL |
| Chunk Cache | `-` | `client/ClientChunkManager.cpp + world/ChunkSerializer.cpp` | PARTIAL |
| Chunk Light Provider | `-` | `world/LightEngine.cpp` | PARTIAL |
| Level Propagator | `-` | `world/LightEngine.cpp` | PARTIAL |
| Chunk Sky Light Provider | `-` | `world/LightEngine.cpp` | PARTIAL |
| Lighting Provider | `-` | `world/LightEngine.cpp` | PARTIAL |
| Chunk Block Light Provider | `-` | `world/LightEngine.cpp` | PARTIAL |
| Chunk Manager | `-` | `client/ClientChunkManager.cpp + world/ChunkSerializer.cpp` | PARTIAL |
| Block Light Storage | `-` | `world/LightEngine.cpp` | PARTIAL |
| Chunk Provider | `-` | `client/ClientChunkManager.cpp + world/ChunkSerializer.cpp` | PARTIAL |
| Chunk Lighting View | `-` | `world/LightEngine.cpp` | PARTIAL |
| Lighting View | `-` | `world/LightEngine.cpp` | PARTIAL |

---

## Commands

**4 files** (4 PARTIAL / 0 NOT_STARTED)

| Component | C++ Header | C++ Source | Status |
|-----------|------------|------------|--------|
| Entity Selector Reader | `-` | `-` | PARTIAL |
| Entity Selector Options | `-` | `-` | PARTIAL |
| Entity Selector | `-` | `-` | PARTIAL |
| Float Range Argument | `-` | `-` | PARTIAL |

---

## Projectiles

**9 files** (9 PARTIAL / 0 NOT_STARTED)

| Component | C++ Header | C++ Source | Status |
|-----------|------------|------------|--------|
| Thrown Enderpearl Entity | `-` | `server/entity/ProjectileManager.cpp` | PARTIAL |
| Explosive Projectile Entity | `-` | `-` | PARTIAL |
| Small Fireball Entity | `entity/FireballEntity.h` | `entity/FireballEntity.cpp + server/entity/EntityManager.cpp` | PARTIAL |
| Fireball Entity | `entity/FireballEntity.h` | `entity/FireballEntity.cpp + server/entity/EntityManager.cpp` | PARTIAL |
| Dragon Fireball Entity | `entity/FireballEntity.h` | `entity/FireballEntity.cpp + server/entity/EntityManager.cpp` | PARTIAL |
| Abstract Fireball Entity | `entity/FireballEntity.h` | `entity/FireballEntity.cpp + server/entity/EntityManager.cpp` | PARTIAL |
| Snowball Entity | `-` | `-` | PARTIAL |
| Thrown Egg Entity | `-` | `-` | PARTIAL |
| Thrown Potion Entity | `-` | `server/entity/ProjectileManager.cpp` | PARTIAL |

---

## Containers

**21 files** (21 PARTIAL / 0 NOT_STARTED)

| Component | C++ Header | C++ Source | Status |
|-----------|------------|------------|--------|
| Generic Container | `-` | `-` | PARTIAL |
| Container Type | `-` | `-` | PARTIAL |
| Furnace Fuel Slot | `-` | `-` | PARTIAL |
| Blast Furnace Container | `-` | `-` | PARTIAL |
| Furnace Container | `-` | `-` | PARTIAL |
| Smoker Container | `-` | `-` | PARTIAL |
| Abstract Furnace Container | `-` | `-` | PARTIAL |
| Anvil Container | `-` | `-` | PARTIAL |
| Brewing Stand Container | `-` | `-` | PARTIAL |
| Container | `-` | `-` | PARTIAL |
| Crafting Container | `-` | `-` | PARTIAL |
| Crafting Result Slot | `-` | `-` | PARTIAL |
| Crafting Table Container | `-` | `-` | PARTIAL |
| Enchanting Table Container | `-` | `-` | PARTIAL |
| Furnace Output Slot | `-` | `-` | PARTIAL |
| Generic3x3 Container | `-` | `-` | PARTIAL |
| Hopper Container | `server/container/HopperContainer.cpp` | `server/container/HopperContainer.cpp + client/gui/screen/ingame/HopperScreen.cpp` | PARTIAL |
| Merchant Container | `-` | `-` | PARTIAL |
| Player Container | `-` | `-` | PARTIAL |
| Slot | `-` | `-` | PARTIAL |
| Slot Action Type | `-` | `-` | PARTIAL |

---

## Client Toasts

**4 files** (4 PARTIAL / 0 NOT_STARTED)

| Component | C++ Header | C++ Source | Status |
|-----------|------------|------------|--------|
| System Toast | `-` | `-` | PARTIAL |
| Advancement Toast | `-` | `-` | PARTIAL |
| Toast Manager | `-` | `-` | PARTIAL |
| Toast | `-` | `-` | PARTIAL |

---

## Client Options

**4 files** (4 PARTIAL / 0 NOT_STARTED)

| Component | C++ Header | C++ Source | Status |
|-----------|------------|------------|--------|
| Key Binding | `-` | `-` | PARTIAL |
| Server List | `-` | `-` | PARTIAL |
| Hotbar Storage Entry | `-` | `-` | PARTIAL |
| Hotbar Storage | `-` | `-` | PARTIAL |

---

## NBT

**2 files** (2 PARTIAL / 0 NOT_STARTED)

| Component | C++ Header | C++ Source | Status |
|-----------|------------|------------|--------|
| Tag | `-` | `nbt/Tag.h` | PARTIAL |
| Nbt Helper | `-` | `-` | PARTIAL |

---

## Server Commands

**15 files** (15 PARTIAL / 0 NOT_STARTED)

| Component | C++ Header | C++ Source | Status |
|-----------|------------|------------|--------|
| Spread Players Command | `include/server/command/SpreadPlayersCommand.h` | `src/server/command/SpreadPlayersCommand.cpp + PlayPacketHandlers.cpp (spreadPlayersForCommand)` | PARTIAL |
| Server Command Source | `server/command/CommandManager.h` | `server/command/CommandManager.cpp` | PARTIAL |
| Loot Command | `include/server/command/ServerCommands.h` | `src/server/command/ServerCommands.cpp + PlayPacketHandlers.cpp (lootForCommand, LootTables::roll)` | PARTIAL |
| Advancement Command | `include/server/command/ServerCommands.h` | `src/server/command/ServerCommands.cpp + PlayPacketHandlers.cpp (advancementForCommand, PlayerAdvancements::revoke)` | PARTIAL |
| Command Source | `server/command/CommandManager.h` | `server/command/CommandManager.cpp` | PARTIAL |
| Boss Bar Command | `include/server/command/ServerCommands.h` | `src/server/command/ServerCommands.cpp + PlayPacketHandlers.cpp (sendBossBarForCommand, commandBossBars_)` | PARTIAL |
| Weather Command | `include/server/command/WorldCommands.h` | `src/server/command/WorldCommands.cpp + WorldTick.cpp (GameStateChangeS2CPacket reasons 1/2/7/8)` | PARTIAL |
| Clone Command | `include/server/command/CloneCommand.h` | `src/server/command/CloneCommand.cpp + WorldEditCommands.cpp (cloneBlocksForCommand)` | PARTIAL |
| Title Command | `include/server/command/WorldCommands.h` | `src/server/command/WorldCommands.cpp (chat fallback, no title packets)` | PARTIAL |
| Replace Item Command | `include/server/command/ReplaceItemCommand.h` | `src/server/command/ReplaceItemCommand.cpp + ChestContainer.cpp (replaceBlockItemForCommand)` | PARTIAL |
| Command Output | `server/command/CommandManager.h` | `server/command/CommandManager.cpp` | PARTIAL |
| Recipe Command | `include/server/command/ServerCommands.h` | `src/server/command/ServerCommands.cpp + PlayPacketHandlers.cpp (recipeForCommand, unlockedAdvancementRecipes_)` | PARTIAL |
| Tell Raw Command | `include/server/command/WorldCommands.h` | `src/server/command/WorldCommands.cpp (chat fallback, no raw-json packet)` | PARTIAL |
| Set World Spawn Command | `include/server/command/WorldCommands.h` | `src/server/command/WorldCommands.cpp + PlayPacketHandlers.cpp (setSpawnPoint)` | PARTIAL |
| Default Game Mode Command | `include/server/command/WorldCommands.h` | `src/server/command/WorldCommands.cpp + PlayPacketHandlers.cpp (setDefaultGameModeForCommand)` | PARTIAL |

---

## Villages

**9 files** (9 PARTIAL / 0 NOT_STARTED)

| Component | C++ Header | C++ Source | Status |
|-----------|------------|------------|--------|
| Trade Offers | `-` | `-` | PARTIAL |
| Villager Profession | `-` | `-` | PARTIAL |
| Trader Inventory | `-` | `-` | PARTIAL |
| Simple Trader | `-` | `-` | PARTIAL |
| Trader | `-` | `-` | PARTIAL |
| Trade Offer | `-` | `-` | PARTIAL |
| Trader Offer List | `-` | `-` | PARTIAL |
| Villager Data Container | `-` | `-` | PARTIAL |
| Villager Type | `-` | `-` | PARTIAL |

---

## Points of Interest

**4 files** (4 PARTIAL / 0 NOT_STARTED)

| Component | C++ Header | C++ Source | Status |
|-----------|------------|------------|--------|
| Point Of Interest Type | `-` | `village/PointOfInterest.cpp` | PARTIAL |
| Point Of Interest Storage | `-` | `village/PointOfInterest.cpp` | PARTIAL |
| Point Of Interest Set | `-` | `village/PointOfInterest.cpp` | PARTIAL |
| Point Of Interest | `-` | `village/PointOfInterest.cpp` | PARTIAL |

---

## Fluids

**8 files** (8 PARTIAL / 0 NOT_STARTED)

| Component | C++ Header | C++ Source | Status |
|-----------|------------|------------|--------|
| Fluid State | `-` | `-` | PARTIAL |
| Lava Fluid | `-` | `-` | PARTIAL |
| Water Fluid | `-` | `-` | PARTIAL |
| Fluid State Impl | `-` | `-` | PARTIAL |
| Empty Fluid | `-` | `-` | PARTIAL |
| Fluid | `-` | `-` | PARTIAL |
| Fluids | `-` | `-` | PARTIAL |
| Base Fluid | `-` | `-` | PARTIAL |

---

## Client Search

**6 files** (6 PARTIAL / 0 NOT_STARTED)

| Component | C++ Header | C++ Source | Status |
|-----------|------------|------------|--------|
| Suffix Array | `-` | `-` | PARTIAL |
| Identifier Searchable Container | `-` | `-` | PARTIAL |
| Search Manager | `-` | `-` | PARTIAL |
| Searchable | `-` | `-` | PARTIAL |
| Searchable Container | `-` | `-` | PARTIAL |
| Text Searchable Container | `-` | `-` | PARTIAL |

---

## Client Networking

**6 files** (6 PARTIAL / 0 NOT_STARTED)

| Component | C++ Header | C++ Source | Status |
|-----------|------------|------------|--------|
| Multiplayer Server List Pinger | `-` | `-` | PARTIAL |
| Other Client Player Entity | `-` | `-` | PARTIAL |
| Player List Entry | `-` | `-` | PARTIAL |
| Abstract Client Player Entity | `-` | `-` | PARTIAL |
| Server Info | `-` | `-` | PARTIAL |
| Client Advancement Manager | `-` | `-` | PARTIAL |

---

## Maps

**2 files** (2 PARTIAL / 0 NOT_STARTED)

| Component | C++ Header | C++ Source | Status |
|-----------|------------|------------|--------|
| Map State | `-` | `-` | PARTIAL |
| Map Icon | `-` | `-` | PARTIAL |

---

## Entity AI

**30 files** (30 PARTIAL / 0 NOT_STARTED)

| Component | C++ Header | C++ Source | Status |
|-----------|------------|------------|--------|
| Melee Attack Goal | `entity/ai/goal/HostileMeleeGoal.h` | `entity/ai/goal/HostileMeleeGoal.cpp` | PARTIAL |
| Move Through Village Goal | `entity/ai/goal/VillageGoals.h` | `entity/ai/goal/VillageGoals.cpp` | PARTIAL |
| Bow Attack Goal | `entity/ai/goal/HostileRangedGoal.h` | `entity/ai/goal/HostileRangedGoal.cpp` | PARTIAL |
| Projectile Attack Goal | `entity/ai/goal/HostileRangedGoal.h` | `entity/ai/goal/HostileRangedGoal.cpp` | PARTIAL |
| Tempt Goal | `entity/ai/goal/TemptGoal.h` | `entity/ai/goal/TemptGoal.cpp` | PARTIAL |
| Break Door Goal | `entity/ai/goal/VillageGoals.h` | `entity/ai/goal/VillageGoals.cpp` | PARTIAL |
| Dolphin Jump Goal | `entity/ai/goal/MoveGoals.h` | `entity/ai/goal/MoveGoals.cpp` | PARTIAL |
| Flee Entity Goal | `entity/ai/goal/EscapeDangerGoal.h` | `entity/ai/goal/EscapeDangerGoal.cpp` | PARTIAL |
| Breathe Air Goal | `entity/ai/goal/MoveGoals.h` | `entity/ai/goal/MoveGoals.cpp` | PARTIAL |
| Move To Target Pos Goal | `entity/ai/goal/MoveGoals.h` | `entity/ai/goal/MoveGoals.cpp` | PARTIAL |
| Track Iron Golem Target Goal | `entity/ai/goal/TargetGoals.h` | `entity/ai/goal/TargetGoals.cpp` | PARTIAL |
| Escape Sunlight Goal | `entity/ai/goal/AvoidSunlightGoal.h` | `entity/ai/goal/AvoidSunlightGoal.cpp (shared shade-seek)` | PARTIAL |
| Go To Village Goal | `entity/ai/goal/VillageGoals.h` | `entity/ai/goal/VillageGoals.cpp` | PARTIAL |
| Wander Around Point Of Interest Goal | `entity/ai/goal/VillageGoals.h` | `entity/ai/goal/VillageGoals.cpp` | PARTIAL |
| Revenge Goal | `entity/ai/goal/TargetGoals.h` | `entity/ai/goal/TargetGoals.cpp` | PARTIAL |
| Move Into Water Goal | `entity/ai/goal/MoveGoals.h` | `entity/ai/goal/MoveGoals.cpp` | PARTIAL |
| Track Target Goal | `entity/ai/goal/TargetGoals.h` | `entity/ai/goal/TargetGoals.cpp` | PARTIAL |
| Swim Around Goal | `entity/ai/goal/MoveGoals.h` | `entity/ai/goal/MoveGoals.cpp` | PARTIAL |
| Go To Walk Target Goal | `entity/ai/goal/MoveGoals.h` | `entity/ai/goal/MoveGoals.cpp` | PARTIAL |
| Dive Jumping Goal | `entity/ai/goal/MoveGoals.h` | `entity/ai/goal/MoveGoals.cpp` | PARTIAL |
| Zombie Attack Goal | `entity/ai/goal/HostileMeleeGoal.h` | `entity/ai/goal/HostileMeleeGoal.cpp` | PARTIAL |
| Follow Target Goal | `entity/ai/goal/TargetGoals.h` | `entity/ai/goal/TargetGoals.cpp` | PARTIAL |
| Iron Golem Look Goal | `entity/ai/goal/TargetGoals.h` | `entity/ai/goal/TargetGoals.cpp` | PARTIAL |
| Long Door Interact Goal | `entity/ai/goal/DoorInteractGoal.h` | `entity/ai/goal/DoorInteractGoal.cpp` | PARTIAL |
| Swim Goal | `entity/ai/goal/SwimGoal.h` | `entity/ai/goal/SwimGoal.cpp` | PARTIAL |
| Attack Goal | `entity/ai/goal/HostileMeleeGoal.h` | `entity/ai/goal/HostileMeleeGoal.cpp` | PARTIAL |
| Disableable Follow Target Goal | `entity/ai/goal/TargetGoals.h` | `entity/ai/goal/TargetGoals.cpp` | PARTIAL |
| Go To Entity Goal | `entity/ai/goal/MoveGoals.h` | `entity/ai/goal/MoveGoals.cpp` | PARTIAL |
| Go To Entity Target Goal | `entity/ai/goal/MoveGoals.h` | `entity/ai/goal/MoveGoals.cpp` | PARTIAL |
| Weighted Goal | `entity/ai/goal/TargetGoals.h` | `entity/ai/goal/TargetGoals.cpp` | PARTIAL |

---

## Status Effects

**3 files** (3 PARTIAL / 0 NOT_STARTED)

| Component | C++ Header | C++ Source | Status |
|-----------|------------|------------|--------|
| Status Effect Instance | `-` | `-` | PARTIAL |
| Status Effect | `effect/StatusEffect.h` | `effect/StatusEffect.cpp` | PARTIAL |
| Status Effect Util | `-` | `-` | PARTIAL |

---

## Network Protocol

**20 files** (20 PARTIAL / 0 NOT_STARTED)

| Component | C++ Header | C++ Source | Status |
|-----------|------------|------------|--------|
| Player Respawn S2 C Packet | `-` | `DimensionChangeS2CPacket.h + GameJoinS2CPacket.h` | PARTIAL |
| Update Player Abilities C2 S Packet | `network/packet/UpdatePlayerAbilitiesC2SPacket.h` | `network/packet/UpdatePlayerAbilitiesC2SPacket.cpp` | PARTIAL |
| Entity S2 C Packet | `-` | `TeleportEntityS2CPacket.h + EntityVelocityS2CPacket.h` | PARTIAL |
| Scoreboard Objective Update S2 C Packet | `-` | `network/packet/ScoreboardPackets.h` | PARTIAL |
| Creative Inventory Action C2 S Packet | `-` | `network/packet/SetInventorySlotC2SPacket + JavaClientTranslator` | PARTIAL |
| Query Block Nbt C2 S Packet | `-` | `network/packet/QueryNbtC2SPacket.h` | PARTIAL |
| Query Entity Nbt C2 S Packet | `-` | `network/packet/QueryNbtC2SPacket.h` | PARTIAL |
| Vehicle Move C2 S Packet | `-` | `-` | PARTIAL |
| Scoreboard Player Update S2 C Packet | `-` | `network/packet/ScoreboardPackets.h` | PARTIAL |
| Custom Payload C2 S Packet | `-` | `network/packet/CustomPayloadC2SPacket.h (minecraft:brand channel)` | PARTIAL |
| Scoreboard Display S2 C Packet | `-` | `network/packet/ScoreboardPackets.h` | PARTIAL |
| Set Trade Offers S2 C Packet | `-` | `merchant offers via OpenMerchantS2CPacket/MerchantTradeC2SPacket` | PARTIAL |
| World Event S2 C Packet | `network/packet/s2c/play/WorldEventS2CPacket.h` | `network/packet/s2c/play/WorldEventS2CPacket.cpp + client/ClientFx.cpp (event 2001)` | PARTIAL |
| Button Click C2 S Packet | `-` | `container action packets (EnchantItemC2S etc.)` | PARTIAL |
| Client Status C2 S Packet | `-` | `network/packet/ClientCommandC2SPacket.h (PERFORM_RESPAWN/REQUEST_STATS)` | PARTIAL |
| Confirm Gui Action C2 S Packet | `network/packet/ConfirmGuiActionC2SPacket.h` | `network/packet/ConfirmGuiActionC2SPacket.cpp` | PARTIAL |
| Hand Swing C2 S Packet | `network/packet/HandSwingC2SPacket.h` | `network/packet/HandSwingC2SPacket.cpp` | PARTIAL |
| Request Command Completions C2 S Packet | `network/packet/RequestCommandCompletionsC2SPacket.h` | `network/packet/RequestCommandCompletionsC2SPacket.cpp` | PARTIAL |
| Advancement Update S2 C Packet | `-` | `network/packet/AdvancementPackets.h` | PARTIAL |
| Player Spawn Position S2 C Packet | `-` | `world spawn in GameJoinS2CPacket` | PARTIAL |

---

## Server World

**3 files** (3 PARTIAL / 0 NOT_STARTED)

| Component | C++ Header | C++ Source | Status |
|-----------|------------|------------|--------|
| Simple Tick Scheduler | `-` | `-` | PARTIAL |
| Server Tick Scheduler | `-` | `-` | PARTIAL |
| Block Action | `-` | `-` | PARTIAL |

---

## Client Colors

**5 files** (5 PARTIAL / 0 NOT_STARTED)

| Component | C++ Header | C++ Source | Status |
|-----------|------------|------------|--------|
| Block Colors | `-` | `-` | PARTIAL |
| Biome Colors | `-` | `-` | PARTIAL |
| Item Colors | `-` | `-` | PARTIAL |
| Foliage Colors | `-` | `-` | PARTIAL |
| Grass Colors | `-` | `-` | PARTIAL |

---

## Damage Handling

**2 files** (2 PARTIAL / 0 NOT_STARTED)

| Component | C++ Header | C++ Source | Status |
|-----------|------------|------------|--------|
| Damage Source | `-` | `-` | PARTIAL |
| Damage Tracker | `-` | `-` | PARTIAL |

---

## Text Components

**1 files** (1 PARTIAL / 0 NOT_STARTED)

| Component | C++ Header | C++ Source | Status |
|-----------|------------|------------|--------|
| Texts | `-` | `-` | PARTIAL |

---

## Pistons

**2 files** (2 PARTIAL / 0 NOT_STARTED)

| Component | C++ Header | C++ Source | Status |
|-----------|------------|------------|--------|
| Piston Handler | `-` | `-` | PARTIAL |
| Piston Behavior | `-` | `-` | PARTIAL |

---

## Client Resources

**4 files** (4 PARTIAL / 0 NOT_STARTED)

| Component | C++ Header | C++ Source | Status |
|-----------|------------|------------|--------|
| Language Manager | `-` | `-` | PARTIAL |
| I18n | `-` | `-` | PARTIAL |
| Language Definition | `-` | `-` | PARTIAL |
| Splash Text Resource Supplier | `-` | `-` | PARTIAL |

---

## Entity Decorations

**1 files** (1 PARTIAL / 0 NOT_STARTED)

| Component | C++ Header | C++ Source | Status |
|-----------|------------|------------|--------|
| Abstract Decoration Entity | `entity/ItemFrameEntity.h` | `entity/ItemFrameEntity.cpp` | PARTIAL |

---

## Player Entity

**3 files** (3 PARTIAL / 0 NOT_STARTED)

| Component | C++ Header | C++ Source | Status |
|-----------|------------|------------|--------|
| Hunger Manager | `-` | `-` | PARTIAL |
| Item Cooldown Manager | `-` | `-` | PARTIAL |
| Player Abilities | `-` | `-` | PARTIAL |

---

## Particles

**1 files** (1 PARTIAL / 0 NOT_STARTED)

| Component | C++ Header | C++ Source | Status |
|-----------|------------|------------|--------|
| Particle Types | `-` | `client/ClientFx.cpp` (58-type registry table) | PARTIAL |

---

## Inventory

**2 files** (2 PARTIAL / 0 NOT_STARTED)

| Component | C++ Header | C++ Source | Status |
|-----------|------------|------------|--------|
| Crafting Inventory | `-` | `-` | PARTIAL |
| Crafting Result Inventory | `-` | `-` | PARTIAL |

---

## Networking

**4 files** (4 PARTIAL / 0 NOT_STARTED)

| Component | C++ Header | C++ Source | Status |
|-----------|------------|------------|--------|
| Client Play Packet Listener | `-` | `network/listener/ClientPlayPacketListener.h` | PARTIAL |
| Server Play Packet Listener | `-` | `network/listener/ServerPlayPacketListener.h` | PARTIAL |
| Packet | `-` | `network/Packet.h` | PARTIAL |
| Packet Listener | `-` | `network/listener/PacketListener.h` | PARTIAL |

---

## Potions

**3 files** (3 PARTIAL / 0 NOT_STARTED)

| Component | C++ Header | C++ Source | Status |
|-----------|------------|------------|--------|
| Potion Util | `-` | `-` | PARTIAL |
| Potion | `-` | `-` | PARTIAL |
| Potions | `-` | `-` | PARTIAL |

---

## Recipes

**22 files** (22 PARTIAL / 0 NOT_STARTED)

| Component | C++ Header | C++ Source | Status |
|-----------|------------|------------|--------|
| Ingredient | `world/RecipeManager.h` | `world/RecipeManager.cpp | PARTIAL |
| Recipe Manager | `-` | `-` | PARTIAL |
| Shapeless Recipe | `-` | `-` | PARTIAL |
| Recipe | `-` | `-` | PARTIAL |
| Shaped Recipe | `-` | `-` | PARTIAL |
| Recipe Serializer | `-` | `-` | PARTIAL |
| Abstract Cooking Recipe | `world/RecipeManager.h` | `world/RecipeManager.cpp (cooking types smelting/blasting/smoking/campfire) | PARTIAL |
| Brewing Recipe Registry | `item/PotionBrewing.h` | `item/PotionBrewing.cpp` | PARTIAL |
| Recipe Type | `-` | `-` | PARTIAL |
| Cooking Recipe Serializer | `world/RecipeManager.h` | `world/RecipeManager.cpp (JSON cooking loader) | PARTIAL |
| Recipe Finder | `-` | `-` | PARTIAL |
| Special Recipe Serializer | `-` | `-` | PARTIAL |
| Stonecutting Recipe | `-` | `-` | PARTIAL |
| Blasting Recipe | `world/RecipeManager.h` | `world/RecipeManager.cpp (cookIndex=1) | PARTIAL |
| Campfire Cooking Recipe | `world/RecipeManager.h` | `world/RecipeManager.cpp (cookIndex=3) | PARTIAL |
| Crafting Recipe | `world/RecipeManager.h` | `world/RecipeManager.cpp (matchCrafting/matchCrafting2x2) | PARTIAL |
| Recipe Grid Aligner | `-` | `-` | PARTIAL |
| Recipe Input Provider | `-` | `-` | PARTIAL |
| Recipe Unlocker | `-` | `-` | PARTIAL |
| Smelting Recipe | `-` | `-` | PARTIAL |
| Smoking Recipe | `-` | `-` | PARTIAL |
| Special Crafting Recipe | `-` | `-` | PARTIAL |

---

## Structure Processors

**1 files** (1 PARTIAL / 0 NOT_STARTED)

| Component | C++ Header | C++ Source | Status |
|-----------|------------|------------|--------|
| Structure Processor | `-` | `world/structure/processor/StructureProcessor.h` | PARTIAL |

---

## Enchantments

**15 files** (15 PARTIAL / 0 NOT_STARTED)

| Component | C++ Header | C++ Source | Status |
|-----------|------------|------------|--------|
| Luck Enchantment | `enchantment/Enchantment.h` | `enchantment/Enchantment.cpp` | PARTIAL |
| Channeling Enchantment | `enchantment/Enchantment.h` | `enchantment/Enchantment.cpp` | PARTIAL |
| Infinity Enchantment | `enchantment/Enchantment.h` | `enchantment/Enchantment.cpp` | PARTIAL |
| Loyalty Enchantment | `enchantment/Enchantment.h` | `enchantment/Enchantment.cpp` | PARTIAL |
| Lure Enchantment | `enchantment/Enchantment.h` | `enchantment/Enchantment.cpp` | PARTIAL |
| Multishot Enchantment | `enchantment/Enchantment.h` | `enchantment/Enchantment.cpp` | PARTIAL |
| Piercing Enchantment | `enchantment/Enchantment.h` | `enchantment/Enchantment.cpp` | PARTIAL |
| Riptide Enchantment | `enchantment/Enchantment.h` | `enchantment/Enchantment.cpp` | PARTIAL |
| Impaling Enchantment | `enchantment/Enchantment.h` | `enchantment/Enchantment.cpp` | PARTIAL |
| Power Enchantment | `enchantment/Enchantment.h` | `enchantment/Enchantment.cpp` | PARTIAL |
| Punch Enchantment | `enchantment/Enchantment.h` | `enchantment/Enchantment.cpp` | PARTIAL |
| Vanishing Curse Enchantment | `enchantment/Enchantment.h` | `enchantment/Enchantment.cpp` | PARTIAL |
| Binding Curse Enchantment | `enchantment/Enchantment.h` | `enchantment/Enchantment.cpp` | PARTIAL |
| Flame Enchantment | `enchantment/Enchantment.h` | `enchantment/Enchantment.cpp` | PARTIAL |
| Quick Charge Enchantment | `enchantment/Enchantment.h` | `enchantment/Enchantment.cpp` | PARTIAL |

---

## Structure Rules

**1 files** (1 PARTIAL / 0 NOT_STARTED)

| Component | C++ Header | C++ Source | Status |
|-----------|------------|------------|--------|
| Rule Test | `-` | `world/structure/rule/RuleTest.h` | PARTIAL |

---

## Client Core

**6 files** (6 PARTIAL / 0 NOT_STARTED)

| Component | C++ Header | C++ Source | Status |
|-----------|------------|------------|--------|
| Run Args | `-` | `client/RunArgs.h` | PARTIAL |
| Window Event Handler | `-` | `client/WindowEventHandler.h` | PARTIAL |
| Client Game Session | `-` | `client/IntegratedGameSession.cpp` | PARTIAL (in-memory session; official-account auth deferred) |
| Window Settings | `-` | `client/WindowSettings.h` | PARTIAL |
| Chest Animation Progress | `-` | `client/ChestAnimationProgress.h` | PARTIAL |
| Tooltip Context | `-` | `-` | PARTIAL |

---

## Client Input

**2 files** (2 PARTIAL / 0 NOT_STARTED)

| Component | C++ Header | C++ Source | Status |
|-----------|------------|------------|--------|
| Keyboard Input | `-` | `-` | PARTIAL |
| Input | `-` | `-` | PARTIAL |

---

## Statistics

**5 files** (5 PARTIAL / 0 NOT_STARTED)

| Component | C++ Header | C++ Source | Status |
|-----------|------------|------------|--------|
| Stat Handler | `-` | `-` | PARTIAL |
| Server Stat Handler | `-` | `-` | PARTIAL |
| Stat | `-` | `-` | PARTIAL |
| Stat Formatter | `-` | `-` | PARTIAL |
| Stat Type | `-` | `-` | PARTIAL |

---
