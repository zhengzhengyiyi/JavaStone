#!/usr/bin/env python3
"""Split IntegratedServer.cpp into themed translation units.

Member function definitions move verbatim (doc comments included) into
IntegratedServer_<Theme>.cpp files. The class declaration is unchanged —
this is pure code motion, no behavioral change.
"""
import re
import sys

SRC = 'src/server/IntegratedServer.cpp'

THEMES = {
    'IntegratedServer_Player.cpp': {
        'nextLevelExperience','addExperience','sendExperienceUpdate',
        'initPlayerAdvancements','fireAdvancements','triggerAdvancementRecipeUnlocked',
        'advancementContext','advancementContextLocked','pollAdvancementLocation',
        'tickAdvancementEnterBlock','setItemCooldown','isItemOnCooldown',
        'tickUsingItem','stopUsingItem','killPlayer','respawnPlayer',
        'tickWorldTime','sendWorldTimeUpdate','trySleepBed',
        'reduceDamageByArmor','wearArmor','damagePlayerLocked','applyDamageLocked',
        'tryUseTotemOfUndying','tickStatusEffects','sendEffectsUpdate',
        'playerEffectsSnapshot','applyPlayerEffect','clearPlayerEffect',
        'tickPlayerVitals','syncVitalsIfChanged','sendVitalsUpdate',
        'sendInventorySync','sendInventorySyncLocked','sendInventorySyncImpl',
        'armTeleportConfirm','updatePlayerPosition','setSavedPlayer','loadSavedInventory',
    },
    'IntegratedServer_Portal.cpp': {
        'tickPortalTravel','beginPortalTravel','travelThroughPortal',
        'travelEndPortal','findPortalNear','createPortal','ensureNetherSpawn',
        'safeSpawnColumnY','findSafeSpawnPosition',
    },
    'IntegratedServer_End.cpp': {
        'ensureEndDragonFight','sendDragonBossBarAdd','sendDragonBossBarProgress',
        'sendDragonBossBarRemove','generateEndFountain','generateEndGateway',
        'dragonHooks','spawnDragonBreathCloud','removeDragonBreathCloud',
        'tickDragonBreathClouds','dragonMindFor','damageDragonEntity',
        'notifyCrystalDestroyed','tickEnderDragon','tickBlazeAttack',
        'crystalShowBottom',
    },
    'IntegratedServer_Villagers.cpp': {
        'assignVillagerTradeState','villagerTradeState','sendVillagerVariant',
        'villagerTitle','villagerTypeFor','villagerNeedsJob','findJobSite',
        'claimJobSite','setDoorOpenState','sendMerchantOffers',
        'handleEntityInteract','handleMerchantTrade',
    },
    'IntegratedServer_Combat.cpp': {
        'handlePlayerAction','sendBlockUpdate','explodeAt','triggerThorns',
        'applyFrostWalker','throwEyeOfEnder','throwEnderPearl','throwPotion',
        'applyPotionSplash','setBlockForCommand','fillBlocksForCommand',
        'dropBlockLoot','dropEntityLoot',
    },
    'IntegratedServer_Interact.cpp': {
        'handleBlockInteract','handleInteractItem',
    },
    'IntegratedServer_Containers.cpp': {
        'openChest','handleSetChestSlot','openFurnace','openAnvil',
        'updateAnvilResult','syncAnvil','handleRenameItem','openBrewing',
        'handleCloseContainer','countBookshelves','updateEnchantingOffers',
        'sendEnchantingUpdate','openEnchanting','handleSetEnchantingSlot',
        'handleEnchantItem','handleBookUpdate','dropEnchantingContents',
        'openCrafting','handleSetCraftingSlot','handleCraftResult',
        'savePersistedChests','loadPersistedChests','savePersistedFurnaces',
        'loadPersistedFurnaces','savePersistedBrewing','loadPersistedBrewing',
    },
    'IntegratedServer_Persistence.cpp': {
        'savePersistedEntities','loadPersistedEntities',
        'spawnImportedChunkEntities','saveBasicData',
    },
    'IntegratedServer_World.cpp': {
        'initRedstoneEngine','tickFurnaces','tickBrewingStands',
        'tickPressurePlates','dropItemStack','handleDropItemStack',
        'dropSelectedItem','tickDroppedItems','tryPickupDroppedItem',
        'tickMobSpawners',
    },
    'IntegratedServer_Entities.cpp': {
        'advanceAnimalsToNow','animalLoop','broadcastAnimalPositions',
        'handleAnimalAttack','spawnAnimalByType',
    },
}

