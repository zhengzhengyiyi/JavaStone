#!/usr/bin/env python3
"""Re-bucket the IntegratedServer_<Theme>.cpp files into Java-style paths.

Reads every src/server/IntegratedServer_*.cpp, extracts each member
function definition verbatim (doc comments included), and rewrites them
under Java-mirroring paths:

  server/network/ServerPlayNetworkHandler.cpp   <- C2S packet handlers
  server/network/ServerPlayerEntity.cpp         <- player entity logic
  server/network/ServerItemCooldownManager.cpp  <- item cooldowns
  server/integrated/IntegratedPlayerManager.cpp <- respawn/save/teleport
  server/advancement/PlayerAdvancements.cpp     <- advancement triggers
  server/world/ServerWorld.cpp                  <- world ticking
  server/world/PortalForcer.cpp                 <- nether/end portals
  server/world/explosion/Explosion.cpp          <- explodeAt
  server/world/WorldPersistence.cpp             <- entity/basic save-load
  server/entity/EntityManager.cpp               <- animal sim loop
  server/entity/ItemEntityManager.cpp           <- dropped items
  server/entity/ProjectileManager.cpp           <- throw*/splash
  server/entity/boss/dragon/EnderDragonFight.cpp<- dragon fight
  server/enchantment/EnchantmentEffects.cpp     <- thorns/frost walker
  server/loot/LootManager.cpp                   <- block/entity loot
  server/command/WorldEditCommands.cpp          <- /setblock /fill impls
  server/village/VillagerManager.cpp            <- villager jobs/trades
  server/container/*Container.cpp               <- screen handlers
"""
import re
import glob
import os
import sys

MAP = {
    # ---- network handlers (Java ServerPlayNetworkHandler) ----
    'handlePlayerAction': 'src/server/network/ServerPlayNetworkHandler.cpp',
    'handleBlockInteract': 'src/server/network/ServerPlayNetworkHandler.cpp',
    'handleInteractItem': 'src/server/network/ServerPlayNetworkHandler.cpp',
    'handleEntityInteract': 'src/server/network/ServerPlayNetworkHandler.cpp',
    'updatePlayerPosition': 'src/server/network/ServerPlayNetworkHandler.cpp',
    # ---- player entity (Java ServerPlayerEntity / LivingEntity) ----
    'nextLevelExperience': 'src/server/network/ServerPlayerEntity.cpp',
    'addExperience': 'src/server/network/ServerPlayerEntity.cpp',
    'sendExperienceUpdate': 'src/server/network/ServerPlayerEntity.cpp',
    'tickUsingItem': 'src/server/network/ServerPlayerEntity.cpp',
    'stopUsingItem': 'src/server/network/ServerPlayerEntity.cpp',
    'killPlayer': 'src/server/network/ServerPlayerEntity.cpp',
    'trySleepBed': 'src/server/network/ServerPlayerEntity.cpp',
    'reduceDamageByArmor': 'src/server/network/ServerPlayerEntity.cpp',
    'wearArmor': 'src/server/network/ServerPlayerEntity.cpp',
    'damagePlayerLocked': 'src/server/network/ServerPlayerEntity.cpp',
    'applyDamageLocked': 'src/server/network/ServerPlayerEntity.cpp',
    'tryUseTotemOfUndying': 'src/server/network/ServerPlayerEntity.cpp',
    'tickStatusEffects': 'src/server/network/ServerPlayerEntity.cpp',
    'sendEffectsUpdate': 'src/server/network/ServerPlayerEntity.cpp',
    'playerEffectsSnapshot': 'src/server/network/ServerPlayerEntity.cpp',
    'applyPlayerEffect': 'src/server/network/ServerPlayerEntity.cpp',
    'clearPlayerEffect': 'src/server/network/ServerPlayerEntity.cpp',
    'tickPlayerVitals': 'src/server/network/ServerPlayerEntity.cpp',
    'syncVitalsIfChanged': 'src/server/network/ServerPlayerEntity.cpp',
    'sendVitalsUpdate': 'src/server/network/ServerPlayerEntity.cpp',
    'sendInventorySync': 'src/server/network/ServerPlayerEntity.cpp',
    'sendInventorySyncLocked': 'src/server/network/ServerPlayerEntity.cpp',
    'sendInventorySyncImpl': 'src/server/network/ServerPlayerEntity.cpp',
    'dropSelectedItem': 'src/server/network/ServerPlayerEntity.cpp',
    # ---- item cooldowns (Java ServerItemCooldownManager) ----
    'setItemCooldown': 'src/server/network/ServerItemCooldownManager.cpp',
    'isItemOnCooldown': 'src/server/network/ServerItemCooldownManager.cpp',
    # ---- player manager (Java IntegratedPlayerManager / PlayerManager) ----
    'respawnPlayer': 'src/server/integrated/IntegratedPlayerManager.cpp',
    'armTeleportConfirm': 'src/server/integrated/IntegratedPlayerManager.cpp',
    'setSavedPlayer': 'src/server/integrated/IntegratedPlayerManager.cpp',
    'loadSavedInventory': 'src/server/integrated/IntegratedPlayerManager.cpp',
    # ---- advancements (Java PlayerAdvancements / ServerAdvancementLoader) ----
    'initPlayerAdvancements': 'src/server/advancement/PlayerAdvancements.cpp',
    'fireAdvancements': 'src/server/advancement/PlayerAdvancements.cpp',
    'triggerAdvancementRecipeUnlocked': 'src/server/advancement/PlayerAdvancements.cpp',
    'advancementContext': 'src/server/advancement/PlayerAdvancements.cpp',
    'advancementContextLocked': 'src/server/advancement/PlayerAdvancements.cpp',
    'pollAdvancementLocation': 'src/server/advancement/PlayerAdvancements.cpp',
    'tickAdvancementEnterBlock': 'src/server/advancement/PlayerAdvancements.cpp',
    # ---- world ticking (Java ServerWorld) ----
    'initRedstoneEngine': 'src/server/world/ServerWorld.cpp',
    'tickFurnaces': 'src/server/world/ServerWorld.cpp',
    'tickBrewingStands': 'src/server/world/ServerWorld.cpp',
    'tickPressurePlates': 'src/server/world/ServerWorld.cpp',
    'tickMobSpawners': 'src/server/world/ServerWorld.cpp',
    'tickWorldTime': 'src/server/world/ServerWorld.cpp',
    'sendWorldTimeUpdate': 'src/server/world/ServerWorld.cpp',
    'sendBlockUpdate': 'src/server/world/ServerWorld.cpp',
    # ---- portals (Java world/PortalForcer) ----
    'tickPortalTravel': 'src/server/world/PortalForcer.cpp',
    'beginPortalTravel': 'src/server/world/PortalForcer.cpp',
    'travelThroughPortal': 'src/server/world/PortalForcer.cpp',
    'travelEndPortal': 'src/server/world/PortalForcer.cpp',
    'findPortalNear': 'src/server/world/PortalForcer.cpp',
    'createPortal': 'src/server/world/PortalForcer.cpp',
    'ensureNetherSpawn': 'src/server/world/PortalForcer.cpp',
    'safeSpawnColumnY': 'src/server/world/PortalForcer.cpp',
    'findSafeSpawnPosition': 'src/server/world/PortalForcer.cpp',
    # ---- explosion (Java world/explosion/Explosion) ----
    'explodeAt': 'src/server/world/explosion/Explosion.cpp',
    # ---- world persistence ----
    'savePersistedEntities': 'src/server/world/WorldPersistence.cpp',
    'loadPersistedEntities': 'src/server/world/WorldPersistence.cpp',
    'spawnImportedChunkEntities': 'src/server/world/WorldPersistence.cpp',
    'saveBasicData': 'src/server/world/WorldPersistence.cpp',
    # ---- entity manager (animal sim) ----
    'advanceAnimalsToNow': 'src/server/entity/EntityManager.cpp',
    'animalLoop': 'src/server/entity/EntityManager.cpp',
    'broadcastAnimalPositions': 'src/server/entity/EntityManager.cpp',
    'handleAnimalAttack': 'src/server/entity/EntityManager.cpp',
    'spawnAnimalByType': 'src/server/entity/EntityManager.cpp',
    # ---- dropped items (Java entity/ItemEntity lifecycle) ----
    'dropItemStack': 'src/server/entity/ItemEntityManager.cpp',
    'tickDroppedItems': 'src/server/entity/ItemEntityManager.cpp',
    'tryPickupDroppedItem': 'src/server/entity/ItemEntityManager.cpp',
    # ---- projectiles ----
    'throwEyeOfEnder': 'src/server/entity/ProjectileManager.cpp',
    'throwEnderPearl': 'src/server/entity/ProjectileManager.cpp',
    'throwPotion': 'src/server/entity/ProjectileManager.cpp',
    'applyPotionSplash': 'src/server/entity/ProjectileManager.cpp',
    # ---- ender dragon fight (Java entity/boss/dragon/EnderDragonFight) ----
    'ensureEndDragonFight': 'src/server/entity/boss/dragon/EnderDragonFight.cpp',
    'sendDragonBossBarAdd': 'src/server/entity/boss/dragon/EnderDragonFight.cpp',
    'sendDragonBossBarProgress': 'src/server/entity/boss/dragon/EnderDragonFight.cpp',
    'sendDragonBossBarRemove': 'src/server/entity/boss/dragon/EnderDragonFight.cpp',
    'generateEndFountain': 'src/server/entity/boss/dragon/EnderDragonFight.cpp',
    'generateEndGateway': 'src/server/entity/boss/dragon/EnderDragonFight.cpp',
    'dragonHooks': 'src/server/entity/boss/dragon/EnderDragonFight.cpp',
    'spawnDragonBreathCloud': 'src/server/entity/boss/dragon/EnderDragonFight.cpp',
    'removeDragonBreathCloud': 'src/server/entity/boss/dragon/EnderDragonFight.cpp',
    'tickDragonBreathClouds': 'src/server/entity/boss/dragon/EnderDragonFight.cpp',
    'dragonMindFor': 'src/server/entity/boss/dragon/EnderDragonFight.cpp',
    'damageDragonEntity': 'src/server/entity/boss/dragon/EnderDragonFight.cpp',
    'notifyCrystalDestroyed': 'src/server/entity/boss/dragon/EnderDragonFight.cpp',
    'tickEnderDragon': 'src/server/entity/boss/dragon/EnderDragonFight.cpp',
    'tickBlazeAttack': 'src/server/entity/boss/dragon/EnderDragonFight.cpp',
    'crystalShowBottom': 'src/server/entity/boss/dragon/EnderDragonFight.cpp',
    # ---- enchantment effects ----
    'triggerThorns': 'src/server/enchantment/EnchantmentEffects.cpp',
    'applyFrostWalker': 'src/server/enchantment/EnchantmentEffects.cpp',
    # ---- loot ----
    'dropBlockLoot': 'src/server/loot/LootManager.cpp',
    'dropEntityLoot': 'src/server/loot/LootManager.cpp',
    # ---- world-edit commands ----
    'setBlockForCommand': 'src/server/command/WorldEditCommands.cpp',
    'fillBlocksForCommand': 'src/server/command/WorldEditCommands.cpp',
    # ---- villagers ----
    'assignVillagerTradeState': 'src/server/village/VillagerManager.cpp',
    'villagerTradeState': 'src/server/village/VillagerManager.cpp',
    'sendVillagerVariant': 'src/server/village/VillagerManager.cpp',
    'villagerTitle': 'src/server/village/VillagerManager.cpp',
    'villagerTypeFor': 'src/server/village/VillagerManager.cpp',
    'villagerNeedsJob': 'src/server/village/VillagerManager.cpp',
    'findJobSite': 'src/server/village/VillagerManager.cpp',
    'claimJobSite': 'src/server/village/VillagerManager.cpp',
    'setDoorOpenState': 'src/server/village/VillagerManager.cpp',
    # ---- containers (Java container/*Container) ----
    'openChest': 'src/server/container/ChestContainer.cpp',
    'handleSetChestSlot': 'src/server/container/ChestContainer.cpp',
    'savePersistedChests': 'src/server/container/ChestContainer.cpp',
    'loadPersistedChests': 'src/server/container/ChestContainer.cpp',
    'openFurnace': 'src/server/container/FurnaceContainer.cpp',
    'savePersistedFurnaces': 'src/server/container/FurnaceContainer.cpp',
    'loadPersistedFurnaces': 'src/server/container/FurnaceContainer.cpp',
    'openAnvil': 'src/server/container/AnvilContainer.cpp',
    'updateAnvilResult': 'src/server/container/AnvilContainer.cpp',
    'syncAnvil': 'src/server/container/AnvilContainer.cpp',
    'handleRenameItem': 'src/server/container/AnvilContainer.cpp',
    'countBookshelves': 'src/server/container/EnchantingTableContainer.cpp',
    'updateEnchantingOffers': 'src/server/container/EnchantingTableContainer.cpp',
    'sendEnchantingUpdate': 'src/server/container/EnchantingTableContainer.cpp',
    'openEnchanting': 'src/server/container/EnchantingTableContainer.cpp',
    'handleSetEnchantingSlot': 'src/server/container/EnchantingTableContainer.cpp',
    'handleEnchantItem': 'src/server/container/EnchantingTableContainer.cpp',
    'handleBookUpdate': 'src/server/container/EnchantingTableContainer.cpp',
    'dropEnchantingContents': 'src/server/container/EnchantingTableContainer.cpp',
    'openBrewing': 'src/server/container/BrewingStandContainer.cpp',
    'savePersistedBrewing': 'src/server/container/BrewingStandContainer.cpp',
    'loadPersistedBrewing': 'src/server/container/BrewingStandContainer.cpp',
    'openCrafting': 'src/server/container/CraftingTableContainer.cpp',
    'handleSetCraftingSlot': 'src/server/container/CraftingTableContainer.cpp',
    'handleCraftResult': 'src/server/container/CraftingTableContainer.cpp',
    'sendMerchantOffers': 'src/server/container/MerchantContainer.cpp',
    'handleMerchantTrade': 'src/server/container/MerchantContainer.cpp',
    # ---- generic container ----
    'handleCloseContainer': 'src/server/container/Container.cpp',
    'handleDropItemStack': 'src/server/container/Container.cpp',
}