name_to_file = {}
for fname, names in THEMES.items():
    for n in names:
        name_to_file[n] = fname

lines = open(SRC).read().split('\n')

# ---- 1. locate namespace server { and the anonymous-namespace helpers ----
ns_open = next(i for i, l in enumerate(lines) if l.strip() == 'namespace server {')
helper_start = next(i for i, l in enumerate(lines)
                    if i > ns_open and l.strip() == 'namespace {')
helper_end = next(i for i, l in enumerate(lines)
                  if i > helper_start and l.strip() == '} // namespace')
helper_block = lines[helper_start:helper_end + 1]
# Remove helpers from the flow; they now live in IntegratedServerInternal.h.
del lines[helper_start:helper_end + 1]

# ---- 2. find function anchors + body ends ----
anchor_re = re.compile(r'^[\w:<>,&*\s]*IntegratedServer::(~?\w+)\s*\(')
anchors = []  # (name, sig_line_idx)
for i, l in enumerate(lines):
    m = anchor_re.match(l)
    if m:
        anchors.append((m.group(1), i))

# ctor/dtor have form 'IntegratedServer::IntegratedServer()' — the regex
# above captures the SECOND 'IntegratedServer' only if preceded by return
# type chars; 'IntegratedServer::IntegratedServer(' starts with 'I' which
# matches [\w] so it works: name = 'IntegratedServer'. '~IntegratedServer'
# likewise. They stay in core anyway.

funcs = []  # (name, start_idx_incl_doc, end_idx)
prev_end = ns_open  # doc text before first func attaches to it
for name, sig in anchors:
    # find body end: first line == '}'
    j = sig
    while j < len(lines) and lines[j] != '}':
        j += 1
    if j >= len(lines):
        sys.exit(f'no closing brace for {name}')
    funcs.append((name, prev_end + 1, j))
    prev_end = j

footer_idx = next(i for i in range(len(lines) - 1, -1, -1)
                  if lines[i].strip() == '} // namespace server')

# sanity: every assigned name exists
found = {f[0] for f in funcs}
missing = set(name_to_file) - found
if missing:
    sys.exit('functions not found: ' + ', '.join(sorted(missing)))

# ---- 3. emit files ----
preamble = lines[:ns_open + 1]           # includes + using + namespace server {
footer = ['} // namespace server', '']

# insert internal-helpers include after the IntegratedServer.h include
inc_idx = next(i for i, l in enumerate(preamble)
               if '#include "server/IntegratedServer.h"' in l)
preamble.insert(inc_idx + 1, '#include "server/IntegratedServerInternal.h"')

buckets = {SRC: []}  # keys are paths under src/server/
for fname in THEMES:
    buckets['src/server/' + fname] = []
for name, s, e in funcs:
    themed = name_to_file.get(name)
    fname = 'src/server/' + themed if themed else SRC
    buckets[fname].append((name, s, e))

for fname, items in buckets.items():
    if not items:
        continue
    out = list(preamble)
    for _name, s, e in items:
        out.extend(lines[s:e + 1])
        out.append('')
    out.extend(footer)
    open(fname, 'w').write('\n'.join(out))
    print(f'{fname}: {len(items)} functions')

print(f'{SRC}: {len(buckets[SRC])} functions remain')