anchor_re = re.compile(r'^[\w:<>,&*\s]*IntegratedServer::(~?\w+)\s*\(')

def extract(path):
    """Return (preamble, footer, lines, funcs) for a themed file.

    Anonymous-namespace helper blocks are dropped — they now live in
    IntegratedServerInternal.h.
    """
    raw = open(path).read().split('\n')
    ns_open = next(i for i, l in enumerate(raw)
                   if l.strip() == 'namespace server {')
    foot = next(i for i in range(len(raw) - 1, -1, -1)
                if raw[i].strip() == '} // namespace server')
    # ranges of `namespace { ... } // namespace` inside namespace server
    drop = []
    i = ns_open + 1
    while i < foot:
        if raw[i].strip() == 'namespace {':
            j = i + 1
            while j < foot and raw[j].strip() != '} // namespace':
                j += 1
            if j < foot:
                drop.extend(range(i, j + 1))
                i = j
        i += 1
    drop_set = set(drop)
    lines = [l for k, l in enumerate(raw) if k not in drop_set]
    ns_open = next(i for i, l in enumerate(lines)
                   if l.strip() == 'namespace server {')
    footer_idx = next(i for i in range(len(lines) - 1, -1, -1)
                      if lines[i].strip() == '} // namespace server')
    inc_idx = next(i for i, l in enumerate(lines)
                   if '#include "server/IntegratedServer.h"' in l)
    preamble = lines[:ns_open + 1]
    preamble.insert(inc_idx + 1, '#include "server/IntegratedServerInternal.h"')
    footer = lines[footer_idx:]

    funcs = []  # (name, start, end)
    prev_end = ns_open
    i = ns_open + 1
    while i < footer_idx:
        m = anchor_re.match(lines[i])
        if m:
            j = i
            while j < footer_idx and lines[j] != '}':
                j += 1
            funcs.append((m.group(1), prev_end + 1, j))
            prev_end = j
            i = j
        i += 1
    return preamble, footer, lines, funcs

buckets = {}
for path in sorted(glob.glob('src/server/IntegratedServer_*.cpp')):
    preamble, footer, lines, funcs = extract(path)
    for name, s, e in funcs:
        dest = MAP.get(name)
        if not dest:
            sys.exit(f'unmapped function {name} in {path}')
        buckets.setdefault(dest, {'preamble': preamble, 'footer': footer,
                                   'items': []})['items'].append((name, s, e, lines))

for dest, b in sorted(buckets.items()):
    os.makedirs(os.path.dirname(dest), exist_ok=True)
    out = list(b['preamble'])
    for name, s, e, lines in b['items']:
        out.extend(lines[s:e + 1])
        out.append('')
    out.extend(b['footer'])
    open(dest, 'w').write('\n'.join(out))
    print(f'{dest}: {len(b["items"])} functions')
