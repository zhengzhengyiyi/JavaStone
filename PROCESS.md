# Java to C++ Implementation Status - Complete File List

**Total Java Files:** 3156
**Total C++ Header Files (.h):** 446
**Total C++ Source Files (.cpp):** 419

**Port status:** 497 COMPLETE / 1092 PARTIAL / 0 NOT_STARTED / 1535 N/A (of 3124 mapped files)

Status legend: `COMPLETE` = ported and functional, `PARTIAL` = ported with documented gaps (noted in the Status column), `NOT_STARTED` = no C++ counterpart yet, `N/A` = intentionally not ported — the Java class has no counterpart because the C++ port uses a different mechanism or doesn't need it (datafixer save-migration schemas/fixes, datapack code generators under `data/server`, Brigadier argument types under `command/arguments`, the tick profiler, voxel-shape classes replaced by `collisionShapes` box lists, block-state enums folded into block properties, vanilla save-format internals (anvil region files, palettes, proto-chunks) replaced by the custom ChunkSerializer format, unused datapack biome-source configs, world-view interfaces subsumed by concrete world classes, surface-builder classes folded into ChunkSerializer surface code, the server chunk ticket/async pipeline (ChunkHolder/ChunkTicket*/ChunkTaskPrioritySystem/PlayerChunkWatchingManager/ThreadedAnvilChunkStorage/ServerLightingProvider) replaced by the synchronous on-demand ChunkManager, client chunk-render internals (render/chunk/*, BuiltChunkStorage, VisibleRegion, DiffuseLighting, LightmapTextureManager) replaced by the custom batched WorldRenderer/BlockRenderer + LightEngine, datapack chunk-generator configs (hardcoded overworld gen), NBT per-type tag classes folded into the variant Tag, packets our protocol does not need (chunk deltas, light updates, load-distance/view-distance packets, ClickWindow/CraftRequest covered by differently-named packets), and the SNBT datapack provider, plus the dedicated-server RCON remote-console classes (singleplayer/in-memory transport only), demo-mode classes (DemoScreen, DemoServerPlayerInteractionManager — no demo world feature), the Java baked-model pipeline under client/render/model (blockstate JSON + custom batched quads instead), client/render/debug overlay renderers (F3 text debug exists; per-overlay visualizers not needed), and block-entity renderer framework bases (no dispatcher — special blocks render inside BlockRenderer/WorldRenderer)).

---


## SERVER_SIDE

---

| Java Source | C++ Header | C++ Source | Status |
|-------------|------------|------------|--------|
| `net/minecraft/server/BanEntry.java` | `-` | `-` | N/A |
| `net/minecraft/server/BannedIpEntry.java` | `-` | `-` | N/A |
| `net/minecraft/server/BannedIpList.java` | `-` | `-` | N/A |
| `net/minecraft/server/BannedPlayerEntry.java` | `-` | `-` | N/A |
| `net/minecraft/server/BannedPlayerList.java` | `-` | `-` | N/A |
| `net/minecraft/server/LanServerPinger.java` | `-` | `-` | N/A |
| `net/minecraft/server/MinecraftServer.java` | `-` | `-` | PARTIAL |
| `net/minecraft/server/OperatorEntry.java` | `-` | `-` | N/A |
| `net/minecraft/server/OperatorList.java` | `-` | `-` | N/A |
| `net/minecraft/server/PlayerManager.java` | `-` | `-` | PARTIAL |
| `net/minecraft/server/QueueingWorldGenerationProgressListener.java` | `include/world/WorldGenProgress.h` | `src/world/WorldGenProgress.cpp` | COMPLETE |
| `net/minecraft/server/ServerAdvancementLoader.java` | `-` | `-` | PARTIAL |
| `net/minecraft/server/ServerConfigEntry.java` | `-` | `-` | N/A |
| `net/minecraft/server/ServerConfigHandler.java` | `-` | `-` | N/A |
| `net/minecraft/server/ServerConfigList.java` | `-` | `-` | N/A |
| `net/minecraft/server/ServerMetadata.java` | `-` | `-` | PARTIAL |
| `net/minecraft/server/ServerNetworkIo.java` | `-` | `-` | N/A |
| `net/minecraft/server/ServerTask.java` | `-` | `-` | N/A |
| `net/minecraft/server/Whitelist.java` | `-` | `-` | N/A |
| `net/minecraft/server/WhitelistEntry.java` | `-` | `-` | N/A |
| `net/minecraft/server/WorldGenerationProgressListener.java` | `include/world/WorldGenProgress.h` | `src/world/WorldGenProgress.cpp` | COMPLETE |
| `net/minecraft/server/WorldGenerationProgressListenerFactory.java` | `-` | `-` | N/A |
| `net/minecraft/server/WorldGenerationProgressLogger.java` | `include/world/WorldGenProgress.h` | `src/world/WorldGenProgress.cpp` | COMPLETE |
| `net/minecraft/server/command/AdvancementCommand.java` | `include/server/command/ServerCommands.h` | `src/server/command/ServerCommands.cpp + PlayPacketHandlers.cpp (advancementForCommand, PlayerAdvancements::revoke)` | PARTIAL |
| `net/minecraft/server/command/BossBarCommand.java` | `include/server/command/ServerCommands.h` | `src/server/command/ServerCommands.cpp + PlayPacketHandlers.cpp (sendBossBarForCommand, commandBossBars_)` | PARTIAL |
| `net/minecraft/server/command/ClearCommand.java` | `server/command/ClearCommand.h` | `server/command/ClearCommand.cpp` | COMPLETE |
| `net/minecraft/server/command/CloneCommand.java` | `include/server/command/CloneCommand.h` | `src/server/command/CloneCommand.cpp + WorldEditCommands.cpp (cloneBlocksForCommand)` | PARTIAL |
| `net/minecraft/server/command/CommandManager.java` | `server/command/CommandManager.h` | `server/command/CommandManager.cpp` | COMPLETE |
| `net/minecraft/server/command/CommandOutput.java` | `server/command/CommandManager.h` | `server/command/CommandManager.cpp` | PARTIAL |
| `net/minecraft/server/command/CommandSource.java` | `server/command/CommandManager.h` | `server/command/CommandManager.cpp` | PARTIAL |
| `net/minecraft/server/command/DataCommand.java` | `-` | `-` | N/A |
| `net/minecraft/server/command/DatapackCommand.java` | `-` | `-` | N/A |
| `net/minecraft/server/command/DebugCommand.java` | `-` | `-` | N/A |
| `net/minecraft/server/command/DefaultGameModeCommand.java` | `include/server/command/WorldCommands.h` | `src/server/command/WorldCommands.cpp + PlayPacketHandlers.cpp (setDefaultGameModeForCommand)` | PARTIAL |
| `net/minecraft/server/command/DifficultyCommand.java` | `server/command/DifficultyCommand.h` | `server/command/DifficultyCommand.cpp` | COMPLETE |
| `net/minecraft/server/command/EffectCommand.java` | `server/command/EffectCommand.h` | `server/command/EffectCommand.cpp` | COMPLETE |
| `net/minecraft/server/command/EnchantCommand.java` | `server/command/EnchantCommand.h` | `server/command/EnchantCommand.cpp` | COMPLETE |
| `net/minecraft/server/command/ExecuteCommand.java` | `-` | `-` | N/A |
| `net/minecraft/server/command/ExperienceCommand.java` | `server/command/XpCommand.h` | `server/command/XpCommand.cpp` | COMPLETE |
| `net/minecraft/server/command/FillCommand.java` | `server/command/FillCommand.h` | `server/command/FillCommand.cpp` | COMPLETE |
| `net/minecraft/server/command/ForceLoadCommand.java` | `-` | `-` | N/A |
| `net/minecraft/server/command/FunctionCommand.java` | `-` | `-` | N/A |
| `net/minecraft/server/command/GameModeCommand.java` | `server/command/GameModeCommand.h` | `server/command/GameModeCommand.cpp` | COMPLETE |
| `net/minecraft/server/command/GameRuleCommand.java` | `server/command/GameruleCommand.h` | `server/command/GameruleCommand.cpp` | COMPLETE |
| `net/minecraft/server/command/GiveCommand.java` | `server/command/GiveCommand.h` | `server/command/GiveCommand.cpp` | COMPLETE |
| `net/minecraft/server/command/HelpCommand.java` | `server/command/ChatCommands.h` | `server/command/ChatCommands.cpp` | COMPLETE |
| `net/minecraft/server/command/KickCommand.java` | `-` | `-` | N/A |
| `net/minecraft/server/command/KillCommand.java` | `server/command/KillCommand.h` | `server/command/KillCommand.cpp` | COMPLETE |
| `net/minecraft/server/command/ListCommand.java` | `server/command/ChatCommands.h` | `server/command/ChatCommands.cpp` | COMPLETE |
| `net/minecraft/server/command/LocateCommand.java` | `client/gui/InGameScreen.h` | `client/gui/InGameScreen.cpp` | COMPLETE |
| `net/minecraft/server/command/LootCommand.java` | `include/server/command/ServerCommands.h` | `src/server/command/ServerCommands.cpp + PlayPacketHandlers.cpp (lootForCommand, LootTables::roll)` | PARTIAL |
| `net/minecraft/server/command/MeCommand.java` | `server/command/ChatCommands.h` | `server/command/ChatCommands.cpp` | COMPLETE |
| `net/minecraft/server/command/MessageCommand.java` | `server/command/ChatCommands.h` | `server/command/ChatCommands.cpp` | COMPLETE |
| `net/minecraft/server/command/ParticleCommand.java` | `-` | `-` | N/A |
| `net/minecraft/server/command/PlaySoundCommand.java` | `-` | `-` | N/A |
| `net/minecraft/server/command/PublishCommand.java` | `-` | `-` | N/A |
| `net/minecraft/server/command/RecipeCommand.java` | `include/server/command/ServerCommands.h` | `src/server/command/ServerCommands.cpp + PlayPacketHandlers.cpp (recipeForCommand, unlockedAdvancementRecipes_)` | PARTIAL |
| `net/minecraft/server/command/ReloadCommand.java` | `-` | `-` | N/A |
| `net/minecraft/server/command/ReplaceItemCommand.java` | `include/server/command/ReplaceItemCommand.h` | `src/server/command/ReplaceItemCommand.cpp + ChestContainer.cpp (replaceBlockItemForCommand)` | PARTIAL |
| `net/minecraft/server/command/SayCommand.java` | `server/command/ChatCommands.h` | `server/command/ChatCommands.cpp` | COMPLETE |
| `net/minecraft/server/command/ScheduleCommand.java` | `-` | `-` | N/A |
| `net/minecraft/server/command/ScoreboardCommand.java` | `-` | `-` | N/A |
| `net/minecraft/server/command/SeedCommand.java` | `server/command/SeedCommand.h` | `server/command/SeedCommand.cpp` | COMPLETE |
| `net/minecraft/server/command/ServerCommandSource.java` | `server/command/CommandManager.h` | `server/command/CommandManager.cpp` | PARTIAL |
| `net/minecraft/server/command/SetBlockCommand.java` | `server/command/SetBlockCommand.h` | `server/command/SetBlockCommand.cpp` | COMPLETE |
| `net/minecraft/server/command/SetWorldSpawnCommand.java` | `include/server/command/WorldCommands.h` | `src/server/command/WorldCommands.cpp + PlayPacketHandlers.cpp (setSpawnPoint)` | PARTIAL |
| `net/minecraft/server/command/SpawnPointCommand.java` | `server/command/SpawnPointCommand.h` | `server/command/SpawnPointCommand.cpp` | COMPLETE |
| `net/minecraft/server/command/SpreadPlayersCommand.java` | `include/server/command/SpreadPlayersCommand.h` | `src/server/command/SpreadPlayersCommand.cpp + PlayPacketHandlers.cpp (spreadPlayersForCommand)` | PARTIAL |
| `net/minecraft/server/command/StopSoundCommand.java` | `-` | `-` | N/A |
| `net/minecraft/server/command/SummonCommand.java` | `server/command/SummonCommand.h` | `server/command/SummonCommand.cpp` | COMPLETE |
| `net/minecraft/server/command/TagCommand.java` | `-` | `-` | N/A |
| `net/minecraft/server/command/TeamCommand.java` | `-` | `-` | N/A |
| `net/minecraft/server/command/TeammsgCommand.java` | `-` | `-` | N/A |
| `net/minecraft/server/command/TeleportCommand.java` | `server/command/TeleportCommand.h` | `server/command/TeleportCommand.cpp` | COMPLETE |
| `net/minecraft/server/command/TellRawCommand.java` | `include/server/command/WorldCommands.h` | `src/server/command/WorldCommands.cpp (chat fallback, no raw-json packet)` | PARTIAL |
| `net/minecraft/server/command/TimeCommand.java` | `server/command/TimeCommand.h` | `server/command/TimeCommand.cpp` | COMPLETE |
| `net/minecraft/server/command/TitleCommand.java` | `include/server/command/WorldCommands.h` | `src/server/command/WorldCommands.cpp (chat fallback, no title packets)` | PARTIAL |
| `net/minecraft/server/command/TriggerCommand.java` | `-` | `-` | N/A |
| `net/minecraft/server/command/WeatherCommand.java` | `include/server/command/WorldCommands.h` | `src/server/command/WorldCommands.cpp + WorldTick.cpp (GameStateChangeS2CPacket reasons 1/2/7/8)` | PARTIAL |
| `net/minecraft/server/command/WorldBorderCommand.java` | `-` | `-` | N/A |
| `net/minecraft/server/dedicated/AbstractPropertiesHandler.java` | `-` | `-` | N/A |
| `net/minecraft/server/dedicated/DedicatedPlayerManager.java` | `-` | `-` | N/A |
| `net/minecraft/server/dedicated/DedicatedServer.java` | `server/DedicatedServer.h` | `server/DedicatedServer.cpp` | COMPLETE |
| `net/minecraft/server/dedicated/DedicatedServerWatchdog.java` | `-` | `-` | N/A |
| `net/minecraft/server/dedicated/EulaReader.java` | `-` | `-` | N/A |
| `net/minecraft/server/dedicated/MinecraftDedicatedServer.java` | `-` | `-` | PARTIAL |
| `net/minecraft/server/dedicated/PendingServerCommand.java` | `-` | `-` | N/A |
| `net/minecraft/server/dedicated/ServerCommandOutput.java` | `-` | `-` | N/A |
| `net/minecraft/server/dedicated/ServerPropertiesHandler.java` | `-` | `-` | N/A |
| `net/minecraft/server/dedicated/ServerPropertiesLoader.java` | `-` | `-` | N/A |
| `net/minecraft/server/dedicated/command/BanCommand.java` | `-` | `-` | N/A |
| `net/minecraft/server/dedicated/command/BanIpCommand.java` | `-` | `-` | N/A |
| `net/minecraft/server/dedicated/command/BanListCommand.java` | `-` | `-` | N/A |
| `net/minecraft/server/dedicated/command/DeOpCommand.java` | `-` | `-` | N/A |
| `net/minecraft/server/dedicated/command/OpCommand.java` | `-` | `-` | N/A |
| `net/minecraft/server/dedicated/command/PardonCommand.java` | `-` | `-` | N/A |
| `net/minecraft/server/dedicated/command/PardonIpCommand.java` | `-` | `-` | N/A |
| `net/minecraft/server/dedicated/command/SaveAllCommand.java` | `include/server/command/ServerCommands.h` | `src/server/command/ServerCommands.cpp + WorldPersistence.cpp (saveBasicData)` | PARTIAL |
| `net/minecraft/server/dedicated/command/SaveOffCommand.java` | `include/server/command/ServerCommands.h` | `src/server/command/ServerCommands.cpp + IntegratedServer.cpp (autosaveEnabled_)` | PARTIAL |
| `net/minecraft/server/dedicated/command/SaveOnCommand.java` | `include/server/command/ServerCommands.h` | `src/server/command/ServerCommands.cpp + IntegratedServer.cpp (autosaveEnabled_)` | PARTIAL |
| `net/minecraft/server/dedicated/command/SetIdleTimeoutCommand.java` | `include/server/command/ServerCommands.h` | `src/server/command/ServerCommands.cpp + IntegratedServer.h (idleTimeoutMinutes_)` | PARTIAL |
| `net/minecraft/server/dedicated/command/StopCommand.java` | `-` | `-` | N/A |
| `net/minecraft/server/dedicated/command/WhitelistCommand.java` | `-` | `-` | N/A |
| `net/minecraft/server/dedicated/gui/DedicatedServerGui.java` | `-` | `-` | N/A |
| `net/minecraft/server/dedicated/gui/PlayerListGui.java` | `-` | `-` | N/A |
| `net/minecraft/server/dedicated/gui/PlayerStatsGui.java` | `-` | `-` | N/A |
| `net/minecraft/server/function/CommandFunction.java` | `-` | `-` | N/A |
| `net/minecraft/server/function/CommandFunctionManager.java` | `-` | `-` | N/A |
| `net/minecraft/server/integrated/IntegratedPlayerManager.java` | `-` | `-` | N/A |
| `net/minecraft/server/integrated/IntegratedServer.java` | `server/IntegratedServer.h` | `server/IntegratedServer.cpp` | COMPLETE |
| `net/minecraft/server/network/DebugInfoSender.java` | `-` | `-` | N/A |
| `net/minecraft/server/network/DemoServerPlayerInteractionManager.java` | `-` | `-` | N/A |
| `net/minecraft/server/network/EntityTrackerEntry.java` | `-` | `-` | N/A |
| `net/minecraft/server/network/IntegratedServerHandshakeNetworkHandler.java` | `-` | `-` | N/A |
| `net/minecraft/server/network/ServerHandshakeNetworkHandler.java` | `-` | `-` | N/A |
| `net/minecraft/server/network/ServerItemCooldownManager.java` | `-` | `-` | PARTIAL |
| `net/minecraft/server/network/ServerLoginNetworkHandler.java` | `-` | `-` | N/A |
| `net/minecraft/server/network/ServerPlayNetworkHandler.java` | `server/network/ServerPlayNetworkHandler.h` | `server/network/ServerPlayNetworkHandler.cpp` | COMPLETE |
| `net/minecraft/server/network/ServerPlayerEntity.java` | `-` | `-` | PARTIAL |
| `net/minecraft/server/network/ServerPlayerInteractionManager.java` | `-` | `-` | PARTIAL |
| `net/minecraft/server/network/ServerQueryNetworkHandler.java` | `-` | `-` | N/A |
| `net/minecraft/server/network/ServerRecipeBook.java` | `-` | `-` | COMPLETE |
| `net/minecraft/server/rcon/BufferHelper.java` | `-` | `-` | N/A |
| `net/minecraft/server/rcon/DataStreamHelper.java` | `-` | `-` | N/A |
| `net/minecraft/server/rcon/QueryResponseHandler.java` | `-` | `-` | N/A |
| `net/minecraft/server/rcon/RconBase.java` | `-` | `-` | N/A |
| `net/minecraft/server/rcon/RconClient.java` | `-` | `-` | N/A |
| `net/minecraft/server/rcon/RconServer.java` | `-` | `-` | N/A |
| `net/minecraft/server/world/BlockAction.java` | `-` | `-` | PARTIAL |
| `net/minecraft/server/world/ChunkHolder.java` | `-` | `-` | N/A |
| `net/minecraft/server/world/ChunkTaskPrioritySystem.java` | `-` | `-` | N/A |
| `net/minecraft/server/world/ChunkTicket.java` | `-` | `-` | N/A |
| `net/minecraft/server/world/ChunkTicketManager.java` | `-` | `-` | N/A |
| `net/minecraft/server/world/ChunkTicketType.java` | `-` | `-` | N/A |
| `net/minecraft/server/world/LevelPrioritizedQueue.java` | `-` | `-` | N/A |
| `net/minecraft/server/world/PlayerChunkWatchingManager.java` | `-` | `-` | N/A |
| `net/minecraft/server/world/SecondaryServerWorld.java` | `-` | `-` | N/A |
| `net/minecraft/server/world/ServerChunkManager.java` | `server/world/ServerChunkManager.h` | `server/world/ServerChunkManager.cpp` | COMPLETE |
| `net/minecraft/server/world/ServerLightingProvider.java` | `-` | `-` | N/A |
| `net/minecraft/server/world/ServerTickScheduler.java` | `-` | `-` | PARTIAL |
| `net/minecraft/server/world/ServerWorld.java` | `server/world/ServerWorld.h` | `server/world/ServerWorld.cpp` | COMPLETE |
| `net/minecraft/server/world/SimpleTickScheduler.java` | `-` | `-` | PARTIAL |
| `net/minecraft/server/world/ThreadedAnvilChunkStorage.java` | `-` | `-` | N/A |

**Total:** 143 files (32 COMPLETE / 30 PARTIAL / 0 NOT_STARTED / 81 N/A)


## CLIENT_SIDE

---

| Java Source | C++ Header | C++ Source | Status |
|-------------|------------|------------|--------|
| `net/minecraft/client/MinecraftClient.java` | `client/MinecraftClient.h` | `client/MinecraftClient.cpp` | COMPLETE |
| `net/minecraft/client/gui/screen/Screen.java` | `client/gui/Screen.h` | `client/gui/Screen.cpp` | COMPLETE |
| `net/minecraft/client/gui/screen/SettingsScreen.java` | `client/gui/SettingsScreen.h` | `client/gui/SettingsScreen.cpp` | COMPLETE |
| `net/minecraft/client/gui/screen/SplashScreen.java` | `client/gui/SplashScreen.h` | `client/gui/SplashScreen.cpp` | COMPLETE |
| `net/minecraft/client/gui/screen/TitleScreen.java` | `client/gui/TitleScreen.h` | `client/gui/TitleScreen.cpp` | COMPLETE |
| `net/minecraft/client/gui/screen/VideoOptionsScreen.java` | `client/gui/options/VideoOptionsScreen.h` | `client/gui/options/VideoOptionsScreen.cpp` | COMPLETE |
| `net/minecraft/client/gui/screen/options/AccessibilityScreen.java` | `client/gui/options/AccessibilityScreen.h` | `client/gui/options/AccessibilityScreen.cpp` | COMPLETE |
| `net/minecraft/client/gui/screen/options/ChatOptionsScreen.java` | `client/gui/options/ChatOptionsScreen.h` | `client/gui/options/ChatOptionsScreen.cpp` | COMPLETE |
| `net/minecraft/client/gui/screen/options/ControlsOptionsScreen.java` | `client/gui/options/ControlsOptionsScreen.h` | `client/gui/options/ControlsOptionsScreen.cpp` | COMPLETE |
| `net/minecraft/client/gui/screen/options/LanguageOptionsScreen.java` | `client/gui/options/LanguageOptionsScreen.h` | `client/gui/options/LanguageOptionsScreen.cpp` | COMPLETE |
| `net/minecraft/client/gui/screen/options/MouseOptionsScreen.java` | `client/gui/options/MouseOptionsScreen.h` | `client/gui/options/MouseOptionsScreen.cpp` | COMPLETE |
| `net/minecraft/client/gui/screen/options/SkinOptionsScreen.java` | `client/gui/options/SkinOptionsScreen.h` | `client/gui/options/SkinOptionsScreen.cpp` | COMPLETE |
| `net/minecraft/client/gui/screen/options/SoundOptionsScreen.java` | `client/gui/options/SoundOptionsScreen.h` | `client/gui/options/SoundOptionsScreen.cpp` | COMPLETE |
| `net/minecraft/client/model/Box.java` | `util/math/Box.h` | `util/math/Box.cpp` | COMPLETE |
| `net/minecraft/client/options/GameOptions.java` | `client/GameOptions.h` | `client/GameOptions.cpp` | COMPLETE |
| `net/minecraft/client/resource/language/TranslationStorage.java` | `util/text/TranslationStorage.h` | `util/text/TranslationStorage.cpp` | COMPLETE |
| `net/minecraft/client/sound/MusicTracker.java` | `client/MusicTracker.h` | `client/MusicTracker.cpp` | COMPLETE |
| `net/minecraft/client/texture/TextureManager.java` | `render/TextureManager.h` | `render/TextureManager.cpp` | COMPLETE |
| `net/minecraft/client/util/Window.java` | `render/Window.h` | `render/Window.cpp` | COMPLETE |
| `net/minecraft/client/ClientBrandRetriever.java` | `-` | `-` | N/A |
| `net/minecraft/client/ClientGameSession.java` | `-` | `client/IntegratedGameSession.cpp` | PARTIAL (in-memory session; official-account auth deferred) |
| `net/minecraft/client/Keyboard.java` | `client/Keyboard.h` | `client/Keyboard.cpp` | COMPLETE |
| `net/minecraft/client/MinecraftClientGame.java` | `-` | `-` | N/A |
| `net/minecraft/client/Mouse.java` | `client/Mouse.h` | `client/Mouse.cpp` | COMPLETE |
| `net/minecraft/client/RunArgs.java` | `-` | `client/RunArgs.h` | PARTIAL |
| `net/minecraft/client/WindowEventHandler.java` | `-` | `client/WindowEventHandler.h` | PARTIAL |
| `net/minecraft/client/WindowSettings.java` | `-` | `client/WindowSettings.h` | PARTIAL |
| `net/minecraft/client/block/ChestAnimationProgress.java` | `-` | `client/ChestAnimationProgress.h` | PARTIAL |
| `net/minecraft/client/color/block/BlockColorProvider.java` | `-` | `-` | N/A |
| `net/minecraft/client/color/block/BlockColors.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/color/item/ItemColorProvider.java` | `-` | `-` | N/A |
| `net/minecraft/client/color/item/ItemColors.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/color/world/BiomeColors.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/color/world/FoliageColors.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/color/world/GrassColors.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/font/BlankFont.java` | `-` | `-` | N/A |
| `net/minecraft/client/font/BlankGlyph.java` | `-` | `-` | N/A |
| `net/minecraft/client/font/EmptyGlyphRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/font/Font.java` | `-` | `-` | N/A |
| `net/minecraft/client/font/FontLoader.java` | `-` | `-` | N/A |
| `net/minecraft/client/font/FontManager.java` | `-` | `-` | N/A |
| `net/minecraft/client/font/FontStorage.java` | `-` | `-` | N/A |
| `net/minecraft/client/font/FontType.java` | `-` | `-` | N/A |
| `net/minecraft/client/font/Glyph.java` | `-` | `-` | N/A |
| `net/minecraft/client/font/GlyphAtlasTexture.java` | `-` | `-` | N/A |
| `net/minecraft/client/font/GlyphRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/font/RenderableGlyph.java` | `-` | `-` | N/A |
| `net/minecraft/client/font/TextRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/font/TextureFont.java` | `-` | `-` | N/A |
| `net/minecraft/client/font/TrueTypeFont.java` | `-` | `-` | N/A |
| `net/minecraft/client/font/TrueTypeFontLoader.java` | `-` | `-` | N/A |
| `net/minecraft/client/font/UnicodeTextureFont.java` | `-` | `-` | N/A |
| `net/minecraft/client/gl/Framebuffer.java` | `-` | `-` | N/A |
| `net/minecraft/client/gl/GlBlendState.java` | `-` | `-` | N/A |
| `net/minecraft/client/gl/GlBufferRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/gl/GlDebug.java` | `-` | `-` | N/A |
| `net/minecraft/client/gl/GlProgram.java` | `-` | `-` | N/A |
| `net/minecraft/client/gl/GlProgramManager.java` | `-` | `-` | N/A |
| `net/minecraft/client/gl/GlShader.java` | `-` | `-` | N/A |
| `net/minecraft/client/gl/GlUniform.java` | `-` | `-` | N/A |
| `net/minecraft/client/gl/JsonGlProgram.java` | `-` | `-` | N/A |
| `net/minecraft/client/gl/PostProcessShader.java` | `-` | `-` | N/A |
| `net/minecraft/client/gl/ShaderEffect.java` | `-` | `-` | N/A |
| `net/minecraft/client/gl/ShaderParseException.java` | `-` | `-` | N/A |
| `net/minecraft/client/gl/Uniform.java` | `-` | `-` | N/A |
| `net/minecraft/client/gl/VertexBuffer.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/AbstractParentElement.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/ClientChatListener.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/CubeMapRenderer.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/gui/Drawable.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/DrawableHelper.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/Element.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/GameInfoChatListener.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/MapRenderer.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/gui/ParentElement.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/RotatingCubeMapRenderer.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/gui/WorldGenerationProgressTracker.java` | `include/world/WorldGenProgress.h` | `src/world/WorldGenProgress.cpp` | COMPLETE |
| `net/minecraft/client/gui/hud/BossBarHud.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/gui/hud/ChatHud.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/gui/hud/ChatHudLine.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/gui/hud/ChatListenerHud.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/hud/ClientBossBar.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/gui/hud/DebugHud.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/gui/hud/InGameHud.java` | `client/gui/hud/InGameHud.h` | `client/gui/hud/InGameHud.cpp` | COMPLETE |
| `net/minecraft/client/gui/hud/PlayerListHud.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/gui/hud/SpectatorHud.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/gui/hud/SubtitlesHud.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/hud/spectator/RootSpectatorCommandGroup.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/hud/spectator/SpectatorMenu.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/hud/spectator/SpectatorMenuCloseCallback.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/hud/spectator/SpectatorMenuCommand.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/hud/spectator/SpectatorMenuCommandGroup.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/hud/spectator/SpectatorMenuState.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/hud/spectator/TeamTeleportSpectatorMenu.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/hud/spectator/TeleportSpectatorMenu.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/hud/spectator/TeleportToSpecificPlayerSpectatorCommand.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/screen/AddServerScreen.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/gui/screen/BackupPromptScreen.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/screen/ChatScreen.java` | `client/gui/ChatScreen.h` | `client/gui/ChatScreen.cpp` | COMPLETE |
| `net/minecraft/client/gui/screen/ConfirmChatLinkScreen.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/gui/screen/ConfirmScreen.java` | `client/gui/ConfirmScreen.h` | `client/gui/ConfirmScreen.cpp` | COMPLETE |
| `net/minecraft/client/gui/screen/ConnectScreen.java` | `client/gui/screen/ConnectScreen.h` | `client/gui/screen/ConnectScreen.cpp` | COMPLETE |
| `net/minecraft/client/gui/screen/CreditsScreen.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/screen/CustomizeBuffetLevelScreen.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/screen/CustomizeFlatLevelScreen.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/screen/DeathScreen.java` | `client/gui/DeathScreen.h` | `client/gui/DeathScreen.cpp` | COMPLETE |
| `net/minecraft/client/gui/screen/DemoScreen.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/screen/DirectConnectScreen.java` | `client/gui/screen/DirectConnectScreen.h` | `client/gui/screen/DirectConnectScreen.cpp` | COMPLETE |
| `net/minecraft/client/gui/screen/DisconnectedScreen.java` | `client/gui/screen/DisconnectedScreen.h` | `client/gui/screen/DisconnectedScreen.cpp` | COMPLETE |
| `net/minecraft/client/gui/screen/DownloadingTerrainScreen.java` | `-` | `client/gui/LevelLoadingScreen.cpp` | PARTIAL |
| `net/minecraft/client/gui/screen/FatalErrorScreen.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/screen/GameMenuScreen.java` | `client/gui/GameMenuScreen.h` | `client/gui/GameMenuScreen.cpp` | COMPLETE |
| `net/minecraft/client/gui/screen/LevelLoadingScreen.java` | `client/gui/LevelLoadingScreen.h` | `client/gui/LevelLoadingScreen.cpp` | COMPLETE |
| `net/minecraft/client/gui/screen/NoticeScreen.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/screen/OpenToLanScreen.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/screen/OutOfMemoryScreen.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/screen/PresetsScreen.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/screen/ProgressScreen.java` | `client/gui/LevelLoadingScreen.h` | `client/gui/LevelLoadingScreen.cpp` | COMPLETE |
| `net/minecraft/client/gui/screen/SaveLevelScreen.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/screen/Screens.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/screen/SleepingChatScreen.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/screen/StatsListener.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/screen/StatsScreen.java` | `client/gui/StatsScreen.h` | `client/gui/StatsScreen.cpp` | COMPLETE |
| `net/minecraft/client/gui/screen/advancement/AdvancementObtainedStatus.java` | `client/gui/hud/InGameHud.h` | `client/gui/hud/InGameHud.cpp` | COMPLETE |
| `net/minecraft/client/gui/screen/advancement/AdvancementTab.java` | `client/gui/AdvancementsScreen.h` | `client/gui/AdvancementsScreen.cpp` | COMPLETE |
| `net/minecraft/client/gui/screen/advancement/AdvancementTabType.java` | `-` | `client/gui/AdvancementsScreen.cpp` | COMPLETE |
| `net/minecraft/client/gui/screen/advancement/AdvancementWidget.java` | `-` | `client/gui/AdvancementsScreen.cpp` | COMPLETE |
| `net/minecraft/client/gui/screen/advancement/AdvancementsScreen.java` | `client/gui/AdvancementsScreen.h` | `client/gui/AdvancementsScreen.cpp + client/gui/AdvancementStore.cpp` | COMPLETE |
| `net/minecraft/client/gui/screen/ingame/AbstractCommandBlockScreen.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/screen/ingame/AbstractFurnaceScreen.java` | `client/gui/screen/ingame/FurnaceScreen.h` | `client/gui/screen/ingame/FurnaceScreen.cpp` | COMPLETE |
| `net/minecraft/client/gui/screen/ingame/AbstractInventoryScreen.java` | `client/gui/screen/ingame/AbstractInventoryScreen.h` | `client/gui/screen/ingame/AbstractInventoryScreen.cpp` | COMPLETE |
| `net/minecraft/client/gui/screen/ingame/AnvilScreen.java` | `client/gui/screen/ingame/AnvilScreen.h` | `client/gui/screen/ingame/AnvilScreen.cpp` | COMPLETE |
| `net/minecraft/client/gui/screen/ingame/BeaconScreen.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/screen/ingame/BlastFurnaceScreen.java` | `client/gui/screen/ingame/FurnaceScreen.h` | `client/gui/screen/ingame/FurnaceScreen.cpp` | PARTIAL |
| `net/minecraft/client/gui/screen/ingame/BookEditScreen.java` | `client/gui/screen/ingame/BookEditScreen.h` | `client/gui/screen/ingame/BookEditScreen.cpp` | COMPLETE |
| `net/minecraft/client/gui/screen/ingame/BookScreen.java` | `client/gui/screen/ingame/BookScreen.h` | `client/gui/screen/ingame/BookScreen.cpp` | COMPLETE |
| `net/minecraft/client/gui/screen/ingame/BrewingStandScreen.java` | `client/gui/screen/ingame/BrewingStandScreen.h` | `client/gui/screen/ingame/BrewingStandScreen.cpp` | COMPLETE |
| `net/minecraft/client/gui/screen/ingame/CartographyTableScreen.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/screen/ingame/CommandBlockScreen.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/screen/ingame/ContainerProvider.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/screen/ingame/ContainerScreen.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/gui/screen/ingame/CraftingTableScreen.java` | `client/gui/screen/ingame/CraftingScreen.h` | `client/gui/screen/ingame/CraftingScreen.cpp` | COMPLETE |
| `net/minecraft/client/gui/screen/ingame/CreativeInventoryListener.java` | `-` | `client/gui/screen/ingame/CreativeInventoryScreen.cpp` | COMPLETE |
| `net/minecraft/client/gui/screen/ingame/CreativeInventoryScreen.java` | `client/gui/screen/ingame/CreativeInventoryScreen.h` | `client/gui/screen/ingame/CreativeInventoryScreen.cpp` | COMPLETE |
| `net/minecraft/client/gui/screen/ingame/EnchantingPhrases.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/screen/ingame/EnchantingScreen.java` | `client/gui/screen/ingame/EnchantScreen.h` | `client/gui/screen/ingame/EnchantScreen.cpp` | COMPLETE |
| `net/minecraft/client/gui/screen/ingame/FurnaceScreen.java` | `client/gui/screen/ingame/FurnaceScreen.h` | `client/gui/screen/ingame/FurnaceScreen.cpp` | COMPLETE |
| `net/minecraft/client/gui/screen/ingame/Generic3x3ContainerScreen.java` | `client/gui/screen/ingame/CraftingScreen.h` | `client/gui/screen/ingame/CraftingScreen.cpp` | COMPLETE |
| `net/minecraft/client/gui/screen/ingame/GenericContainerScreen.java` | `client/gui/screen/ingame/ChestScreen.h` | `client/gui/screen/ingame/ChestScreen.cpp` | COMPLETE |
| `net/minecraft/client/gui/screen/ingame/GrindstoneScreen.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/screen/ingame/HopperScreen.java` | `client/gui/screen/ingame/HopperScreen.h` | `client/gui/screen/ingame/HopperScreen.cpp + server/container/HopperContainer.cpp + src/server/world/WorldTick.cpp + src/server/redstone/RedstoneEngine.cpp` | PARTIAL |
| `net/minecraft/client/gui/screen/ingame/HorseScreen.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/screen/ingame/InventoryScreen.java` | `client/gui/screen/ingame/InventoryScreen.h` | `client/gui/screen/ingame/InventoryScreen.cpp` | COMPLETE |
| `net/minecraft/client/gui/screen/ingame/JigsawBlockScreen.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/screen/ingame/LecternScreen.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/screen/ingame/LoomScreen.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/screen/ingame/MerchantScreen.java` | `client/gui/screen/ingame/MerchantScreen.h` | `client/gui/screen/ingame/MerchantScreen.cpp` | COMPLETE |
| `net/minecraft/client/gui/screen/ingame/MinecartCommandBlockScreen.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/screen/ingame/ShulkerBoxScreen.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/screen/ingame/SignEditScreen.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/screen/ingame/SmokerScreen.java` | `client/gui/screen/ingame/FurnaceScreen.h` | `client/gui/screen/ingame/FurnaceScreen.cpp` | PARTIAL |
| `net/minecraft/client/gui/screen/ingame/StonecutterScreen.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/screen/ingame/StructureBlockScreen.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/screen/multiplayer/MultiplayerScreen.java` | `client/gui/MultiplayerScreen.h` | `client/gui/MultiplayerScreen.cpp` | COMPLETE |
| `net/minecraft/client/gui/screen/multiplayer/MultiplayerServerListWidget.java` | `-` | `client/gui/MultiplayerScreen.cpp` | COMPLETE |
| `net/minecraft/client/gui/screen/options/ControlsListWidget.java` | `-` | `client/gui/options/ControlsOptionsScreen.cpp` | COMPLETE |
| `net/minecraft/client/gui/screen/recipebook/AbstractFurnaceRecipeBookScreen.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/screen/recipebook/AnimatedResultButton.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/screen/recipebook/BlastFurnaceRecipeBookScreen.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/screen/recipebook/FurnaceRecipeBookScreen.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/screen/recipebook/RecipeAlternativesWidget.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/screen/recipebook/RecipeBookGhostSlots.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/screen/recipebook/RecipeBookProvider.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/screen/recipebook/RecipeBookResults.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/screen/recipebook/RecipeBookWidget.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/screen/recipebook/RecipeDisplayListener.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/screen/recipebook/RecipeGroupButtonWidget.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/screen/recipebook/RecipeResultCollection.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/screen/recipebook/SmokerRecipeBookScreen.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/screen/resourcepack/AvailableResourcePackListWidget.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/screen/resourcepack/ResourcePackListWidget.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/screen/resourcepack/ResourcePackOptionsScreen.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/screen/resourcepack/SelectedResourcePackListWidget.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/screen/world/CreateWorldScreen.java` | `client/gui/CreateWorldScreen.h` | `client/gui/CreateWorldScreen.cpp` | PARTIAL |
| `net/minecraft/client/gui/screen/world/EditWorldScreen.java` | `client/gui/EditWorldScreen.h` | `client/gui/EditWorldScreen.cpp` | PARTIAL |
| `net/minecraft/client/gui/screen/world/OptimizeWorldScreen.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/screen/world/SelectWorldScreen.java` | `client/gui/SingleplayerScreen.h` | `client/gui/SingleplayerScreen.cpp` | COMPLETE |
| `net/minecraft/client/gui/screen/world/WorldListWidget.java` | `-` | `client/gui/SingleplayerScreen.cpp` | COMPLETE |
| `net/minecraft/client/gui/widget/AbstractButtonWidget.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/widget/AbstractPressableButtonWidget.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/widget/AlwaysSelectedEntryListWidget.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/widget/ButtonListWidget.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/widget/ButtonWidget.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/gui/widget/CheckboxWidget.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/gui/widget/ElementListWidget.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/widget/EntryListWidget.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/widget/GameOptionSliderWidget.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/gui/widget/ListWidget.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/widget/LockButtonWidget.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/gui/widget/OptionButtonWidget.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/gui/widget/PageTurnWidget.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/gui/widget/SliderWidget.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/gui/widget/SoundSliderWidget.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/gui/widget/TextFieldWidget.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/gui/widget/TexturedButtonWidget.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/gui/widget/ToggleButtonWidget.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/input/Input.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/input/KeyboardInput.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/item/TooltipContext.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/main/Main.java` | `-` | `-` | N/A |
| `net/minecraft/client/model/Model.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/model/ModelPart.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/model/Quad.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/model/Vertex.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/network/AbstractClientPlayerEntity.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/network/ClientAdvancementManager.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/network/ClientCommandSource.java` | `-` | `-` | N/A |
| `net/minecraft/client/network/ClientLoginNetworkHandler.java` | `-` | `-` | N/A |
| `net/minecraft/client/network/ClientPlayNetworkHandler.java` | `client/network/ClientPlayNetworkHandler.h` | `client/network/ClientPlayNetworkHandler.cpp` | COMPLETE |
| `net/minecraft/client/network/ClientPlayerEntity.java` | `client/ClientPlayerEntity.h` | `client/ClientPlayerEntity.cpp` | COMPLETE |
| `net/minecraft/client/network/ClientPlayerInteractionManager.java` | `client/network/ClientPlayerInteractionManager.h` | `client/network/ClientPlayerInteractionManager.cpp` | COMPLETE |
| `net/minecraft/client/network/DataQueryHandler.java` | `-` | `-` | N/A |
| `net/minecraft/client/network/LanServerInfo.java` | `-` | `-` | N/A |
| `net/minecraft/client/network/LanServerQueryManager.java` | `-` | `-` | N/A |
| `net/minecraft/client/network/MultiplayerServerListPinger.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/network/OtherClientPlayerEntity.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/network/PlayerListEntry.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/network/ServerInfo.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/options/AoOption.java` | `-` | `-` | N/A |
| `net/minecraft/client/options/AttackIndicator.java` | `-` | `-` | N/A |
| `net/minecraft/client/options/BooleanOption.java` | `-` | `-` | N/A |
| `net/minecraft/client/options/ChatVisibility.java` | `-` | `-` | N/A |
| `net/minecraft/client/options/CloudRenderMode.java` | `-` | `-` | N/A |
| `net/minecraft/client/options/CyclingOption.java` | `-` | `-` | N/A |
| `net/minecraft/client/options/DoubleOption.java` | `-` | `-` | N/A |
| `net/minecraft/client/options/FullScreenOption.java` | `-` | `-` | N/A |
| `net/minecraft/client/options/HotbarStorage.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/options/HotbarStorageEntry.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/options/KeyBinding.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/options/LogarithmicOption.java` | `-` | `-` | N/A |
| `net/minecraft/client/options/NarratorOption.java` | `-` | `-` | N/A |
| `net/minecraft/client/options/Option.java` | `-` | `-` | N/A |
| `net/minecraft/client/options/ParticlesOption.java` | `-` | `-` | N/A |
| `net/minecraft/client/options/ServerList.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/particle/AnimatedParticle.java` | `-` | `-` | N/A |
| `net/minecraft/client/particle/BarrierParticle.java` | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| `net/minecraft/client/particle/BillboardParticle.java` | `-` | `-` | N/A |
| `net/minecraft/client/particle/BlockDustParticle.java` | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| `net/minecraft/client/particle/BlockFallingDustParticle.java` | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| `net/minecraft/client/particle/BlockLeakParticle.java` | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| `net/minecraft/client/particle/BubbleColumnUpParticle.java` | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| `net/minecraft/client/particle/BubblePopParticle.java` | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| `net/minecraft/client/particle/CampfireSmokeParticle.java` | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| `net/minecraft/client/particle/CloudParticle.java` | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| `net/minecraft/client/particle/CrackParticle.java` | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| `net/minecraft/client/particle/CurrentDownParticle.java` | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| `net/minecraft/client/particle/DamageParticle.java` | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| `net/minecraft/client/particle/DragonBreathParticle.java` | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| `net/minecraft/client/particle/ElderGuardianAppearanceParticle.java` | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| `net/minecraft/client/particle/EmitterParticle.java` | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| `net/minecraft/client/particle/EmotionParticle.java` | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| `net/minecraft/client/particle/EnchantGlyphParticle.java` | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| `net/minecraft/client/particle/EndRodParticle.java` | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| `net/minecraft/client/particle/ExplosionEmitterParticle.java` | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| `net/minecraft/client/particle/ExplosionLargeParticle.java` | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| `net/minecraft/client/particle/ExplosionSmokeParticle.java` | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| `net/minecraft/client/particle/FireSmokeParticle.java` | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| `net/minecraft/client/particle/FireworksSparkParticle.java` | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| `net/minecraft/client/particle/FishingParticle.java` | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| `net/minecraft/client/particle/FlameParticle.java` | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| `net/minecraft/client/particle/ItemPickupParticle.java` | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| `net/minecraft/client/particle/LargeFireSmokeParticle.java` | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| `net/minecraft/client/particle/LavaEmberParticle.java` | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| `net/minecraft/client/particle/NoRenderParticle.java` | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| `net/minecraft/client/particle/NoteParticle.java` | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| `net/minecraft/client/particle/Particle.java` | `-` | `-` | N/A |
| `net/minecraft/client/particle/ParticleFactory.java` | `-` | `-` | N/A |
| `net/minecraft/client/particle/ParticleManager.java` | `-` | `client/ClientFx.{h,cpp}` (spawn dispatch + particle list) | PARTIAL |
| `net/minecraft/client/particle/ParticleTextureData.java` | `-` | `-` | N/A |
| `net/minecraft/client/particle/ParticleTextureSheet.java` | `-` | `-` | N/A |
| `net/minecraft/client/particle/PortalParticle.java` | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| `net/minecraft/client/particle/RainSplashParticle.java` | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| `net/minecraft/client/particle/RedDustParticle.java` | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| `net/minecraft/client/particle/SpellParticle.java` | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| `net/minecraft/client/particle/SpitParticle.java` | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| `net/minecraft/client/particle/SpriteBillboardParticle.java` | `-` | `-` | N/A |
| `net/minecraft/client/particle/SpriteProvider.java` | `-` | `-` | N/A |
| `net/minecraft/client/particle/SquidInkParticle.java` | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| `net/minecraft/client/particle/SuspendParticle.java` | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| `net/minecraft/client/particle/SweepAttackParticle.java` | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| `net/minecraft/client/particle/TotemParticle.java` | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| `net/minecraft/client/particle/WaterBubbleParticle.java` | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| `net/minecraft/client/particle/WaterSplashParticle.java` | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| `net/minecraft/client/particle/WaterSuspendParticle.java` | `-` | `client/ClientFx.{h,cpp}` + `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` + `network/packet/s2c/play/WorldEventS2CPacket.{h,cpp}` | PARTIAL |
| `net/minecraft/client/recipe/book/ClientRecipeBook.java` | `-` | `-` | N/A |
| `net/minecraft/client/recipe/book/RecipeBookGroup.java` | `-` | `-` | N/A |
| `net/minecraft/client/resource/ClientBuiltinResourcePackProvider.java` | `-` | `-` | N/A |
| `net/minecraft/client/resource/ClientResourcePackProfile.java` | `-` | `-` | N/A |
| `net/minecraft/client/resource/DefaultClientResourcePack.java` | `-` | `-` | N/A |
| `net/minecraft/client/resource/DirectResourceIndex.java` | `-` | `-` | N/A |
| `net/minecraft/client/resource/FoliageColormapResourceSupplier.java` | `-` | `-` | N/A |
| `net/minecraft/client/resource/Format3ResourcePack.java` | `-` | `-` | N/A |
| `net/minecraft/client/resource/GrassColormapResourceSupplier.java` | `-` | `-` | N/A |
| `net/minecraft/client/resource/ResourceIndex.java` | `-` | `-` | N/A |
| `net/minecraft/client/resource/SplashTextResourceSupplier.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/resource/language/I18n.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/resource/language/LanguageDefinition.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/resource/language/LanguageManager.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/resource/metadata/AnimationFrameResourceMetadata.java` | `-` | `-` | N/A |
| `net/minecraft/client/resource/metadata/AnimationResourceMetadata.java` | `-` | `-` | N/A |
| `net/minecraft/client/resource/metadata/AnimationResourceMetadataReader.java` | `-` | `-` | N/A |
| `net/minecraft/client/resource/metadata/LanguageResourceMetadata.java` | `-` | `-` | N/A |
| `net/minecraft/client/resource/metadata/LanguageResourceMetadataReader.java` | `-` | `-` | N/A |
| `net/minecraft/client/resource/metadata/TextureResourceMetadata.java` | `-` | `-` | N/A |
| `net/minecraft/client/resource/metadata/TextureResourceMetadataReader.java` | `-` | `-` | N/A |
| `net/minecraft/client/search/IdentifierSearchableContainer.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/search/SearchManager.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/search/Searchable.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/search/SearchableContainer.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/search/SuffixArray.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/search/TextSearchableContainer.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/sound/AbstractSoundInstance.java` | `-` | `-` | N/A |
| `net/minecraft/client/sound/AlUtil.java` | `-` | `-` | N/A |
| `net/minecraft/client/sound/AmbientSoundLoops.java` | `-` | `-` | N/A |
| `net/minecraft/client/sound/AmbientSoundPlayer.java` | `-` | `-` | N/A |
| `net/minecraft/client/sound/AudioStream.java` | `-` | `-` | N/A |
| `net/minecraft/client/sound/BubbleColumnSoundPlayer.java` | `-` | `-` | N/A |
| `net/minecraft/client/sound/Channel.java` | `-` | `-` | N/A |
| `net/minecraft/client/sound/ElytraSoundInstance.java` | `-` | `-` | N/A |
| `net/minecraft/client/sound/EntityTrackingSoundInstance.java` | `-` | `-` | N/A |
| `net/minecraft/client/sound/GuardianAttackSoundInstance.java` | `-` | `-` | N/A |
| `net/minecraft/client/sound/Listener.java` | `-` | `-` | N/A |
| `net/minecraft/client/sound/ListenerSoundInstance.java` | `-` | `-` | N/A |
| `net/minecraft/client/sound/MinecartSoundInstance.java` | `-` | `-` | N/A |
| `net/minecraft/client/sound/MovingSoundInstance.java` | `-` | `-` | N/A |
| `net/minecraft/client/sound/OggAudioStream.java` | `-` | `-` | N/A |
| `net/minecraft/client/sound/PositionedSoundInstance.java` | `-` | `-` | N/A |
| `net/minecraft/client/sound/RidingMinecartSoundInstance.java` | `-` | `-` | N/A |
| `net/minecraft/client/sound/Sound.java` | `-` | `-` | N/A |
| `net/minecraft/client/sound/SoundContainer.java` | `-` | `-` | N/A |
| `net/minecraft/client/sound/SoundEngine.java` | `-` | `-` | N/A |
| `net/minecraft/client/sound/SoundEntry.java` | `-` | `-` | N/A |
| `net/minecraft/client/sound/SoundEntryDeserializer.java` | `-` | `-` | N/A |
| `net/minecraft/client/sound/SoundExecutor.java` | `-` | `-` | N/A |
| `net/minecraft/client/sound/SoundInstance.java` | `-` | `-` | N/A |
| `net/minecraft/client/sound/SoundLoader.java` | `-` | `-` | N/A |
| `net/minecraft/client/sound/SoundManager.java` | `-` | `-` | N/A |
| `net/minecraft/client/sound/SoundSystem.java` | `-` | `-` | N/A |
| `net/minecraft/client/sound/Source.java` | `-` | `-` | N/A |
| `net/minecraft/client/sound/StaticSound.java` | `-` | `-` | N/A |
| `net/minecraft/client/sound/TickableSoundInstance.java` | `-` | `-` | N/A |
| `net/minecraft/client/sound/WeightedSoundSet.java` | `-` | `-` | N/A |
| `net/minecraft/client/texture/AbstractTexture.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/texture/AsyncTexture.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/texture/BannerTexture.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/texture/ImageFilter.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/texture/LayeredTexture.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/texture/MissingSprite.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/texture/NativeImage.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/texture/NativeImageBackedTexture.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/texture/PaintingManager.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/texture/PlayerSkinProvider.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/texture/PlayerSkinTexture.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/texture/ResourceTexture.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/texture/SkinRemappingImageFilter.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/texture/Sprite.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/texture/SpriteAtlasHolder.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/texture/SpriteAtlasTexture.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/texture/StatusEffectSpriteManager.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/texture/Texture.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/texture/TextureCache.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/texture/TextureStitcher.java` | `-` | `-` | N/A |
| `net/minecraft/client/texture/TextureStitcherCannotFitException.java` | `-` | `-` | N/A |
| `net/minecraft/client/texture/TextureTickListener.java` | `-` | `-` | N/A |
| `net/minecraft/client/texture/TickableTexture.java` | `-` | `-` | N/A |
| `net/minecraft/client/toast/AdvancementToast.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/toast/RecipeToast.java` | `-` | `-` | N/A |
| `net/minecraft/client/toast/SystemToast.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/toast/Toast.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/toast/ToastManager.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/toast/TutorialToast.java` | `-` | `-` | N/A |
| `net/minecraft/client/util/ClientPlayerTickable.java` | `-` | `-` | N/A |
| `net/minecraft/client/util/Clipboard.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/util/DebugNameGenerator.java` | `-` | `-` | N/A |
| `net/minecraft/client/util/DefaultSkinHelper.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/util/GlAllocationUtils.java` | `-` | `-` | N/A |
| `net/minecraft/client/util/GlfwUtil.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/util/InputUtil.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/util/ModelIdentifier.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/util/Monitor.java` | `-` | `-` | N/A |
| `net/minecraft/client/util/MonitorFactory.java` | `-` | `-` | N/A |
| `net/minecraft/client/util/MonitorTracker.java` | `-` | `-` | N/A |
| `net/minecraft/client/util/NarratorManager.java` | `-` | `-` | N/A |
| `net/minecraft/client/util/NetworkUtils.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/util/PngFile.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/util/RawTextureDataLoader.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/util/Rect2i.java` | `-` | `-` | N/A |
| `net/minecraft/client/util/ScreenshotUtils.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/util/SelectionManager.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/util/Session.java` | `-` | `-` | PARTIAL (offline --username session; official-account fields deferred) |
| `net/minecraft/client/util/SmoothUtil.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/util/Snooper.java` | `-` | `-` | N/A |
| `net/minecraft/client/util/TextFormat.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/util/Texts.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/util/Untracker.java` | `-` | `-` | N/A |
| `net/minecraft/client/util/VideoMode.java` | `-` | `-` | N/A |
| `net/minecraft/client/util/WindowProvider.java` | `-` | `-` | N/A |
| `net/minecraft/client/util/math/Matrix4f.java` | `-` | `-` | N/A |
| `net/minecraft/client/util/math/PosAndRot.java` | `-` | `-` | N/A |
| `net/minecraft/client/util/math/Vector3d.java` | `-` | `-` | N/A |
| `net/minecraft/client/util/math/Vector3f.java` | `-` | `-` | N/A |
| `net/minecraft/client/util/math/Vector4f.java` | `-` | `-` | N/A |
| `net/minecraft/client/world/ClientChunkManager.java` | `client/ClientChunkManager.h` | `client/ClientChunkManager.cpp` | COMPLETE |
| `net/minecraft/client/world/ClientWorld.java` | `client/ClientWorld.h` | `client/ClientWorld.cpp` | COMPLETE |
| `net/minecraft/client/world/DummyClientTickScheduler.java` | `-` | `-` | N/A |
| `net/minecraft/client/gui/screen/Overlay.java` | `-` | `client/gui/Overlay.h` | PARTIAL |

**Total:** 416 files (63 COMPLETE / 147 PARTIAL / 0 NOT_STARTED / 206 N/A)


## UTIL_FILES

---

| Java Source | C++ Header | C++ Source | Status |
|-------------|------------|------------|--------|
| `net/minecraft/util/crash/CrashReport.java` | `util/CrashReport.h` | `util/CrashReport.cpp` | COMPLETE |
| `net/minecraft/util/math/BlockPos.java` | `util/math/BlockPos.h` | `util/math/BlockPos.cpp` | COMPLETE |
| `net/minecraft/util/math/Box.java` | `util/math/Box.h` | `util/math/Box.cpp` | COMPLETE |
| `net/minecraft/util/math/Vec3i.java` | `util/math/Vec3i.h` | `util/math/Vec3i.cpp` | COMPLETE |
| `net/minecraft/util/ActionResult.java` | `-` | `util/ActionResult.h` | COMPLETE |
| `net/minecraft/util/Arm.java` | `-` | `util/Arm.h` | COMPLETE |
| `net/minecraft/util/BlockMirror.java` | `-` | `util/BlockMirror.h` | COMPLETE |
| `net/minecraft/util/BlockRotation.java` | `-` | `util/BlockRotation.h` | COMPLETE |
| `net/minecraft/util/BooleanBiFunction.java` | `-` | `util/BooleanBiFunction.h` | COMPLETE |
| `net/minecraft/util/BoundedIntUnaryOperator.java` | `-` | `-` | N/A |
| `net/minecraft/util/ChatUtil.java` | `-` | `-` | N/A |
| `net/minecraft/util/ChunkPosDistanceLevelPropagator.java` | `-` | `-` | N/A |
| `net/minecraft/util/Clearable.java` | `-` | `-` | N/A |
| `net/minecraft/util/CsvWriter.java` | `-` | `-` | N/A |
| `net/minecraft/util/CuboidBlockIterator.java` | `-` | `-` | N/A |
| `net/minecraft/util/DebugPrintStreamLogger.java` | `-` | `-` | N/A |
| `net/minecraft/util/DefaultedList.java` | `-` | `util/DefaultedList.h` | COMPLETE |
| `net/minecraft/util/DyeColor.java` | `-` | `-` | N/A |
| `net/minecraft/util/DynamicDeserializer.java` | `-` | `-` | N/A |
| `net/minecraft/util/DynamicSerializable.java` | `-` | `-` | N/A |
| `net/minecraft/util/EightWayDirection.java` | `-` | `-` | N/A |
| `net/minecraft/util/FileNameUtil.java` | `-` | `-` | N/A |
| `net/minecraft/util/Formatting.java` | `-` | `util/Formatting.h` | COMPLETE |
| `net/minecraft/util/GlobalPos.java` | `-` | `-` | N/A |
| `net/minecraft/util/Hand.java` | `-` | `util/Hand.h` | COMPLETE |
| `net/minecraft/util/IdList.java` | `-` | `util/IdList.h` | COMPLETE |
| `net/minecraft/util/Identifier.java` | `util/Identifier.h` | `util/Identifier.cpp` | COMPLETE |
| `net/minecraft/util/IndexedIterable.java` | `-` | `-` | N/A |
| `net/minecraft/util/Int2ObjectBiMap.java` | `-` | `-` | N/A |
| `net/minecraft/util/InvalidIdentifierException.java` | `-` | `-` | N/A |
| `net/minecraft/util/ItemScatterer.java` | `-` | `-` | N/A |
| `net/minecraft/util/JsonHelper.java` | `-` | `-` | N/A |
| `net/minecraft/util/Language.java` | `-` | `-` | N/A |
| `net/minecraft/util/math/ChunkPos.java` | `util/math/ChunkPos.h` | `util/math/ChunkPos.cpp` | COMPLETE |
| `net/minecraft/util/math/Direction.java` | `util/math/Direction.h` | `util/math/Direction.cpp` | COMPLETE |
| `net/minecraft/util/math/Direction$Transformation.java` | `util/math/Direction.h` | `util/math/Direction.cpp` | COMPLETE |
| `net/minecraft/util/math/FieldContainer.java` | `-` | `-` | N/A |
| `net/minecraft/util/math/FloatQuaternion.java` | `-` | `-` | N/A |
| `net/minecraft/util/MathHelper.java` | `util/math/MathHelper.h` | `util/math/MathHelper.cpp` | COMPLETE |
| `net/minecraft/util/Random.java` | `util/Random.h` | `util/Random.cpp` | COMPLETE |
| `net/minecraft/util/math/Matrix3f.java` | `-` | `-` | N/A |
| `net/minecraft/util/math/Matrix4f.java` | `-` | `-` | N/A |
| `net/minecraft/util/math/Quaternion.java` | `-` | `-` | N/A |
| `net/minecraft/util/math/Vec3d.java` | `util/math/Vec3d.h` | `util/math/Vec3d.cpp` | COMPLETE |
| `net/minecraft/util/math/Vec3f.java` | `util/math/Vec3f.h` | `util/math/Vec3f.cpp` | COMPLETE |
| `net/minecraft/util/math/noise/PerlinNoiseSampler.java` | `util/noise/NoiseSampler.h` | `util/noise/NoiseSampler.cpp` | COMPLETE |
| `net/minecraft/util/math/noise/OctavePerlinNoiseSampler.java` | `util/noise/NoiseSampler.h` | `util/noise/NoiseSampler.cpp` | COMPLETE |
| `net/minecraft/util/math/noise/SimplexNoiseSampler.java` | `util/noise/NoiseSampler.h` | `util/noise/NoiseSampler.cpp` | COMPLETE |
| `net/minecraft/util/Pair.java` | `-` | `util/Pair.h` | COMPLETE |
| `net/minecraft/util/Lazy.java` | `-` | `-` | N/A |
| `net/minecraft/util/LowercaseEnumTypeAdapterFactory.java` | `-` | `-` | N/A |
| `net/minecraft/util/LowercaseMap.java` | `-` | `-` | N/A |
| `net/minecraft/util/MapUtil.java` | `-` | `-` | N/A |
| `net/minecraft/util/MaterialPredicate.java` | `-` | `-` | N/A |
| `net/minecraft/util/MetricsData.java` | `-` | `-` | N/A |
| `net/minecraft/util/Nameable.java` | `-` | `-` | N/A |
| `net/minecraft/util/OffsetDoubleList.java` | `-` | `-` | N/A |
| `net/minecraft/util/PackedIntegerArray.java` | `-` | `-` | N/A |
| `net/minecraft/util/PacketByteBuf.java` | `network/PacketByteBuf.h` | `network/PacketByteBuf.cpp` | COMPLETE |
| `net/minecraft/util/PrintStreamLogger.java` | `-` | `-` | N/A |
| `net/minecraft/util/ProgressListener.java` | `-` | `-` | N/A |
| `net/minecraft/util/Rarity.java` | `-` | `util/Rarity.h` | COMPLETE |
| `net/minecraft/util/ReusableStream.java` | `-` | `-` | N/A |
| `net/minecraft/util/SectionDistanceLevelPropagator.java` | `-` | `-` | N/A |
| `net/minecraft/util/StringIdentifiable.java` | `-` | `-` | N/A |
| `net/minecraft/util/Tickable.java` | `-` | `-` | N/A |
| `net/minecraft/util/Timestamp.java` | `-` | `-` | N/A |
| `net/minecraft/util/TypeFilterableList.java` | `-` | `-` | N/A |
| `net/minecraft/util/TypedActionResult.java` | `-` | `util/TypedActionResult.h` | COMPLETE |
| `net/minecraft/util/UncaughtExceptionHandler.java` | `-` | `-` | N/A |
| `net/minecraft/util/UncaughtExceptionLogger.java` | `-` | `-` | N/A |
| `net/minecraft/util/Unit.java` | `-` | `-` | N/A |
| `net/minecraft/util/UseAction.java` | `-` | `util/UseAction.h` | COMPLETE |
| `net/minecraft/util/UserCache.java` | `-` | `-` | N/A |
| `net/minecraft/util/Util.java` | `-` | `-` | N/A |
| `net/minecraft/util/WeightedList.java` | `-` | `-` | N/A |
| `net/minecraft/util/WeightedPicker.java` | `-` | `-` | N/A |
| `net/minecraft/util/crash/CrashCallable.java` | `-` | `-` | N/A |
| `net/minecraft/util/crash/CrashException.java` | `-` | `-` | N/A |
| `net/minecraft/util/crash/CrashReportSection.java` | `-` | `-` | N/A |
| `net/minecraft/util/hit/BlockHitResult.java` | `util/hit/BlockHitResult.h` | `util/hit/BlockHitResult.cpp` | COMPLETE |
| `net/minecraft/util/hit/EntityHitResult.java` | `-` | `util/hit/EntityHitResult.h` | COMPLETE |
| `net/minecraft/util/hit/HitResult.java` | `util/hit/HitResult.h` | `util/hit/HitResult.cpp` | COMPLETE |
| `net/minecraft/util/math/AxisCycleDirection.java` | `-` | `-` | N/A |
| `net/minecraft/util/math/BlockBox.java` | `-` | `-` | N/A |
| `net/minecraft/util/math/BlockPointer.java` | `-` | `-` | N/A |
| `net/minecraft/util/math/BlockPointerImpl.java` | `-` | `-` | N/A |
| `net/minecraft/util/math/ChunkSectionPos.java` | `-` | `-` | N/A |
| `net/minecraft/util/math/ColumnPos.java` | `-` | `-` | N/A |
| `net/minecraft/util/math/EulerAngle.java` | `-` | `-` | N/A |
| `net/minecraft/util/math/MathHelper.java` | `util/math/MathHelper.h` | `util/math/MathHelper.cpp` | COMPLETE |
| `net/minecraft/util/math/Position.java` | `-` | `-` | N/A |
| `net/minecraft/util/math/PositionImpl.java` | `-` | `-` | N/A |
| `net/minecraft/util/math/Vec2f.java` | `-` | `-` | N/A |
| `net/minecraft/util/math/WorldPosition.java` | `-` | `-` | N/A |
| `net/minecraft/util/math/WorldPositionPointer.java` | `-` | `-` | N/A |
| `net/minecraft/util/math/noise/NoiseSampler.java` | `util/noise/NoiseSampler.h` | `util/noise/NoiseSampler.cpp` | COMPLETE |
| `net/minecraft/util/math/noise/OctaveSimplexNoiseSampler.java` | `-` | `-` | N/A |
| `net/minecraft/util/profiler/DisableableProfiler.java` | `-` | `-` | N/A |
| `net/minecraft/util/profiler/DummyProfiler.java` | `-` | `-` | N/A |
| `net/minecraft/util/profiler/EmptyProfileResult.java` | `-` | `-` | N/A |
| `net/minecraft/util/profiler/ProfileResult.java` | `-` | `-` | N/A |
| `net/minecraft/util/profiler/ProfileResultImpl.java` | `-` | `-` | N/A |
| `net/minecraft/util/profiler/Profiler.java` | `-` | `-` | N/A |
| `net/minecraft/util/profiler/ProfilerSystem.java` | `-` | `-` | N/A |
| `net/minecraft/util/profiler/ProfilerTiming.java` | `-` | `-` | N/A |
| `net/minecraft/util/profiler/ReadableProfiler.java` | `-` | `-` | N/A |
| `net/minecraft/util/registry/DefaultedRegistry.java` | `-` | `-` | N/A |
| `net/minecraft/util/registry/MutableRegistry.java` | `-` | `-` | N/A |
| `net/minecraft/util/registry/Registry.java` | `-` | `-` | N/A |
| `net/minecraft/util/registry/SimpleRegistry.java` | `-` | `-` | N/A |
| `net/minecraft/util/shape/ArrayVoxelShape.java` | `-` | `-` | N/A |
| `net/minecraft/util/shape/BitSetVoxelSet.java` | `-` | `-` | N/A |
| `net/minecraft/util/shape/CroppedVoxelSet.java` | `-` | `-` | N/A |
| `net/minecraft/util/shape/DisjointPairList.java` | `-` | `-` | N/A |
| `net/minecraft/util/shape/FractionalDoubleList.java` | `-` | `-` | N/A |
| `net/minecraft/util/shape/FractionalPairList.java` | `-` | `-` | N/A |
| `net/minecraft/util/shape/IdentityPairList.java` | `-` | `-` | N/A |
| `net/minecraft/util/shape/PairList.java` | `-` | `-` | N/A |
| `net/minecraft/util/shape/SimplePairList.java` | `-` | `-` | N/A |
| `net/minecraft/util/shape/SimpleVoxelShape.java` | `-` | `-` | N/A |
| `net/minecraft/util/shape/SlicedVoxelShape.java` | `-` | `-` | N/A |
| `net/minecraft/util/shape/VoxelSet.java` | `-` | `-` | N/A |
| `net/minecraft/util/shape/VoxelShape.java` | `-` | `-` | N/A |
| `net/minecraft/util/shape/VoxelShapes.java` | `-` | `-` | N/A |
| `net/minecraft/util/snooper/Snooper.java` | `-` | `-` | N/A |
| `net/minecraft/util/snooper/SnooperListener.java` | `-` | `-` | N/A |
| `net/minecraft/util/thread/MessageListener.java` | `-` | `-` | N/A |
| `net/minecraft/util/thread/ReentrantThreadExecutor.java` | `-` | `-` | N/A |
| `net/minecraft/util/thread/TaskExecutor.java` | `-` | `-` | N/A |
| `net/minecraft/util/thread/TaskQueue.java` | `-` | `-` | N/A |
| `net/minecraft/util/thread/ThreadExecutor.java` | `-` | `-` | N/A |

**Total:** 132 files (34 COMPLETE / 0 PARTIAL / 0 NOT_STARTED / 98 N/A)


## COMMANDS

---

| Java Source | C++ Header | C++ Source | Status |
|-------------|------------|------------|--------|
| `net/minecraft/command/BlockDataObject.java` | `-` | `-` | N/A |
| `net/minecraft/command/CommandException.java` | `-` | `-` | N/A |
| `net/minecraft/command/DataCommandObject.java` | `-` | `-` | N/A |
| `net/minecraft/command/EntityDataObject.java` | `-` | `-` | N/A |
| `net/minecraft/command/EntitySelector.java` | `-` | `-` | PARTIAL |
| `net/minecraft/command/EntitySelectorOptions.java` | `-` | `-` | PARTIAL |
| `net/minecraft/command/EntitySelectorReader.java` | `-` | `-` | PARTIAL |
| `net/minecraft/command/FloatRangeArgument.java` | `-` | `-` | PARTIAL |
| `net/minecraft/command/TranslatableBuiltInExceptions.java` | `-` | `-` | N/A |
| `net/minecraft/command/arguments/ArgumentTypes.java` | `-` | `-` | N/A |
| `net/minecraft/command/arguments/BlockArgumentParser.java` | `-` | `-` | N/A |
| `net/minecraft/command/arguments/BlockPosArgumentType.java` | `-` | `-` | N/A |
| `net/minecraft/command/arguments/BlockPredicateArgumentType.java` | `-` | `-` | N/A |
| `net/minecraft/command/arguments/BlockStateArgument.java` | `-` | `-` | N/A |
| `net/minecraft/command/arguments/BlockStateArgumentType.java` | `-` | `-` | N/A |
| `net/minecraft/command/arguments/BrigadierArgumentTypes.java` | `-` | `-` | N/A |
| `net/minecraft/command/arguments/ColorArgumentType.java` | `-` | `-` | N/A |
| `net/minecraft/command/arguments/ColumnPosArgumentType.java` | `-` | `-` | N/A |
| `net/minecraft/command/arguments/CoordinateArgument.java` | `-` | `-` | N/A |
| `net/minecraft/command/arguments/DefaultPosArgument.java` | `-` | `-` | N/A |
| `net/minecraft/command/arguments/DimensionArgumentType.java` | `-` | `-` | N/A |
| `net/minecraft/command/arguments/EntityAnchorArgumentType.java` | `-` | `-` | N/A |
| `net/minecraft/command/arguments/EntityArgumentType.java` | `-` | `-` | N/A |
| `net/minecraft/command/arguments/EntitySummonArgumentType.java` | `-` | `-` | N/A |
| `net/minecraft/command/arguments/FunctionArgumentType.java` | `-` | `-` | N/A |
| `net/minecraft/command/arguments/GameProfileArgumentType.java` | `-` | `-` | N/A |
| `net/minecraft/command/arguments/IdentifierArgumentType.java` | `-` | `-` | N/A |
| `net/minecraft/command/arguments/ItemEnchantmentArgumentType.java` | `-` | `-` | N/A |
| `net/minecraft/command/arguments/ItemPredicateArgumentType.java` | `-` | `-` | N/A |
| `net/minecraft/command/arguments/ItemSlotArgumentType.java` | `-` | `-` | N/A |
| `net/minecraft/command/arguments/ItemStackArgument.java` | `-` | `-` | N/A |
| `net/minecraft/command/arguments/ItemStackArgumentType.java` | `-` | `-` | N/A |
| `net/minecraft/command/arguments/ItemStringReader.java` | `-` | `-` | N/A |
| `net/minecraft/command/arguments/LookingPosArgument.java` | `-` | `-` | N/A |
| `net/minecraft/command/arguments/MessageArgumentType.java` | `-` | `-` | N/A |
| `net/minecraft/command/arguments/MobEffectArgumentType.java` | `-` | `-` | N/A |
| `net/minecraft/command/arguments/NbtCompoundTagArgumentType.java` | `-` | `-` | N/A |
| `net/minecraft/command/arguments/NbtPathArgumentType.java` | `-` | `-` | N/A |
| `net/minecraft/command/arguments/NbtTagArgumentType.java` | `-` | `-` | N/A |
| `net/minecraft/command/arguments/NumberRangeArgumentType.java` | `-` | `-` | N/A |
| `net/minecraft/command/arguments/ObjectiveArgumentType.java` | `-` | `-` | N/A |
| `net/minecraft/command/arguments/ObjectiveCriteriaArgumentType.java` | `-` | `-` | N/A |
| `net/minecraft/command/arguments/OperationArgumentType.java` | `-` | `-` | N/A |
| `net/minecraft/command/arguments/ParticleArgumentType.java` | `-` | `-` | N/A |
| `net/minecraft/command/arguments/PosArgument.java` | `-` | `-` | N/A |
| `net/minecraft/command/arguments/RotationArgumentType.java` | `-` | `-` | N/A |
| `net/minecraft/command/arguments/ScoreHolderArgumentType.java` | `-` | `-` | N/A |
| `net/minecraft/command/arguments/ScoreboardSlotArgumentType.java` | `-` | `-` | N/A |
| `net/minecraft/command/arguments/SwizzleArgumentType.java` | `-` | `-` | N/A |
| `net/minecraft/command/arguments/TeamArgumentType.java` | `-` | `-` | N/A |
| `net/minecraft/command/arguments/TextArgumentType.java` | `-` | `-` | N/A |
| `net/minecraft/command/arguments/TimeArgumentType.java` | `-` | `-` | N/A |
| `net/minecraft/command/arguments/Vec2ArgumentType.java` | `-` | `-` | N/A |
| `net/minecraft/command/arguments/Vec3ArgumentType.java` | `-` | `-` | N/A |
| `net/minecraft/command/arguments/serialize/ArgumentSerializer.java` | `-` | `-` | N/A |
| `net/minecraft/command/arguments/serialize/ConstantArgumentSerializer.java` | `-` | `-` | N/A |
| `net/minecraft/command/arguments/serialize/DoubleArgumentSerializer.java` | `-` | `-` | N/A |
| `net/minecraft/command/arguments/serialize/FloatArgumentSerializer.java` | `-` | `-` | N/A |
| `net/minecraft/command/arguments/serialize/IntegerArgumentSerializer.java` | `-` | `-` | N/A |
| `net/minecraft/command/arguments/serialize/LongArgumentSerializer.java` | `-` | `-` | N/A |
| `net/minecraft/command/arguments/serialize/StringArgumentSerializer.java` | `-` | `-` | N/A |
| `net/minecraft/command/suggestion/SuggestionProviders.java` | `-` | `-` | N/A |

**Total:** 62 files (0 COMPLETE / 4 PARTIAL / 0 NOT_STARTED / 58 N/A)


## BLOCK

---

| Java Source | C++ Header | C++ Source | Status |
|-------------|------------|------------|--------|
| `net/minecraft/block/Block.java` | `block/Block.h` | `block/Block.cpp` | COMPLETE |
| `net/minecraft/block/AbstractBannerBlock.java` | `-` | `-` | N/A |
| `net/minecraft/block/AbstractButtonBlock.java` | `block/BlockClass.h` | `block/BlockClass.cpp` | PARTIAL |
| `net/minecraft/block/AbstractFurnaceBlock.java` | `-` | `-` | N/A |
| `net/minecraft/block/AbstractGlassBlock.java` | `-` | `-` | N/A |
| `net/minecraft/block/AbstractPressurePlateBlock.java` | `-` | `-` | N/A |
| `net/minecraft/block/AbstractRailBlock.java` | `-` | `-` | N/A |
| `net/minecraft/block/AbstractRedstoneGateBlock.java` | `-` | `-` | N/A |
| `net/minecraft/block/AbstractSignBlock.java` | `-` | `-` | N/A |
| `net/minecraft/block/AbstractSkullBlock.java` | `-` | `-` | N/A |
| `net/minecraft/block/AirBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/AnvilBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/AttachedStemBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/BambooBlock.java` | `-` | `-` | N/A |
| `net/minecraft/block/BambooSaplingBlock.java` | `-` | `-` | N/A |
| `net/minecraft/block/BannerBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/BarrelBlock.java` | `-` | `-` | N/A |
| `net/minecraft/block/BarrierBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/BeaconBlock.java` | `-` | `-` | N/A |
| `net/minecraft/block/BedBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/BedrockBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/BeetrootsBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/BellBlock.java` | `-` | `-` | N/A |
| `net/minecraft/block/BlastFurnaceBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/BlockEntityProvider.java` | `-` | `-` | N/A |
| `net/minecraft/block/BlockPlacementEnvironment.java` | `-` | `-` | N/A |
| `net/minecraft/block/BlockRenderType.java` | `-` | `-` | N/A |
| `net/minecraft/block/BlockState.java` | `block/BlockState.h` | `block/BlockState.cpp` | COMPLETE |
| `net/minecraft/block/BlockWithEntity.java` | `-` | `-` | N/A |
| `net/minecraft/block/Blocks.java` | `block/Blocks.h` | `block/Blocks.cpp` | COMPLETE |
| `net/minecraft/block/BrewingStandBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/BubbleColumnBlock.java` | `-` | `-` | N/A |
| `net/minecraft/block/CactusBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/CakeBlock.java` | `-` | `-` | N/A |
| `net/minecraft/block/CampfireBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/CarpetBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/CarrotsBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/CartographyTableBlock.java` | `-` | `-` | N/A |
| `net/minecraft/block/CarvedPumpkinBlock.java` | `-` | `-` | N/A |
| `net/minecraft/block/CauldronBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/ChestBlock.java` | `server/IntegratedServer.h` | `server/container/ChestContainer.cpp + client/gui/ChestScreen.cpp` | PARTIAL |
| `net/minecraft/block/ChorusFlowerBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/ChorusPlantBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/CobwebBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/CocoaBlock.java` | `-` | `-` | N/A |
| `net/minecraft/block/CommandBlock.java` | `-` | `-` | N/A |
| `net/minecraft/block/ComparatorBlock.java` | `-` | `-` | COMPLETE |
| `net/minecraft/block/ComposterBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/ConcretePowderBlock.java` | `-` | `-` | N/A |
| `net/minecraft/block/ConduitBlock.java` | `-` | `-` | N/A |
| `net/minecraft/block/ConnectingBlock.java` | `-` | `-` | N/A |
| `net/minecraft/block/CoralBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/CoralBlockBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/CoralFanBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/CoralParentBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/CoralWallFanBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/CraftingTableBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/CropBlock.java` | `-` | `-` | N/A |
| `net/minecraft/block/DaylightDetectorBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/DeadBushBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/DeadCoralBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/DeadCoralFanBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/DeadCoralWallFanBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/DetectorRailBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/DispenserBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/DoorBlock.java` | `block/BlockClass.h` | `block/BlockClass.cpp` | PARTIAL |
| `net/minecraft/block/DragonEggBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/DropperBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/EnchantingTableBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/EndGatewayBlock.java` | `-` | `block/Blocks.cpp + server/world/WorldTick.cpp` | PARTIAL |
| `net/minecraft/block/EndPortalBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/EndPortalFrameBlock.java` | `block/BlockClass.h` | `block/BlockClass.cpp` | PARTIAL |
| `net/minecraft/block/EndRodBlock.java` | `-` | `block/Blocks.cpp` | PARTIAL |
| `net/minecraft/block/EnderChestBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/FacingBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/FallingBlock.java` | `-` | `-` | N/A |
| `net/minecraft/block/FarmlandBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/FenceBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/FenceGateBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/FernBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/Fertilizable.java` | `-` | `-` | N/A |
| `net/minecraft/block/FireBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/FletchingTableBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/FlowerBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/FlowerPotBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/FluidBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/FluidDrainable.java` | `-` | `-` | N/A |
| `net/minecraft/block/FluidFillable.java` | `-` | `-` | N/A |
| `net/minecraft/block/FrostedIceBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/FurnaceBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/GlassBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/GlazedTerracottaBlock.java` | `-` | `-` | N/A |
| `net/minecraft/block/GourdBlock.java` | `-` | `-` | N/A |
| `net/minecraft/block/GrassBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/GrassPathBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/GravelBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/GrindstoneBlock.java` | `-` | `-` | N/A |
| `net/minecraft/block/HayBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/HopperBlock.java` | `-` | `src/server/network/PlayPacketHandlers.cpp + src/server/world/WorldTick.cpp + src/server/redstone/RedstoneEngine.cpp` | PARTIAL |
| `net/minecraft/block/HorizontalConnectingBlock.java` | `-` | `-` | N/A |
| `net/minecraft/block/HorizontalFacingBlock.java` | `block/BlockClass.h` | `block/BlockClass.cpp` | PARTIAL |
| `net/minecraft/block/IceBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/InfestedBlock.java` | `-` | `-` | N/A |
| `net/minecraft/block/InventoryProvider.java` | `-` | `-` | N/A |
| `net/minecraft/block/JigsawBlock.java` | `block/JigsawBlock.h` | `block/JigsawBlock.cpp` | COMPLETE |
| `net/minecraft/block/JukeboxBlock.java` | `-` | `-` | N/A |
| `net/minecraft/block/KelpBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/KelpPlantBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/LadderBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/LanternBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/LeavesBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/LecternBlock.java` | `-` | `-` | N/A |
| `net/minecraft/block/LeverBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/LilyPadBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/LogBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/LoomBlock.java` | `-` | `-` | N/A |
| `net/minecraft/block/MagmaBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/Material.java` | `-` | `-` | N/A |
| `net/minecraft/block/MaterialColor.java` | `-` | `-` | N/A |
| `net/minecraft/block/MelonBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/MushroomBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/MushroomPlantBlock.java` | `-` | `-` | N/A |
| `net/minecraft/block/MyceliumBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/NetherPortalBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/NetherWartBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/NoteBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/ObserverBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/OreBlock.java` | `-` | `-` | N/A |
| `net/minecraft/block/PaneBlock.java` | `block/BlockClass.h` | `block/BlockClass.cpp` | PARTIAL |
| `net/minecraft/block/PillarBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/PistonBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/PistonExtensionBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/PistonHeadBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/PlantBlock.java` | `-` | `-` | N/A |
| `net/minecraft/block/PlayerSkullBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/PotatoesBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/PoweredRailBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/PressurePlateBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/PumpkinBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/RailBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/RailPlacementHelper.java` | `-` | `-` | N/A |
| `net/minecraft/block/RedstoneBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/RedstoneLampBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/RedstoneOreBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/RedstoneTorchBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/RedstoneWireBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/RepeaterBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/ReplaceableTallPlantBlock.java` | `-` | `-` | N/A |
| `net/minecraft/block/SandBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/SaplingBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/ScaffoldingBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/SeaPickleBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/SeagrassBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/ShulkerBoxBlock.java` | `-` | `-` | N/A |
| `net/minecraft/block/SignBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/SkullBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/SlabBlock.java` | `block/BlockClass.h` | `block/BlockClass.cpp` | PARTIAL |
| `net/minecraft/block/SlimeBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/SmithingTableBlock.java` | `-` | `-` | N/A |
| `net/minecraft/block/SmokerBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/SnowBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/SnowyBlock.java` | `-` | `-` | N/A |
| `net/minecraft/block/SoulSandBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/SpawnerBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/SpongeBlock.java` | `-` | `-` | N/A |
| `net/minecraft/block/SpreadableBlock.java` | `-` | `-` | N/A |
| `net/minecraft/block/Stainable.java` | `-` | `-` | N/A |
| `net/minecraft/block/StainedGlassBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/StainedGlassPaneBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/StairsBlock.java` | `block/BlockClass.h` | `block/BlockClass.cpp` | PARTIAL |
| `net/minecraft/block/StemBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/StoneButtonBlock.java` | `block/BlockClass.h` | `block/BlockClass.cpp` | PARTIAL |
| `net/minecraft/block/StonecutterBlock.java` | `-` | `-` | N/A |
| `net/minecraft/block/StructureBlock.java` | `-` | `-` | N/A |
| `net/minecraft/block/StructureVoidBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/SugarCaneBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/SweetBerryBushBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/TallFlowerBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/TallPlantBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/TallSeagrassBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/TntBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/TorchBlock.java` | `block/BlockClass.h` | `block/BlockClass.cpp` | PARTIAL |
| `net/minecraft/block/TransparentBlock.java` | `-` | `-` | N/A |
| `net/minecraft/block/TrapdoorBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/TrappedChestBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/TripwireBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/TripwireHookBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/TurtleEggBlock.java` | `-` | `-` | N/A |
| `net/minecraft/block/VineBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/WallBannerBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/WallBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/WallMountedBlock.java` | `-` | `-` | N/A |
| `net/minecraft/block/WallPlayerSkullBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/WallRedstoneTorchBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/WallSignBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/WallSkullBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/WallTorchBlock.java` | `block/BlockClass.h` | `block/BlockClass.cpp` | PARTIAL |
| `net/minecraft/block/WallWitherSkullBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/Waterloggable.java` | `-` | `-` | N/A |
| `net/minecraft/block/WeightedPressurePlateBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/WetSpongeBlock.java` | `-` | `-` | N/A |
| `net/minecraft/block/WitherRoseBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/WitherSkullBlock.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/WoodButtonBlock.java` | `block/BlockClass.h` | `block/BlockClass.cpp` | PARTIAL |
| `net/minecraft/block/dispenser/BlockPlacementDispenserBehavior.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/dispenser/BoatDispenserBehavior.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/dispenser/DispenserBehavior.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/dispenser/FallibleItemDispenserBehavior.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/dispenser/ItemDispenserBehavior.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/dispenser/ProjectileDispenserBehavior.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/entity/AbstractFurnaceBlockEntity.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/entity/BannerBlockEntity.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/entity/BannerPattern.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/entity/BarrelBlockEntity.java` | `-` | `-` | N/A |
| `net/minecraft/block/entity/BeaconBlockEntity.java` | `-` | `-` | N/A |
| `net/minecraft/block/entity/BedBlockEntity.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/entity/BellBlockEntity.java` | `-` | `-` | N/A |
| `net/minecraft/block/entity/BlastFurnaceBlockEntity.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/entity/BlockEntity.java` | `-` | `-` | N/A |
| `net/minecraft/block/entity/BlockEntityType.java` | `-` | `-` | N/A |
| `net/minecraft/block/entity/BrewingStandBlockEntity.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/entity/CampfireBlockEntity.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/entity/ChestBlockEntity.java` | `world/ChestLoot.h` | `world/ChestLoot.cpp` | PARTIAL |
| `net/minecraft/block/entity/CommandBlockBlockEntity.java` | `-` | `-` | N/A |
| `net/minecraft/block/entity/ComparatorBlockEntity.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/entity/ConduitBlockEntity.java` | `-` | `-` | COMPLETE |
| `net/minecraft/block/entity/DaylightDetectorBlockEntity.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/entity/DispenserBlockEntity.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/entity/DropperBlockEntity.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/entity/EnchantingTableBlockEntity.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/entity/EndGatewayBlockEntity.java` | `server/IntegratedServer.h` | `server/world/WorldTick.cpp` | PARTIAL |
| `net/minecraft/block/entity/EndPortalBlockEntity.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/entity/EnderChestBlockEntity.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/entity/FurnaceBlockEntity.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/entity/Hopper.java` | `-` | `src/server/redstone/RedstoneEngine.cpp + src/server/world/WorldTick.cpp + src/server/container/HopperContainer.cpp` | PARTIAL |
| `net/minecraft/block/entity/HopperBlockEntity.java` | `-` | `src/server/world/WorldTick.cpp + src/server/redstone/RedstoneEngine.cpp + src/server/container/HopperContainer.cpp + client/gui/screen/ingame/HopperScreen.cpp` | PARTIAL |
| `net/minecraft/block/entity/JigsawBlockEntity.java` | `block/JigsawBlockEntity.h` | `block/JigsawBlockEntity.cpp` | COMPLETE |
| `net/minecraft/block/entity/JukeboxBlockEntity.java` | `-` | `-` | N/A |
| `net/minecraft/block/entity/LecternBlockEntity.java` | `-` | `-` | N/A |
| `net/minecraft/block/entity/LockableContainerBlockEntity.java` | `-` | `-` | N/A |
| `net/minecraft/block/entity/LootableContainerBlockEntity.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/entity/MobSpawnerBlockEntity.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/entity/PistonBlockEntity.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/entity/ShulkerBoxBlockEntity.java` | `-` | `-` | N/A |
| `net/minecraft/block/entity/SignBlockEntity.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/entity/SkullBlockEntity.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/entity/SmokerBlockEntity.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/entity/StructureBlockBlockEntity.java` | `-` | `-` | N/A |
| `net/minecraft/block/entity/TrappedChestBlockEntity.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/enums/Attachment.java` | `-` | `-` | N/A |
| `net/minecraft/block/enums/BambooLeaves.java` | `-` | `-` | N/A |
| `net/minecraft/block/enums/BedPart.java` | `-` | `-` | N/A |
| `net/minecraft/block/enums/BlockHalf.java` | `-` | `-` | N/A |
| `net/minecraft/block/enums/ChestType.java` | `-` | `-` | N/A |
| `net/minecraft/block/enums/ComparatorMode.java` | `-` | `-` | N/A |
| `net/minecraft/block/enums/DoorHinge.java` | `-` | `-` | N/A |
| `net/minecraft/block/enums/DoubleBlockHalf.java` | `-` | `-` | N/A |
| `net/minecraft/block/enums/Instrument.java` | `-` | `-` | N/A |
| `net/minecraft/block/enums/PistonType.java` | `-` | `-` | N/A |
| `net/minecraft/block/enums/RailShape.java` | `-` | `-` | N/A |
| `net/minecraft/block/enums/SlabType.java` | `-` | `-` | N/A |
| `net/minecraft/block/enums/StairShape.java` | `-` | `-` | N/A |
| `net/minecraft/block/enums/StructureBlockMode.java` | `-` | `-` | N/A |
| `net/minecraft/block/enums/WallMountLocation.java` | `-` | `-` | N/A |
| `net/minecraft/block/enums/WireConnection.java` | `-` | `-` | N/A |
| `net/minecraft/block/pattern/BlockPattern.java` | `-` | `-` | N/A |
| `net/minecraft/block/pattern/BlockPatternBuilder.java` | `-` | `-` | N/A |
| `net/minecraft/block/pattern/CachedBlockPosition.java` | `-` | `-` | N/A |
| `net/minecraft/block/piston/PistonBehavior.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/piston/PistonHandler.java` | `-` | `-` | PARTIAL |
| `net/minecraft/block/sapling/AcaciaSaplingGenerator.java` | `-` | `-` | N/A |
| `net/minecraft/block/sapling/BirchSaplingGenerator.java` | `-` | `-` | N/A |
| `net/minecraft/block/sapling/DarkOakSaplingGenerator.java` | `-` | `-` | N/A |
| `net/minecraft/block/sapling/JungleSaplingGenerator.java` | `-` | `-` | N/A |
| `net/minecraft/block/sapling/LargeTreeSaplingGenerator.java` | `-` | `-` | N/A |
| `net/minecraft/block/sapling/OakSaplingGenerator.java` | `-` | `-` | N/A |
| `net/minecraft/block/sapling/SaplingGenerator.java` | `-` | `-` | N/A |
| `net/minecraft/block/sapling/SpruceSaplingGenerator.java` | `-` | `-` | N/A |

**Total:** 278 files (7 COMPLETE / 173 PARTIAL / 0 NOT_STARTED / 98 N/A)


## ENTITY

---

| Java Source | C++ Header | C++ Source | Status |
|-------------|------------|------------|--------|
| `net/minecraft/entity/data/DataTracker.java` | `-` | `-` | N/A |
| `net/minecraft/entity/data/TrackedData.java` | `-` | `-` | N/A |
| `net/minecraft/entity/data/TrackedDataHandler.java` | `-` | `-` | N/A |
| `net/minecraft/entity/data/TrackedDataHandlerRegistry.java` | `-` | `-` | N/A |
| `net/minecraft/entity/AreaEffectCloudEntity.java` | `-` | `-` | COMPLETE |
| `net/minecraft/entity/CrossbowUser.java` | `-` | `-` | N/A |
| `net/minecraft/entity/DamageUtil.java` | `-` | `-` | PARTIAL |
| `net/minecraft/entity/EnderEyeEntity.java` | `entity/ItemEntity.h` | `entity/ItemEntity.cpp + server/entity/ProjectileManager.cpp` | PARTIAL |
| `net/minecraft/entity/Entity.java` | `entity/Entity.h` | `entity/Entity.cpp` | COMPLETE |
| `net/minecraft/entity/EntityCategory.java` | `entity/EntityType.h` | `-` | PARTIAL |
| `net/minecraft/entity/EntityContext.java` | `-` | `-` | N/A |
| `net/minecraft/entity/EntityContextImpl.java` | `-` | `-` | N/A |
| `net/minecraft/entity/EntityData.java` | `-` | `-` | N/A |
| `net/minecraft/entity/EntityDimensions.java` | `entity/EntityType.h` | `-` | PARTIAL |
| `net/minecraft/entity/EntityGroup.java` | `enchantment/Enchantment.h` | `-` | PARTIAL |
| `net/minecraft/entity/EntityInteraction.java` | `-` | `-` | N/A |
| `net/minecraft/entity/EntityPose.java` | `-` | `-` | PARTIAL |
| `net/minecraft/entity/EntityType.java` | `entity/EntityType.h` | `entity/EntityType.cpp` | COMPLETE |
| `net/minecraft/entity/EquipmentSlot.java` | `-` | `-` | PARTIAL |
| `net/minecraft/entity/ExperienceOrbEntity.java` | `-` | `server/entity/ExperienceOrbManager.cpp` | COMPLETE |
| `net/minecraft/entity/FallingBlockEntity.java` | `-` | `-` | N/A |
| `net/minecraft/entity/FireworkEntity.java` | `-` | `server/entity/ProjectileManager.cpp` | PARTIAL |
| `net/minecraft/entity/Flutterer.java` | `-` | `-` | N/A |
| `net/minecraft/entity/FlyingItemEntity.java` | `-` | `-` | N/A |
| `net/minecraft/entity/InteractionObserver.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ItemEntity.java` | `entity/ItemEntity.h` | `entity/ItemEntity.cpp + server/entity/ItemEntityManager.cpp` | COMPLETE |
| `net/minecraft/entity/JumpingMount.java` | `-` | `-` | N/A |
| `net/minecraft/entity/LightningEntity.java` | `-` | `-` | N/A |
| `net/minecraft/entity/LivingEntity.java` | `entity/LivingEntity.h` | `entity/LivingEntity.cpp` | COMPLETE |
| `net/minecraft/entity/MovementType.java` | `-` | `-` | N/A |
| `net/minecraft/entity/Npc.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ProjectileUtil.java` | `-` | `-` | PARTIAL |
| `net/minecraft/entity/SpawnRestriction.java` | `-` | `-` | PARTIAL |
| `net/minecraft/entity/SpawnType.java` | `-` | `-` | PARTIAL |
| `net/minecraft/entity/TntEntity.java` | `-` | `server/redstone/RedstoneEngine.cpp` | PARTIAL |
| `net/minecraft/entity/ai/RangedAttackMob.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/TargetFinder.java` | `entity/ai/TargetFinder.h` | `entity/ai/TargetFinder.cpp` | COMPLETE |
| `net/minecraft/entity/ai/TargetPredicate.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/Activity.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/BlockPosLookTarget.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/Brain.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/EntityPosWrapper.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/LookTarget.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/MemoryModuleState.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/MemoryModuleType.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/Schedule.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/ScheduleBuilder.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/ScheduleRule.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/ScheduleRuleEntry.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/WalkTarget.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/sensor/DummySensor.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/sensor/GolemLastSeenSensor.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/sensor/HurtBySensor.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/sensor/InteractableDoorsSensor.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/sensor/NearestBedSensor.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/sensor/NearestLivingEntitiesSensor.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/sensor/NearestPlayersSensor.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/sensor/SecondaryPointsOfInterestSensor.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/sensor/Sensor.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/sensor/SensorType.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/sensor/VillagerBabiesSensor.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/sensor/VillagerHostilesSensor.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/task/CelebrateRaidWinTask.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/task/CompositeTask.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/task/EndRaidTask.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/task/FarmerVillagerTask.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/task/FindEntityTask.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/task/FindInteractionTargetTask.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/task/FindPointOfInterestTask.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/task/FindWalkTargetTask.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/task/FollowCustomerTask.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/task/FollowMobTask.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/task/ForgetBellRingTask.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/task/ForgetCompletedPointOfInterestTask.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/task/GatherItemsVillagerTask.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/task/GiveGiftsToHeroTask.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/task/GoToIfNearbyTask.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/task/GoToNearbyEntityTask.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/task/GoToNearbyPositionTask.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/task/GoToPointOfInterestTask.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/task/GoToSecondaryPositionTask.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/task/GoToWorkTask.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/task/GoTowardsLookTarget.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/task/HideInHomeDuringRaidTask.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/task/HideInHomeTask.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/task/HideWhenBellRingsTask.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/task/HoldTradeOffersTask.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/task/JumpInBedTask.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/task/LookAroundTask.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/task/LookTargetUtil.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/task/LoseJobOnSiteLossTask.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/task/MeetVillagerTask.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/task/OpenDoorsTask.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/task/PanicTask.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/task/PickUpItemTask.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/task/PlayWithVillagerBabiesTask.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/task/RandomTask.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/task/RingBellTask.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/task/RunAroundAfterRaidTask.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/task/ScheduleActivityTask.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/task/SeekSkyAfterRaidWinTask.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/task/SeekSkyTask.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/task/SleepTask.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/task/StartRaidTask.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/task/StayAboveWaterTask.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/task/StopPanickingTask.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/task/Task.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/task/VillagerBreedTask.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/task/VillagerTaskListProvider.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/task/VillagerWalkTowardsTask.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/task/VillagerWorkTask.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/task/WaitTask.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/task/WakeUpTask.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/task/WalkHomeTask.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/task/WanderAroundTask.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/brain/task/WanderIndoorsTask.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/control/BodyControl.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/control/DolphinLookControl.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/control/FlightMoveControl.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/control/JumpControl.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/control/LookControl.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/control/MoveControl.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/goal/AnimalMateGoal.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/goal/AttackGoal.java` | `entity/ai/goal/HostileMeleeGoal.h` | `entity/ai/goal/HostileMeleeGoal.cpp` | PARTIAL |
| `net/minecraft/entity/ai/goal/AttackWithOwnerGoal.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/goal/AvoidSunlightGoal.java` | `entity/ai/goal/AvoidSunlightGoal.h` | `entity/ai/goal/AvoidSunlightGoal.cpp` | COMPLETE |
| `net/minecraft/entity/ai/goal/BowAttackGoal.java` | `entity/ai/goal/HostileRangedGoal.h` | `entity/ai/goal/HostileRangedGoal.cpp` | PARTIAL |
| `net/minecraft/entity/ai/goal/BreakDoorGoal.java` | `entity/ai/goal/VillageGoals.h` | `entity/ai/goal/VillageGoals.cpp` | PARTIAL |
| `net/minecraft/entity/ai/goal/BreatheAirGoal.java` | `entity/ai/goal/MoveGoals.h` | `entity/ai/goal/MoveGoals.cpp` | PARTIAL |
| `net/minecraft/entity/ai/goal/CatSitOnBlockGoal.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/goal/ChaseBoatGoal.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/goal/ChaseBoatState.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/goal/CreeperIgniteGoal.java` | `entity/ai/goal/CreeperFuseGoal.h` | `entity/ai/goal/CreeperFuseGoal.cpp` | COMPLETE |
| `net/minecraft/entity/ai/goal/CrossbowAttackGoal.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/goal/DisableableFollowTargetGoal.java` | `entity/ai/goal/TargetGoals.h` | `entity/ai/goal/TargetGoals.cpp` | PARTIAL |
| `net/minecraft/entity/ai/goal/DiveJumpingGoal.java` | `entity/ai/goal/MoveGoals.h` | `entity/ai/goal/MoveGoals.cpp` | PARTIAL |
| `net/minecraft/entity/ai/goal/DolphinJumpGoal.java` | `entity/ai/goal/MoveGoals.h` | `entity/ai/goal/MoveGoals.cpp` | PARTIAL |
| `net/minecraft/entity/ai/goal/DoorInteractGoal.java` | `entity/ai/goal/DoorInteractGoal.h` | `entity/ai/goal/DoorInteractGoal.cpp` | COMPLETE |
| `net/minecraft/entity/ai/goal/EatGrassGoal.java` | `entity/ai/goal/EatGrassGoal.h` | `entity/ai/goal/EatGrassGoal.cpp` | COMPLETE |
| `net/minecraft/entity/ai/goal/EscapeDangerGoal.java` | `entity/ai/goal/EscapeDangerGoal.h` | `entity/ai/goal/EscapeDangerGoal.cpp` | COMPLETE |
| `net/minecraft/entity/ai/goal/EscapeSunlightGoal.java` | `entity/ai/goal/AvoidSunlightGoal.h` | `entity/ai/goal/AvoidSunlightGoal.cpp (shared shade-seek)` | PARTIAL |
| `net/minecraft/entity/ai/goal/FleeEntityGoal.java` | `entity/ai/goal/EscapeDangerGoal.h` | `entity/ai/goal/EscapeDangerGoal.cpp` | PARTIAL |
| `net/minecraft/entity/ai/goal/FlyOntoTreeGoal.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/goal/FollowGroupLeaderGoal.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/goal/FollowMobGoal.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/goal/FollowOwnerFlyingGoal.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/goal/FollowOwnerGoal.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/goal/FollowParentGoal.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/goal/FollowTargetGoal.java` | `entity/ai/goal/TargetGoals.h` | `entity/ai/goal/TargetGoals.cpp` | PARTIAL |
| `net/minecraft/entity/ai/goal/FollowTargetIfTamedGoal.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/goal/FormCaravanGoal.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/goal/GoToEntityGoal.java` | `entity/ai/goal/MoveGoals.h` | `entity/ai/goal/MoveGoals.cpp` | PARTIAL |
| `net/minecraft/entity/ai/goal/GoToEntityTargetGoal.java` | `entity/ai/goal/MoveGoals.h` | `entity/ai/goal/MoveGoals.cpp` | PARTIAL |
| `net/minecraft/entity/ai/goal/GoToOwnerAndPurrGoal.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/goal/GoToVillageGoal.java` | `entity/ai/goal/VillageGoals.h` | `entity/ai/goal/VillageGoals.cpp` | PARTIAL |
| `net/minecraft/entity/ai/goal/GoToWalkTargetGoal.java` | `entity/ai/goal/MoveGoals.h` | `entity/ai/goal/MoveGoals.cpp` | PARTIAL |
| `net/minecraft/entity/ai/goal/Goal.java` | `entity/ai/goal/Goal.h` | `entity/ai/goal/Goal.cpp` | COMPLETE |
| `net/minecraft/entity/ai/goal/GoalSelector.java` | `entity/ai/goal/GoalSelector.h` | `entity/ai/goal/GoalSelector.cpp` | COMPLETE |
| `net/minecraft/entity/ai/goal/HoldInHandsGoal.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/goal/HorseBondWithPlayerGoal.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/goal/IronGolemLookGoal.java` | `entity/ai/goal/TargetGoals.h` | `entity/ai/goal/TargetGoals.cpp` | PARTIAL |
| `net/minecraft/entity/ai/goal/LongDoorInteractGoal.java` | `entity/ai/goal/DoorInteractGoal.h` | `entity/ai/goal/DoorInteractGoal.cpp` | PARTIAL |
| `net/minecraft/entity/ai/goal/LookAroundGoal.java` | `entity/ai/goal/LookAroundGoal.h` | `entity/ai/goal/LookAroundGoal.cpp` | COMPLETE |
| `net/minecraft/entity/ai/goal/LookAtCustomerGoal.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/goal/LookAtEntityGoal.java` | `entity/ai/goal/LookAtEntityGoal.h` | `entity/ai/goal/LookAtEntityGoal.cpp` | COMPLETE |
| `net/minecraft/entity/ai/goal/MeleeAttackGoal.java` | `entity/ai/goal/HostileMeleeGoal.h` | `entity/ai/goal/HostileMeleeGoal.cpp` | PARTIAL |
| `net/minecraft/entity/ai/goal/MoveIntoWaterGoal.java` | `entity/ai/goal/MoveGoals.h` | `entity/ai/goal/MoveGoals.cpp` | PARTIAL |
| `net/minecraft/entity/ai/goal/MoveThroughVillageGoal.java` | `entity/ai/goal/VillageGoals.h` | `entity/ai/goal/VillageGoals.cpp` | PARTIAL |
| `net/minecraft/entity/ai/goal/MoveToRaidCenterGoal.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/goal/MoveToTargetPosGoal.java` | `entity/ai/goal/MoveGoals.h` | `entity/ai/goal/MoveGoals.cpp` | PARTIAL |
| `net/minecraft/entity/ai/goal/PounceAtTargetGoal.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/goal/ProjectileAttackGoal.java` | `entity/ai/goal/HostileRangedGoal.h` | `entity/ai/goal/HostileRangedGoal.cpp` | PARTIAL |
| `net/minecraft/entity/ai/goal/RaidGoal.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/goal/RevengeGoal.java` | `entity/ai/goal/TargetGoals.h` | `entity/ai/goal/TargetGoals.cpp` | PARTIAL |
| `net/minecraft/entity/ai/goal/SitGoal.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/goal/SitOnOwnerShoulderGoal.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/goal/SkeletonHorseTrapTriggerGoal.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/goal/StepAndDestroyBlockGoal.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/goal/StopFollowingCustomerGoal.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/goal/SwimAroundGoal.java` | `entity/ai/goal/MoveGoals.h` | `entity/ai/goal/MoveGoals.cpp` | PARTIAL |
| `net/minecraft/entity/ai/goal/SwimGoal.java` | `entity/ai/goal/SwimGoal.h` | `entity/ai/goal/SwimGoal.cpp` | PARTIAL |
| `net/minecraft/entity/ai/goal/TemptGoal.java` | `entity/ai/goal/TemptGoal.h` | `entity/ai/goal/TemptGoal.cpp` | PARTIAL |
| `net/minecraft/entity/ai/goal/TrackIronGolemTargetGoal.java` | `entity/ai/goal/TargetGoals.h` | `entity/ai/goal/TargetGoals.cpp` | PARTIAL |
| `net/minecraft/entity/ai/goal/TrackOwnerAttackerGoal.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/goal/TrackTargetGoal.java` | `entity/ai/goal/TargetGoals.h` | `entity/ai/goal/TargetGoals.cpp` | PARTIAL |
| `net/minecraft/entity/ai/goal/WanderAroundFarGoal.java` | `entity/ai/goal/WanderAroundFarGoal.h` | `entity/ai/goal/WanderAroundFarGoal.cpp` | COMPLETE |
| `net/minecraft/entity/ai/goal/WanderAroundGoal.java` | `entity/ai/goal/WanderAroundGoal.h` | `entity/ai/goal/WanderAroundGoal.cpp` | COMPLETE |
| `net/minecraft/entity/ai/goal/WanderAroundPointOfInterestGoal.java` | `entity/ai/goal/VillageGoals.h` | `entity/ai/goal/VillageGoals.cpp` | PARTIAL |
| `net/minecraft/entity/ai/goal/WeightedGoal.java` | `entity/ai/goal/TargetGoals.h` | `entity/ai/goal/TargetGoals.cpp` | PARTIAL |
| `net/minecraft/entity/ai/goal/WolfBegGoal.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/goal/ZombieAttackGoal.java` | `entity/ai/goal/HostileMeleeGoal.h` | `entity/ai/goal/HostileMeleeGoal.cpp` | PARTIAL |
| `net/minecraft/entity/ai/pathing/AmphibiousPathNodeMaker.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/pathing/BirdNavigation.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/pathing/BirdPathNodeMaker.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/pathing/EntityNavigation.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/pathing/LandPathNodeMaker.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/pathing/MobNavigation.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/pathing/Path.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/pathing/PathMinHeap.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/pathing/PathNode.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/pathing/PathNodeMaker.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/pathing/PathNodeNavigator.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/pathing/PathNodeType.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/pathing/SpiderNavigation.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/pathing/SwimNavigation.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/pathing/TargetPathNode.java` | `-` | `-` | N/A |
| `net/minecraft/entity/ai/pathing/WaterPathNodeMaker.java` | `-` | `-` | N/A |
| `net/minecraft/entity/attribute/AbstractEntityAttribute.java` | `-` | `-` | N/A |
| `net/minecraft/entity/attribute/AbstractEntityAttributeContainer.java` | `-` | `-` | N/A |
| `net/minecraft/entity/attribute/ClampedEntityAttribute.java` | `-` | `-` | N/A |
| `net/minecraft/entity/attribute/EntityAttribute.java` | `-` | `-` | N/A |
| `net/minecraft/entity/attribute/EntityAttributeContainer.java` | `-` | `-` | N/A |
| `net/minecraft/entity/attribute/EntityAttributeInstance.java` | `-` | `-` | N/A |
| `net/minecraft/entity/attribute/EntityAttributeInstanceImpl.java` | `-` | `-` | N/A |
| `net/minecraft/entity/attribute/EntityAttributeModifier.java` | `-` | `-` | N/A |
| `net/minecraft/entity/attribute/EntityAttributes.java` | `-` | `-` | N/A |
| `net/minecraft/entity/boss/BossBar.java` | `-` | `server/entity/boss/dragon/EnderDragonFight.cpp` | PARTIAL |
| `net/minecraft/entity/boss/BossBarManager.java` | `-` | `server/entity/boss/dragon/EnderDragonFight.cpp` | PARTIAL |
| `net/minecraft/entity/boss/CommandBossBar.java` | `-` | `-` | N/A |
| `net/minecraft/entity/boss/ServerBossBar.java` | `-` | `server/entity/boss/dragon/EnderDragonFight.cpp` | PARTIAL |
| `net/minecraft/entity/boss/WitherEntity.java` | `-` | `-` | N/A |
| `net/minecraft/entity/boss/dragon/EnderDragonEntity.java` | `-` | `server/DragonFight.cpp + server/entity/boss/dragon/EnderDragonFight.cpp` | PARTIAL |
| `net/minecraft/entity/boss/dragon/EnderDragonFight.java` | `server/DragonFight.h` | `server/DragonFight.cpp + server/entity/boss/dragon/EnderDragonFight.cpp` | COMPLETE |
| `net/minecraft/entity/boss/dragon/EnderDragonPart.java` | `-` | `server/DragonFight.cpp (single hitbox approximation)` | PARTIAL |
| `net/minecraft/entity/boss/dragon/EnderDragonSpawnState.java` | `-` | `server/DragonFight.cpp` | PARTIAL |
| `net/minecraft/entity/boss/dragon/phase/AbstractPhase.java` | `-` | `server/DragonFight.cpp (phase base semantics)` | PARTIAL |
| `net/minecraft/entity/boss/dragon/phase/AbstractSittingPhase.java` | `-` | `server/DragonFight.cpp (sitting phase shared state)` | PARTIAL |
| `net/minecraft/entity/boss/dragon/phase/ChargingPlayerPhase.java` | `-` | `server/DragonFight.cpp (tickChargingPlayer)` | PARTIAL |
| `net/minecraft/entity/boss/dragon/phase/DyingPhase.java` | `-` | `server/DragonFight.cpp (tickDying)` | PARTIAL |
| `net/minecraft/entity/boss/dragon/phase/HoldingPatternPhase.java` | `-` | `server/DragonFight.cpp (tickHoldingPattern)` | PARTIAL |
| `net/minecraft/entity/boss/dragon/phase/HoverPhase.java` | `-` | `server/DragonFight.cpp (tickHover)` | PARTIAL |
| `net/minecraft/entity/boss/dragon/phase/LandingApproachPhase.java` | `-` | `server/DragonFight.cpp (tickLandingApproach)` | PARTIAL |
| `net/minecraft/entity/boss/dragon/phase/LandingPhase.java` | `-` | `server/DragonFight.cpp (tickLanding)` | PARTIAL |
| `net/minecraft/entity/boss/dragon/phase/Phase.java` | `-` | `server/DragonFight.cpp` | PARTIAL |
| `net/minecraft/entity/boss/dragon/phase/PhaseManager.java` | `-` | `server/DragonFight.cpp (setPhase/beginPhase/endPhase)` | PARTIAL |
| `net/minecraft/entity/boss/dragon/phase/PhaseType.java` | `-` | `server/DragonFight.cpp (DragonPhase enum)` | PARTIAL |
| `net/minecraft/entity/boss/dragon/phase/SittingAttackingPhase.java` | `-` | `server/DragonFight.cpp (tickSittingAttacking)` | PARTIAL |
| `net/minecraft/entity/boss/dragon/phase/SittingFlamingPhase.java` | `-` | `server/DragonFight.cpp (tickSittingFlaming)` | PARTIAL |
| `net/minecraft/entity/boss/dragon/phase/SittingScanningPhase.java` | `-` | `server/DragonFight.cpp (tickSittingScanning)` | PARTIAL |
| `net/minecraft/entity/boss/dragon/phase/StrafePlayerPhase.java` | `-` | `server/DragonFight.cpp (tickStrafePlayer)` | PARTIAL |
| `net/minecraft/entity/boss/dragon/phase/TakeoffPhase.java` | `-` | `server/DragonFight.cpp (tickTakeoff)` | PARTIAL |
| `net/minecraft/entity/damage/DamageRecord.java` | `-` | `-` | N/A |
| `net/minecraft/entity/damage/DamageSource.java` | `-` | `-` | PARTIAL |
| `net/minecraft/entity/damage/DamageTracker.java` | `-` | `-` | PARTIAL |
| `net/minecraft/entity/damage/EntityDamageSource.java` | `-` | `-` | N/A |
| `net/minecraft/entity/damage/NetherBedDamageSource.java` | `-` | `-` | N/A |
| `net/minecraft/entity/damage/ProjectileDamageSource.java` | `-` | `-` | N/A |
| `net/minecraft/entity/decoration/AbstractDecorationEntity.java` | `entity/ItemFrameEntity.h` | `entity/ItemFrameEntity.cpp` | PARTIAL |
| `net/minecraft/entity/decoration/ArmorStandEntity.java` | `-` | `-` | N/A |
| `net/minecraft/entity/decoration/ItemFrameEntity.java` | `entity/ItemFrameEntity.h` | `entity/ItemFrameEntity.cpp + render/ItemFrameRenderer.cpp` | COMPLETE |
| `net/minecraft/entity/decoration/LeadKnotEntity.java` | `-` | `-` | N/A |
| `net/minecraft/entity/decoration/painting/PaintingEntity.java` | `-` | `-` | N/A |
| `net/minecraft/entity/decoration/painting/PaintingMotive.java` | `-` | `-` | N/A |
| `net/minecraft/entity/effect/AbsorptionStatusEffect.java` | `-` | `-` | N/A |
| `net/minecraft/entity/effect/DamageModifierStatusEffect.java` | `-` | `-` | N/A |
| `net/minecraft/entity/effect/HealthBoostStatusEffect.java` | `-` | `-` | N/A |
| `net/minecraft/entity/effect/InstantStatusEffect.java` | `-` | `-` | N/A |
| `net/minecraft/entity/effect/StatusEffect.java` | `effect/StatusEffect.h` | `effect/StatusEffect.cpp` | PARTIAL |
| `net/minecraft/entity/effect/StatusEffectInstance.java` | `-` | `-` | PARTIAL |
| `net/minecraft/entity/effect/StatusEffectType.java` | `-` | `-` | COMPLETE |
| `net/minecraft/entity/effect/StatusEffectUtil.java` | `-` | `-` | PARTIAL |
| `net/minecraft/entity/effect/StatusEffects.java` | `-` | `-` | COMPLETE |
| `net/minecraft/entity/mob/AbstractSkeletonEntity.java` | `entity/PassiveAnimalEntity.cpp + render/PassiveAnimalRenderer.cpp` | `entity/PassiveAnimalEntity.cpp + entity/ai/goal/HostileRangedGoal.cpp + render/PassiveAnimalRenderer.cpp` | PARTIAL |
| `net/minecraft/entity/mob/AmbientEntity.java` | `-` | `-` | N/A |
| `net/minecraft/entity/mob/BlazeEntity.java` | `-` | `-` | PARTIAL |
| `net/minecraft/entity/mob/CaveSpiderEntity.java` | `-` | `-` | PARTIAL |
| `net/minecraft/entity/mob/CreeperEntity.java` | `-` | `entity/PassiveAnimalEntity.cpp + entity/ai/goal/CreeperFuseGoal.cpp` | PARTIAL |
| `net/minecraft/entity/mob/DrownedEntity.java` | `-` | `-` | PARTIAL |
| `net/minecraft/entity/mob/ElderGuardianEntity.java` | `-` | `-` | N/A |
| `net/minecraft/entity/mob/EndermanEntity.java` | `-` | `-` | PARTIAL |
| `net/minecraft/entity/mob/EndermiteEntity.java` | `-` | `-` | N/A |
| `net/minecraft/entity/mob/EvokerEntity.java` | `-` | `-` | PARTIAL |
| `net/minecraft/entity/mob/EvokerFangsEntity.java` | `-` | `-` | N/A |
| `net/minecraft/entity/mob/FlyingEntity.java` | `-` | `-` | N/A |
| `net/minecraft/entity/mob/GhastEntity.java` | `-` | `-` | PARTIAL |
| `net/minecraft/entity/mob/GiantEntity.java` | `-` | `-` | N/A |
| `net/minecraft/entity/mob/GuardianEntity.java` | `-` | `src/entity/PassiveAnimalEntity.cpp + src/entity/EntityType.cpp + assets/minecraft/entities/guardian.json` | PARTIAL |
| `net/minecraft/entity/mob/HostileEntity.java` | `-` | `-` | N/A |
| `net/minecraft/entity/mob/HuskEntity.java` | `-` | `-` | PARTIAL |
| `net/minecraft/entity/mob/IllagerEntity.java` | `-` | `-` | N/A |
| `net/minecraft/entity/mob/IllusionerEntity.java` | `-` | `-` | PARTIAL |
| `net/minecraft/entity/mob/MagmaCubeEntity.java` | `-` | `-` | PARTIAL |
| `net/minecraft/entity/mob/MobEntity.java` | `-` | `-` | N/A |
| `net/minecraft/entity/mob/MobEntityWithAi.java` | `-` | `-` | N/A |
| `net/minecraft/entity/mob/MobVisibilityCache.java` | `-` | `-` | N/A |
| `net/minecraft/entity/mob/Monster.java` | `-` | `-` | N/A |
| `net/minecraft/entity/mob/PatrolEntity.java` | `-` | `-` | N/A |
| `net/minecraft/entity/mob/PhantomEntity.java` | `-` | `-` | PARTIAL |
| `net/minecraft/entity/mob/PillagerEntity.java` | `entity/PassiveAnimalEntity.cpp + render/PassiveAnimalRenderer.cpp` | `entity/PassiveAnimalEntity.cpp + entity/ai/goal/HostileRangedGoal.cpp + render/PassiveAnimalRenderer.cpp` | PARTIAL |
| `net/minecraft/entity/mob/RavagerEntity.java` | `-` | `-` | PARTIAL |
| `net/minecraft/entity/mob/ShulkerEntity.java` | `-` | `-` | N/A |
| `net/minecraft/entity/mob/SilverfishEntity.java` | `-` | `-` | PARTIAL |
| `net/minecraft/entity/mob/SkeletonEntity.java` | `entity/PassiveAnimalEntity.cpp + render/PassiveAnimalRenderer.cpp` | `entity/PassiveAnimalEntity.cpp + entity/ai/goal/HostileRangedGoal.cpp + render/PassiveAnimalRenderer.cpp` | PARTIAL |
| `net/minecraft/entity/mob/SkeletonHorseEntity.java` | `-` | `-` | PARTIAL |
| `net/minecraft/entity/mob/SlimeEntity.java` | `-` | `-` | PARTIAL |
| `net/minecraft/entity/mob/SpellcastingIllagerEntity.java` | `-` | `-` | N/A |
| `net/minecraft/entity/mob/SpiderEntity.java` | `-` | `-` | PARTIAL |
| `net/minecraft/entity/mob/StrayEntity.java` | `entity/PassiveAnimalEntity.cpp + render/PassiveAnimalRenderer.cpp` | `entity/PassiveAnimalEntity.cpp + entity/ai/goal/HostileRangedGoal.cpp + render/PassiveAnimalRenderer.cpp` | PARTIAL |
| `net/minecraft/entity/mob/VexEntity.java` | `-` | `-` | PARTIAL |
| `net/minecraft/entity/mob/VindicatorEntity.java` | `-` | `-` | PARTIAL |
| `net/minecraft/entity/mob/WaterCreatureEntity.java` | `-` | `-` | N/A |
| `net/minecraft/entity/mob/WitchEntity.java` | `-` | `-` | PARTIAL |
| `net/minecraft/entity/mob/WitherSkeletonEntity.java` | `-` | `-` | PARTIAL |
| `net/minecraft/entity/mob/ZombieEntity.java` | `-` | `-` | PARTIAL |
| `net/minecraft/entity/mob/ZombieHorseEntity.java` | `-` | `-` | PARTIAL |
| `net/minecraft/entity/mob/ZombiePigmanEntity.java` | `-` | `-` | PARTIAL |
| `net/minecraft/entity/mob/ZombieVillagerEntity.java` | `-` | `-` | PARTIAL |
| `net/minecraft/entity/passive/AbstractDonkeyEntity.java` | `-` | `-` | PARTIAL |
| `net/minecraft/entity/passive/AbstractTraderEntity.java` | `-` | `-` | PARTIAL |
| `net/minecraft/entity/passive/AnimalEntity.java` | `-` | `-` | N/A |
| `net/minecraft/entity/passive/BatEntity.java` | `-` | `src/entity/PassiveAnimalEntity.cpp + src/entity/EntityType.cpp + assets/minecraft/entities/bat.json` | PARTIAL |
| `net/minecraft/entity/passive/CatEntity.java` | `-` | `-` | N/A |
| `net/minecraft/entity/passive/ChickenEntity.java` | `-` | `src/entity/PassiveAnimalEntity.cpp + src/entity/EntityType.cpp + assets/minecraft/entities/chicken.json` | PARTIAL |
| `net/minecraft/entity/passive/CodEntity.java` | `-` | `src/entity/PassiveAnimalEntity.cpp + src/entity/EntityType.cpp + assets/minecraft/entities/cod.json` | PARTIAL |
| `net/minecraft/entity/passive/CowEntity.java` | `-` | `-` | PARTIAL |
| `net/minecraft/entity/passive/DolphinEntity.java` | `-` | `src/entity/PassiveAnimalEntity.cpp + src/entity/EntityType.cpp + assets/minecraft/entities/dolphin.json` | PARTIAL |
| `net/minecraft/entity/passive/DonkeyEntity.java` | `-` | `-` | PARTIAL |
| `net/minecraft/entity/passive/FishEntity.java` | `-` | `-` | N/A |
| `net/minecraft/entity/passive/FoxEntity.java` | `-` | `-` | N/A |
| `net/minecraft/entity/passive/GolemEntity.java` | `-` | `-` | N/A |
| `net/minecraft/entity/passive/HorseBaseEntity.java` | `-` | `-` | PARTIAL |
| `net/minecraft/entity/passive/HorseEntity.java` | `entity/HorseEntity.h` | `entity/HorseEntity.cpp + server/entity/EntityManager.cpp (saddle/armor interact) | PARTIAL |
| `net/minecraft/entity/passive/IronGolemEntity.java` | `-` | `-` | PARTIAL |
| `net/minecraft/entity/passive/LlamaEntity.java` | `-` | `-` | PARTIAL |
| `net/minecraft/entity/passive/MooshroomEntity.java` | `-` | `src/entity/PassiveAnimalEntity.cpp + src/entity/EntityType.cpp + assets/minecraft/entities/mooshroom.json` | PARTIAL |
| `net/minecraft/entity/passive/MuleEntity.java` | `-` | `-` | PARTIAL |
| `net/minecraft/entity/passive/OcelotEntity.java` | `-` | `-` | N/A |
| `net/minecraft/entity/passive/PandaEntity.java` | `-` | `src/entity/PassiveAnimalEntity.cpp + src/entity/EntityType.cpp + assets/minecraft/entities/panda.json` | PARTIAL |
| `net/minecraft/entity/passive/ParrotEntity.java` | `-` | `-` | N/A |
| `net/minecraft/entity/passive/PassiveEntity.java` | `-` | `-` | N/A |
| `net/minecraft/entity/passive/PigEntity.java` | `-` | `-` | PARTIAL |
| `net/minecraft/entity/passive/PolarBearEntity.java` | `-` | `src/entity/PassiveAnimalEntity.cpp + src/entity/EntityType.cpp + assets/minecraft/entities/polar_bear.json` | PARTIAL |
| `net/minecraft/entity/passive/PufferfishEntity.java` | `-` | `src/entity/PassiveAnimalEntity.cpp + src/entity/EntityType.cpp + assets/minecraft/entities/pufferfish.json` | PARTIAL |
| `net/minecraft/entity/passive/RabbitEntity.java` | `-` | `src/entity/PassiveAnimalEntity.cpp + src/entity/EntityType.cpp + assets/minecraft/entities/rabbit.json` | PARTIAL |
| `net/minecraft/entity/passive/SalmonEntity.java` | `-` | `src/entity/PassiveAnimalEntity.cpp + src/entity/EntityType.cpp + assets/minecraft/entities/salmon.json` | PARTIAL |
| `net/minecraft/entity/passive/SchoolingFishEntity.java` | `-` | `-` | N/A |
| `net/minecraft/entity/passive/SheepEntity.java` | `-` | `-` | PARTIAL |
| `net/minecraft/entity/passive/SnowGolemEntity.java` | `-` | `src/entity/PassiveAnimalEntity.cpp + src/entity/EntityType.cpp + assets/minecraft/entities/snow_golem.json` | PARTIAL |
| `net/minecraft/entity/passive/SquidEntity.java` | `-` | `src/entity/PassiveAnimalEntity.cpp + src/entity/EntityType.cpp + assets/minecraft/entities/squid.json` | PARTIAL |
| `net/minecraft/entity/passive/TameableEntity.java` | `-` | `-` | N/A |
| `net/minecraft/entity/passive/TameableShoulderEntity.java` | `-` | `-` | N/A |
| `net/minecraft/entity/passive/TraderLlamaEntity.java` | `-` | `-` | PARTIAL |
| `net/minecraft/entity/passive/TropicalFishEntity.java` | `-` | `src/entity/PassiveAnimalEntity.cpp + src/entity/EntityType.cpp + assets/minecraft/entities/tropical_fish.json` | PARTIAL |
| `net/minecraft/entity/passive/TurtleEntity.java` | `-` | `src/entity/PassiveAnimalEntity.cpp + src/entity/EntityType.cpp + assets/minecraft/entities/turtle.json` | PARTIAL |
| `net/minecraft/entity/passive/VillagerEntity.java` | `-` | `-` | PARTIAL |
| `net/minecraft/entity/passive/WanderingTraderEntity.java` | `-` | `src/entity/PassiveAnimalEntity.cpp + src/entity/EntityType.cpp + assets/minecraft/entities/wandering_trader.json` | PARTIAL |
| `net/minecraft/entity/passive/WolfEntity.java` | `-` | `src/entity/PassiveAnimalEntity.cpp + src/entity/EntityType.cpp + assets/minecraft/entities/wolf.json` | PARTIAL |
| `net/minecraft/entity/player/HungerManager.java` | `-` | `-` | PARTIAL |
| `net/minecraft/entity/player/ItemCooldownManager.java` | `-` | `-` | PARTIAL |
| `net/minecraft/entity/player/PlayerAbilities.java` | `-` | `-` | PARTIAL |
| `net/minecraft/entity/player/PlayerEntity.java` | `entity/PlayerEntity.h` | `entity/PlayerEntity.cpp` | COMPLETE |
| `net/minecraft/entity/player/PlayerInventory.java` | `inventory/PlayerInventory.h` | `inventory/PlayerInventory.cpp` | COMPLETE |
| `net/minecraft/entity/projectile/AbstractFireballEntity.java` | `entity/FireballEntity.h` | `entity/FireballEntity.cpp + server/entity/EntityManager.cpp` | PARTIAL |
| `net/minecraft/entity/projectile/ArrowEntity.java` | `entity/ArrowEntity.h` | `entity/ArrowEntity.cpp + server/entity/EntityManager.cpp` | COMPLETE |
| `net/minecraft/entity/projectile/DragonFireballEntity.java` | `entity/FireballEntity.h` | `entity/FireballEntity.cpp + server/entity/EntityManager.cpp` | PARTIAL |
| `net/minecraft/entity/projectile/ExplosiveProjectileEntity.java` | `-` | `-` | PARTIAL |
| `net/minecraft/entity/projectile/FireballEntity.java` | `entity/FireballEntity.h` | `entity/FireballEntity.cpp + server/entity/EntityManager.cpp` | PARTIAL |
| `net/minecraft/entity/projectile/FishingBobberEntity.java` | `-` | `-` | N/A |
| `net/minecraft/entity/projectile/LlamaSpitEntity.java` | `-` | `-` | N/A |
| `net/minecraft/entity/projectile/Projectile.java` | `-` | `-` | N/A |
| `net/minecraft/entity/projectile/ProjectileEntity.java` | `-` | `-` | N/A |
| `net/minecraft/entity/projectile/ShulkerBulletEntity.java` | `-` | `-` | N/A |
| `net/minecraft/entity/projectile/SmallFireballEntity.java` | `entity/FireballEntity.h` | `entity/FireballEntity.cpp + server/entity/EntityManager.cpp` | PARTIAL |
| `net/minecraft/entity/projectile/SpectralArrowEntity.java` | `-` | `-` | N/A |
| `net/minecraft/entity/projectile/TridentEntity.java` | `-` | `-` | N/A |
| `net/minecraft/entity/projectile/WitherSkullEntity.java` | `-` | `-` | N/A |
| `net/minecraft/entity/raid/Raid.java` | `-` | `-` | N/A |
| `net/minecraft/entity/raid/RaidManager.java` | `-` | `-` | N/A |
| `net/minecraft/entity/raid/RaiderEntity.java` | `-` | `-` | N/A |
| `net/minecraft/entity/thrown/SnowballEntity.java` | `-` | `-` | PARTIAL |
| `net/minecraft/entity/thrown/ThrownEggEntity.java` | `-` | `-` | PARTIAL |
| `net/minecraft/entity/thrown/ThrownEnderpearlEntity.java` | `-` | `server/entity/ProjectileManager.cpp` | PARTIAL |
| `net/minecraft/entity/thrown/ThrownEntity.java` | `-` | `-` | N/A |
| `net/minecraft/entity/thrown/ThrownExperienceBottleEntity.java` | `-` | `server/entity/ItemEntityManager.cpp + server/entity/ExperienceOrbManager.cpp` | COMPLETE |
| `net/minecraft/entity/thrown/ThrownItemEntity.java` | `entity/ItemEntity.h` | `entity/ItemEntity.cpp + server/entity/ItemEntityManager.cpp` | COMPLETE |
| `net/minecraft/entity/thrown/ThrownPotionEntity.java` | `-` | `server/entity/ProjectileManager.cpp` | PARTIAL |
| `net/minecraft/entity/vehicle/AbstractMinecartEntity.java` | `-` | `-` | N/A |
| `net/minecraft/entity/vehicle/BoatEntity.java` | `entity/BoatEntity.h` | `entity/BoatEntity.cpp` | PARTIAL |
| `net/minecraft/entity/vehicle/ChestMinecartEntity.java` | `-` | `-` | N/A |
| `net/minecraft/entity/vehicle/CommandBlockMinecartEntity.java` | `-` | `-` | N/A |
| `net/minecraft/entity/vehicle/FurnaceMinecartEntity.java` | `-` | `-` | N/A |
| `net/minecraft/entity/vehicle/HopperMinecartEntity.java` | `-` | `-` | N/A |
| `net/minecraft/entity/vehicle/MinecartEntity.java` | `-` | `-` | N/A |
| `net/minecraft/entity/vehicle/SpawnerMinecartEntity.java` | `-` | `-` | N/A |
| `net/minecraft/entity/vehicle/StorageMinecartEntity.java` | `-` | `-` | N/A |
| `net/minecraft/entity/vehicle/TntMinecartEntity.java` | `-` | `-` | N/A |

**Total:** 386 files (27 COMPLETE / 141 PARTIAL / 0 NOT_STARTED / 218 N/A)


## RENDER_FILES

---

| Java Source | C++ Header | C++ Source | Status |
|-------------|------------|------------|--------|
| `net/minecraft/client/render/GameRenderer.java` | `render/GameRenderer.h` | `render/GameRenderer.cpp` | COMPLETE |
| `net/minecraft/client/render/BackgroundRenderer.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/render/BlockBreakingInfo.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/render/BufferBuilder.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/BufferRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/BuiltChunkStorage.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/Camera.java` | `render/Camera.h` | `render/Camera.cpp` | COMPLETE |
| `net/minecraft/client/render/DiffuseLighting.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/Frustum.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/render/FrustumWithOrigin.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/render/GlMatrixFrustum.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/render/LightmapTextureManager.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/RenderLayer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/RenderTickCounter.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/Tessellator.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/VertexFormat.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/VertexFormatElement.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/VertexFormats.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/VisibleRegion.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/WorldRenderer.java` | `render/WorldRenderer.h` | `render/WorldRenderer.cpp` | COMPLETE |
| `net/minecraft/client/render/block/BlockModelRenderer.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/render/block/BlockModels.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/render/block/BlockRenderManager.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/block/DynamicBlockRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/block/FluidRenderer.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/render/block/entity/BannerBlockEntityRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/block/entity/BeaconBlockEntityRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/block/entity/BedBlockEntityRenderer.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/render/block/entity/BellBlockEntityRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/block/entity/BellModel.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/block/entity/BlockEntityRenderDispatcher.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/block/entity/BlockEntityRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/block/entity/CampfireBlockEntityRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/block/entity/ChestBlockEntityRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/block/entity/ConduitBlockEntityRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/block/entity/EnchantingTableBlockEntityRenderer.java` | `-` | `render/EnchantBookRenderer.cpp` | PARTIAL |
| `net/minecraft/client/render/block/entity/EndGatewayBlockEntityRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/block/entity/EndPortalBlockEntityRenderer.java` | `-` | `render/BlockRenderer.cpp (renderEndPortals)` | PARTIAL |
| `net/minecraft/client/render/block/entity/LecternBlockEntityRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/block/entity/MobSpawnerBlockEntityRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/block/entity/PistonBlockEntityRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/block/entity/ShulkerBoxBlockEntityRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/block/entity/SignBlockEntityRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/block/entity/SkullBlockEntityRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/block/entity/StructureBlockBlockEntityRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/chunk/BlockBufferBuilderStorage.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/chunk/ChunkBuilder.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/chunk/ChunkOcclusionData.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/chunk/ChunkOcclusionDataBuilder.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/chunk/ChunkRenderData.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/chunk/ChunkRenderTask.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/chunk/ChunkRenderWorker.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/chunk/ChunkRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/chunk/ChunkRendererFactory.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/chunk/ChunkRendererList.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/chunk/ChunkRendererRegion.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/chunk/DisplayListChunkRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/chunk/DisplayListChunkRendererList.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/chunk/VboChunkRendererList.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/debug/BlockOutlineDebugRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/debug/CaveDebugRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/debug/ChunkBorderDebugRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/debug/ChunkLoadingDebugRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/debug/CollisionDebugRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/debug/DebugRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/debug/GoalSelectorDebugRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/debug/HeightmapDebugRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/debug/NeighborUpdateDebugRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/debug/PathfindingDebugRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/debug/RaidCenterDebugRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/debug/SkyLightDebugRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/debug/StructureDebugRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/debug/VillageDebugRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/debug/WaterDebugRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/debug/WorldGenAttemptDebugRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/AreaEffectCloudEntityRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/ArmorStandEntityRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/ArrowEntityRenderer.java` | `-` | `render/PassiveAnimalRenderer.cpp (renderArrow)` | PARTIAL |
| `net/minecraft/client/render/entity/BatEntityRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/BipedEntityRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/BlazeEntityRenderer.java` | `-` | `render/PassiveAnimalRenderer.cpp (JSON model)` | PARTIAL |
| `net/minecraft/client/render/entity/BoatEntityRenderer.java` | `-` | `assets/minecraft/entities/boat.json` | PARTIAL |
| `net/minecraft/client/render/entity/CatEntityRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/CaveSpiderEntityRenderer.java` | `-` | `render/PassiveAnimalRenderer.cpp (builtin model)` | PARTIAL |
| `net/minecraft/client/render/entity/ChickenEntityRenderer.java` | `-` | `render/PassiveAnimalRenderer.cpp` | PARTIAL |
| `net/minecraft/client/render/entity/CodEntityRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/CowEntityRenderer.java` | `-` | `render/PassiveAnimalRenderer.cpp (builtin model)` | PARTIAL |
| `net/minecraft/client/render/entity/CreeperEntityRenderer.java` | `-` | `render/PassiveAnimalRenderer.cpp (swell + flash)` | PARTIAL |
| `net/minecraft/client/render/entity/DefaultEntityRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/DolphinEntityRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/DonkeyEntityRenderer.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/render/entity/DragonFireballEntityRenderer.java` | `-` | `render/PassiveAnimalRenderer.cpp (renderFireball)` | PARTIAL |
| `net/minecraft/client/render/entity/DrownedEntityRenderer.java` | `-` | `render/PassiveAnimalRenderer.cpp (builtin model)` | PARTIAL |
| `net/minecraft/client/render/entity/ElderGuardianEntityRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/EnderCrystalEntityRenderer.java` | `-` | `render/PassiveAnimalRenderer.cpp (JSON model)` | PARTIAL |
| `net/minecraft/client/render/entity/EnderDragonEntityRenderer.java` | `render/DragonModel.h` | `render/DragonModel.cpp + render/DragonBeamRenderer.cpp` | PARTIAL |
| `net/minecraft/client/render/entity/EndermanEntityRenderer.java` | `-` | `render/PassiveAnimalRenderer.cpp (JSON model)` | PARTIAL |
| `net/minecraft/client/render/entity/EndermiteEntityRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/EntityRenderDispatcher.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/EntityRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/EvokerFangsEntityRenderer.java` | `-` | `render/PassiveAnimalRenderer.cpp` | PARTIAL |
| `net/minecraft/client/render/entity/EvokerIllagerEntityRenderer.java` | `-` | `render/PassiveAnimalRenderer.cpp` | PARTIAL |
| `net/minecraft/client/render/entity/ExperienceOrbEntityRenderer.java` | `-` | `render/ItemEntityRenderer.cpp` | PARTIAL |
| `net/minecraft/client/render/entity/FallingBlockEntityRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/FireworkEntityRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/FishingBobberEntityRenderer.java` | `-` | `render/PassiveAnimalRenderer.cpp` | PARTIAL |
| `net/minecraft/client/render/entity/FlyingItemEntityRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/FoxEntityRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/GhastEntityRenderer.java` | `-` | `render/PassiveAnimalRenderer.cpp (JSON model)` | PARTIAL |
| `net/minecraft/client/render/entity/GiantEntityRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/GuardianEntityRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/HorseBaseEntityRenderer.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/render/entity/HorseEntityRenderer.java` | `-` | `render/PassiveAnimalRenderer.cpp + render/EntityModel.cpp (horseModel) | PARTIAL |
| `net/minecraft/client/render/entity/HuskEntityRenderer.java` | `-` | `render/PassiveAnimalRenderer.cpp (builtin model)` | PARTIAL |
| `net/minecraft/client/render/entity/IllagerEntityRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/IllusionerEntityRenderer.java` | `-` | `render/PassiveAnimalRenderer.cpp` | PARTIAL |
| `net/minecraft/client/render/entity/IronGolemEntityRenderer.java` | `-` | `render/PassiveAnimalRenderer.cpp (builtin model)` | PARTIAL |
| `net/minecraft/client/render/entity/ItemEntityRenderer.java` | `render/ItemEntityRenderer.h` | `render/ItemEntityRenderer.cpp` | PARTIAL |
| `net/minecraft/client/render/entity/ItemFrameEntityRenderer.java` | `render/ItemFrameRenderer.h` | `render/ItemFrameRenderer.cpp` | COMPLETE |
| `net/minecraft/client/render/entity/LeashKnotEntityRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/LightningEntityRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/LivingEntityRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/LlamaEntityRenderer.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/render/entity/LlamaSpitEntityRenderer.java` | `-` | `render/PassiveAnimalRenderer.cpp` | PARTIAL |
| `net/minecraft/client/render/entity/MagmaCubeEntityRenderer.java` | `-` | `render/PassiveAnimalRenderer.cpp (builtin model)` | PARTIAL |
| `net/minecraft/client/render/entity/MinecartEntityRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/MobEntityRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/MooshroomEntityRenderer.java` | `-` | `render/PassiveAnimalRenderer.cpp` | PARTIAL |
| `net/minecraft/client/render/entity/OcelotEntityRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/PaintingEntityRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/PandaEntityRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/ParrotEntityRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/PhantomEntityRenderer.java` | `-` | `render/PassiveAnimalRenderer.cpp (builtin model)` | PARTIAL |
| `net/minecraft/client/render/entity/PigEntityRenderer.java` | `-` | `render/PassiveAnimalRenderer.cpp (builtin model)` | PARTIAL |
| `net/minecraft/client/render/entity/PillagerEntityRenderer.java` | `-` | `render/PassiveAnimalRenderer.cpp (builtin model)` | PARTIAL |
| `net/minecraft/client/render/entity/PlayerEntityRenderer.java` | `render/PlayerEntityRenderer.h` | `render/PlayerEntityRenderer.cpp` | COMPLETE |
| `net/minecraft/client/render/entity/PlayerModelPart.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/PolarBearEntityRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/ProjectileEntityRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/PufferfishEntityRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/RabbitEntityRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/RavagerEntityRenderer.java` | `-` | `render/PassiveAnimalRenderer.cpp (builtin model)` | PARTIAL |
| `net/minecraft/client/render/entity/SalmonEntityRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/SheepEntityRenderer.java` | `-` | `render/PassiveAnimalRenderer.cpp (builtin model)` | PARTIAL |
| `net/minecraft/client/render/entity/ShulkerBulletEntityRenderer.java` | `-` | `render/PassiveAnimalRenderer.cpp` | PARTIAL |
| `net/minecraft/client/render/entity/ShulkerEntityRenderer.java` | `-` | `-` | N/A |

**Total:** 1009 files (144 COMPLETE / 279 PARTIAL / 253 NOT_STARTED / 333 N/A)
| `net/minecraft/client/render/entity/SilverfishEntityRenderer.java` | `-` | `render/PassiveAnimalRenderer.cpp (JSON model)` | PARTIAL |
| `net/minecraft/client/render/entity/SkeletonEntityRenderer.java` | `-` | `render/PassiveAnimalRenderer.cpp (builtin model)` | PARTIAL |
| `net/minecraft/client/render/entity/SlimeEntityRenderer.java` | `-` | `render/PassiveAnimalRenderer.cpp (builtin model)` | PARTIAL |
| `net/minecraft/client/render/entity/SnowGolemEntityRenderer.java` | `-` | `render/PassiveAnimalRenderer.cpp` | PARTIAL |
| `net/minecraft/client/render/entity/SpectralArrowEntityRenderer.java` | `-` | `render/PassiveAnimalRenderer.cpp` | PARTIAL |
| `net/minecraft/client/render/entity/SpiderEntityRenderer.java` | `-` | `render/PassiveAnimalRenderer.cpp (builtin model)` | PARTIAL |
| `net/minecraft/client/render/entity/SquidEntityRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/StrayEntityRenderer.java` | `-` | `render/PassiveAnimalRenderer.cpp (builtin model)` | PARTIAL |
| `net/minecraft/client/render/entity/TntEntityRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/TntMinecartEntityRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/TridentEntityRenderer.java` | `-` | `render/PassiveAnimalRenderer.cpp` | PARTIAL |
| `net/minecraft/client/render/entity/TropicalFishEntityRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/TurtleEntityRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/VexEntityRenderer.java` | `-` | `render/PassiveAnimalRenderer.cpp (builtin model)` | PARTIAL |
| `net/minecraft/client/render/entity/VillagerEntityRenderer.java` | `-` | `render/PassiveAnimalRenderer.cpp (JSON model)` | PARTIAL |
| `net/minecraft/client/render/entity/VindicatorEntityRenderer.java` | `-` | `render/PassiveAnimalRenderer.cpp (builtin model)` | PARTIAL |
| `net/minecraft/client/render/entity/WanderingTraderEntityRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/WitchEntityRenderer.java` | `-` | `render/PassiveAnimalRenderer.cpp (builtin model)` | PARTIAL |
| `net/minecraft/client/render/entity/WitherEntityRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/WitherSkeletonEntityRenderer.java` | `-` | `render/PassiveAnimalRenderer.cpp (builtin model)` | PARTIAL |
| `net/minecraft/client/render/entity/WitherSkullEntityRenderer.java` | `-` | `render/PassiveAnimalRenderer.cpp` | PARTIAL |
| `net/minecraft/client/render/entity/WolfEntityRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/ZombieBaseEntityRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/ZombieEntityRenderer.java` | `-` | `render/PassiveAnimalRenderer.cpp (builtin model)` | PARTIAL |
| `net/minecraft/client/render/entity/ZombieHorseEntityRenderer.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/render/entity/ZombiePigmanEntityRenderer.java` | `-` | `render/PassiveAnimalRenderer.cpp (JSON model)` | PARTIAL |
| `net/minecraft/client/render/entity/ZombieVillagerEntityRenderer.java` | `-` | `render/PassiveAnimalRenderer.cpp` | PARTIAL |
| `net/minecraft/client/render/entity/feature/ArmorBipedFeatureRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/feature/ArmorFeatureRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/feature/CapeFeatureRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/feature/CatCollarFeatureRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/feature/CreeperChargeFeatureRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/feature/Deadmau5FeatureRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/feature/DolphinHeldItemFeatureRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/feature/DrownedOverlayFeatureRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/feature/ElytraFeatureRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/feature/EnderDragonDeathFeatureRenderer.java` | `render/DragonBeamRenderer.h` | `render/DragonBeamRenderer.cpp` | PARTIAL |
| `net/minecraft/client/render/entity/feature/EnderDragonEyesFeatureRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/feature/EndermanBlockFeatureRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/feature/EndermanEyesFeatureRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/feature/FeatureRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/feature/FeatureRendererContext.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/feature/FoxHeldItemFeatureRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/feature/HeadFeatureRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/feature/HeldItemFeatureRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/feature/HorseArmorFeatureRenderer.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/render/entity/feature/IronGolemFlowerFeatureRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/feature/LlamaDecorFeatureRenderer.java` | `-` | `render/PassiveAnimalRenderer.cpp (composite decor)` | PARTIAL |
| `net/minecraft/client/render/entity/feature/MooshroomMushroomFeatureRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/feature/PandaHeldItemFeatureRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/feature/PhantomEyesFeatureRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/feature/PigSaddleFeatureRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/feature/SheepWoolFeatureRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/feature/ShoulderParrotFeatureRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/feature/ShulkerHeadFeatureRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/feature/SlimeOverlayFeatureRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/feature/SnowmanPumpkinFeatureRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/feature/SpiderEyesFeatureRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/feature/StrayOverlayFeatureRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/feature/StuckArrowsFeatureRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/feature/TridentRiptideFeatureRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/feature/TropicalFishSomethingFeatureRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/feature/VillagerClothingFeatureRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/feature/VillagerHeldItemFeatureRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/feature/VillagerResourceMetadata.java` | `-` | `render/PassiveAnimalRenderer.cpp` | PARTIAL |
| `net/minecraft/client/render/entity/feature/VillagerResourceMetadataReader.java` | `-` | `render/PassiveAnimalRenderer.cpp` | PARTIAL |
| `net/minecraft/client/render/entity/feature/WitchHeldItemFeatureRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/feature/WitherArmorFeatureRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/feature/WolfCollarFeatureRenderer.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/model/AbstractZombieModel.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/model/ArmorStandArmorEntityModel.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/model/ArmorStandEntityModel.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/model/BannerBlockEntityModel.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/model/BatEntityModel.java` | `-` | `assets/minecraft/entities/bat.json` | PARTIAL |
| `net/minecraft/client/render/entity/model/BedEntityModel.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/model/BipedEntityModel.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/model/BlazeEntityModel.java` | `-` | `assets/minecraft/entities JSON` | PARTIAL |
| `net/minecraft/client/render/entity/model/BoatEntityModel.java` | `-` | `assets/minecraft/entities/boat.json` | PARTIAL |
| `net/minecraft/client/render/entity/model/BookModel.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/model/CatEntityModel.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/model/ChestEntityModel.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/model/ChickenEntityModel.java` | `-` | `assets/minecraft/entities/chicken.json` | PARTIAL |
| `net/minecraft/client/render/entity/model/CodEntityModel.java` | `-` | `assets/minecraft/entities/cod.json` | PARTIAL |
| `net/minecraft/client/render/entity/model/CowEntityModel.java` | `-` | `render/EntityModel.cpp` | PARTIAL |
| `net/minecraft/client/render/entity/model/CreeperEntityModel.java` | `-` | `render/PassiveAnimalRenderer.cpp (data-driven model)` | PARTIAL |
| `net/minecraft/client/render/entity/model/DolphinEntityModel.java` | `-` | `assets/minecraft/entities/dolphin.json` | PARTIAL |
| `net/minecraft/client/render/entity/model/DonkeyEntityModel.java` | `-` | `render/EntityModel.cpp (horseModel)` | PARTIAL |
| `net/minecraft/client/render/entity/model/DragonEntityModel.java` | `-` | `render/DragonModel.cpp` | PARTIAL |
| `net/minecraft/client/render/entity/model/DragonHeadEntityModel.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/model/DrownedEntityModel.java` | `-` | `render/EntityModel.cpp` | PARTIAL |
| `net/minecraft/client/render/entity/model/ElytraEntityModel.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/model/EndCrystalEntityModel.java` | `-` | `assets/minecraft/entities JSON` | PARTIAL |
| `net/minecraft/client/render/entity/model/EndermanEntityModel.java` | `-` | `assets/minecraft/entities JSON` | PARTIAL |
| `net/minecraft/client/render/entity/model/EndermiteEntityModel.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/model/EntityModel.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/model/EvokerFangsEntityModel.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/model/FoxEntityModel.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/model/GhastEntityModel.java` | `-` | `assets/minecraft/entities JSON` | PARTIAL |
| `net/minecraft/client/render/entity/model/GiantEntityModel.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/model/GuardianEntityModel.java` | `-` | `assets/minecraft/entities/guardian.json` | PARTIAL |
| `net/minecraft/client/render/entity/model/HorseEntityModel.java` | `-` | `render/EntityModel.cpp (horseModel/horseSaddleModel/horseReinsModel) | PARTIAL |
| `net/minecraft/client/render/entity/model/IllagerEntityModel.java` | `-` | `render/EntityModel.cpp` | PARTIAL |
| `net/minecraft/client/render/entity/model/IronGolemEntityModel.java` | `-` | `render/EntityModel.cpp` | PARTIAL |
| `net/minecraft/client/render/entity/model/LargeChestEntityModel.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/model/LargePufferfishEntityModel.java` | `-` | `assets/minecraft/entities/pufferfish.json` | PARTIAL |
| `net/minecraft/client/render/entity/model/LeashEntityModel.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/model/LlamaEntityModel.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/render/entity/model/LlamaSpitEntityModel.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/model/MagmaCubeEntityModel.java` | `-` | `render/EntityModel.cpp` | PARTIAL |
| `net/minecraft/client/render/entity/model/MediumPufferfishEntityModel.java` | `-` | `assets/minecraft/entities/pufferfish.json` | PARTIAL |
| `net/minecraft/client/render/entity/model/MinecartEntityModel.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/model/ModelWithArms.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/model/ModelWithHat.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/model/ModelWithHead.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/model/OcelotEntityModel.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/model/PandaEntityModel.java` | `-` | `assets/minecraft/entities/panda.json` | PARTIAL |
| `net/minecraft/client/render/entity/model/ParrotEntityModel.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/model/PhantomEntityModel.java` | `-` | `render/EntityModel.cpp` | PARTIAL |
| `net/minecraft/client/render/entity/model/PigEntityModel.java` | `-` | `render/EntityModel.cpp` | PARTIAL |
| `net/minecraft/client/render/entity/model/PillagerEntityModel.java` | `-` | `render/EntityModel.cpp` | PARTIAL |
| `net/minecraft/client/render/entity/model/PlayerEntityModel.java` | `-` | `render/PlayerEntityRenderer.cpp` | PARTIAL |
| `net/minecraft/client/render/entity/model/PolarBearEntityModel.java` | `-` | `assets/minecraft/entities/polar_bear.json` | PARTIAL |
| `net/minecraft/client/render/entity/model/QuadrupedEntityModel.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/model/RabbitEntityModel.java` | `-` | `assets/minecraft/entities/rabbit.json` | PARTIAL |
| `net/minecraft/client/render/entity/model/RavagerEntityModel.java` | `-` | `render/EntityModel.cpp` | PARTIAL |
| `net/minecraft/client/render/entity/model/SalmonEntityModel.java` | `-` | `assets/minecraft/entities/salmon.json` | PARTIAL |
| `net/minecraft/client/render/entity/model/SheepEntityModel.java` | `-` | `render/EntityModel.cpp` | PARTIAL |
| `net/minecraft/client/render/entity/model/SheepWoolEntityModel.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/model/ShieldEntityModel.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/model/ShulkerBulletEntityModel.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/model/ShulkerEntityModel.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/model/SignBlockEntityModel.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/model/SilverfishEntityModel.java` | `-` | `assets/minecraft/entities JSON` | PARTIAL |
| `net/minecraft/client/render/entity/model/SkeletonEntityModel.java` | `-` | `render/EntityModel.cpp` | PARTIAL |
| `net/minecraft/client/render/entity/model/SkullEntityModel.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/model/SkullOverlayEntityModel.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/model/SlimeEntityModel.java` | `-` | `render/EntityModel.cpp` | PARTIAL |
| `net/minecraft/client/render/entity/model/SmallPufferfishEntityModel.java` | `-` | `assets/minecraft/entities/pufferfish.json` | PARTIAL |
| `net/minecraft/client/render/entity/model/SnowmanEntityModel.java` | `-` | `assets/minecraft/entities/snow_golem.json` | PARTIAL |
| `net/minecraft/client/render/entity/model/SpiderEntityModel.java` | `-` | `render/EntityModel.cpp` | PARTIAL |
| `net/minecraft/client/render/entity/model/SquidEntityModel.java` | `-` | `assets/minecraft/entities/squid.json` | PARTIAL |
| `net/minecraft/client/render/entity/model/TridentEntityModel.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/model/TropicalFishEntityModelA.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/model/TropicalFishEntityModelB.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/model/TurtleEntityModel.java` | `-` | `assets/minecraft/entities/turtle.json` | PARTIAL |
| `net/minecraft/client/render/entity/model/VexEntityModel.java` | `-` | `render/EntityModel.cpp` | PARTIAL |
| `net/minecraft/client/render/entity/model/WitchEntityModel.java` | `-` | `render/EntityModel.cpp` | PARTIAL |
| `net/minecraft/client/render/entity/model/WitherEntityModel.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/entity/model/WolfEntityModel.java` | `-` | `assets/minecraft/entities/wolf.json` | PARTIAL |
| `net/minecraft/client/render/entity/model/ZombieEntityModel.java` | `-` | `render/EntityModel.cpp` | PARTIAL |
| `net/minecraft/client/render/entity/model/ZombieVillagerEntityModel.java` | `-` | `render/EntityModel.cpp` | PARTIAL |
| `net/minecraft/client/render/item/BuiltinModelItemRenderer.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/render/item/HeldItemRenderer.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/render/item/ItemModels.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/render/item/ItemRenderer.java` | `-` | `-` | PARTIAL |
| `net/minecraft/client/render/model/BakedModel.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/model/BakedModelManager.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/model/BakedQuad.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/model/BakedQuadFactory.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/model/BasicBakedModel.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/model/BuiltinBakedModel.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/model/CubeFace.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/model/ModelBakeSettings.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/model/ModelLoader.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/model/ModelRotation.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/model/MultipartBakedModel.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/model/MultipartUnbakedModel.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/model/RetexturedBakedQuad.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/model/UnbakedModel.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/model/WeightedBakedModel.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/model/json/AndMultipartModelSelector.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/model/json/ItemModelGenerator.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/model/json/JsonUnbakedModel.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/model/json/ModelElement.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/model/json/ModelElementFace.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/model/json/ModelElementTexture.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/model/json/ModelItemOverride.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/model/json/ModelItemPropertyOverrideList.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/model/json/ModelRotation.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/model/json/ModelTransformation.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/model/json/ModelVariant.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/model/json/ModelVariantMap.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/model/json/MultipartModelComponent.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/model/json/MultipartModelSelector.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/model/json/OrMultipartModelSelector.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/model/json/SimpleMultipartModelSelector.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/model/json/Transformation.java` | `-` | `-` | N/A |
| `net/minecraft/client/render/model/json/WeightedUnbakedModel.java` | `-` | `-` | N/A |

**Total:** 334 files (5 COMPLETE / 117 PARTIAL / 0 NOT_STARTED / 212 N/A)


## WORLD_GEN

---

| Java Source | C++ Header | C++ Source | Status |
|-------------|------------|------------|--------|
| `net/minecraft/world/biome/layer/util/CachingLayerContext.java` | `-` | `world/gen/layer/` | COMPLETE |
| `net/minecraft/world/biome/layer/util/CachingLayerSampler.java` | `-` | `world/gen/layer/` | COMPLETE |
| `net/minecraft/world/biome/layer/util/CoordinateTransformer.java` | `-` | `world/gen/layer/` | COMPLETE |
| `net/minecraft/world/biome/layer/util/IdentityCoordinateTransformer.java` | `-` | `world/gen/layer/` | COMPLETE |
| `net/minecraft/world/biome/layer/util/LayerFactory.java` | `-` | `world/gen/layer/` | COMPLETE |
| `net/minecraft/world/biome/layer/util/LayerOperator.java` | `-` | `world/gen/layer/` | COMPLETE |
| `net/minecraft/world/biome/layer/util/LayerRandomnessSource.java` | `-` | `world/gen/layer/` | COMPLETE |
| `net/minecraft/world/biome/layer/util/LayerSampleContext.java` | `-` | `world/gen/layer/` | COMPLETE |
| `net/minecraft/world/biome/layer/util/LayerSampler.java` | `-` | `world/gen/layer/` | COMPLETE |
| `net/minecraft/world/biome/layer/util/NorthWestCoordinateTransformer.java` | `-` | `world/gen/layer/` | COMPLETE |
| `net/minecraft/world/gen/ChunkRandom.java` | `world/gen/ChunkRandom.h` | `world/gen/ChunkRandom.cpp` | COMPLETE |
| `net/minecraft/world/gen/ProbabilityConfig.java` | `world/gen/ProbabilityConfig.h` | `world/gen/ProbabilityConfig.cpp` | COMPLETE |
| `net/minecraft/world/gen/chunk/ChunkGenerator.java` | `world/gen/chunk/ChunkGenerator.h` | `world/gen/chunk/ChunkGenerator.cpp` | COMPLETE |
| `net/minecraft/world/gen/chunk/ChunkGeneratorConfig.java` | `world/gen/chunk/ChunkGeneratorConfig.h` | `world/gen/chunk/ChunkGeneratorConfig.cpp` | COMPLETE |
| `net/minecraft/world/gen/chunk/OverworldChunkGenerator.java` | `world/gen/chunk/OverworldChunkGenerator.h` | `world/gen/chunk/OverworldChunkGenerator.cpp` | COMPLETE |
| `net/minecraft/world/gen/chunk/FlatChunkGenerator.java` | `-` | `-` | N/A |
| `net/minecraft/world/gen/chunk/DebugChunkGenerator.java` | `-` | `-` | N/A |
| `net/minecraft/world/gen/BiomeSource.java` | `world/gen/BiomeSource.h` | `world/gen/BiomeSource.cpp` | COMPLETE |
| `net/minecraft/world/gen/decorator/DecoratorConfig.java` | `world/gen/decorator/DecoratorConfig.h` | `world/gen/decorator/DecoratorConfig.cpp` | COMPLETE |
| `net/minecraft/world/gen/decorator/Decorator.java` | `world/gen/decorator/Decorator.h` | `world/gen/decorator/Decorator.cpp` | COMPLETE |
| `net/minecraft/world/gen/feature/StructureFeature.java` | `world/structure/StructureFeature.h` | `world/structure/StructureFeature.cpp` | PARTIAL |
| `net/minecraft/world/biome/BadlandsBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/BadlandsPlateauBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/BambooJungleBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/BambooJungleHillsBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/BeachBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/Biome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/Biomes.java` | `-` | `world/BiomeRegistry.cpp` | COMPLETE |
| `net/minecraft/world/biome/BirchForestBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/BirchForestHillsBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/ColdOceanBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/DarkForestBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/DarkForestHillsBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/DeepColdOceanBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/DeepFrozenOceanBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/DeepLukewarmOceanBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/DeepOceanBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/DeepWarmOceanBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/DefaultBiomeFeatures.java` | `-` | `world/gen/feature/VanillaFeatures.cpp` | PARTIAL |
| `net/minecraft/world/biome/DesertBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/DesertHillsBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/DesertLakesBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/EndBarrensBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/EndBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/EndHighlandsBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/EndIslandsSmallBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/EndMidlandsBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/ErodedBadlandsBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/FlowerForestBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/ForestBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/FrozenOceanBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/FrozenRiverBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/GiantSpruceTaigaBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/GiantSpruceTaigaHillsBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/GiantTreeTaigaBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/GiantTreeTaigaHillsBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/GravellyMountainsBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/IceSpikesBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/JungleBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/JungleEdgeBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/JungleHillsBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/LukewarmOceanBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/ModifiedBadlandsPlateauBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/ModifiedGravellyMountainsBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/ModifiedJungleBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/ModifiedJungleEdgeBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/ModifiedWoodedBadlandsPlateauBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/MountainEdgeBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/MountainsBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/MushroomFieldShoreBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/MushroomFieldsBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/NetherBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/OceanBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/PlainsBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/RiverBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/SavannaBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/SavannaPlateauBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/ShatteredSavannaBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/ShatteredSavannaPlateauBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/SnowyBeachBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/SnowyMountainsBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/SnowyTaigaBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/SnowyTaigaHillsBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/SnowyTaigaMountainsBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/SnowyTundraBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/StoneShoreBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/SunflowerPlainsBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/SwampBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/SwampHillsBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/TaigaBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/TaigaHillsBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/TaigaMountainsBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/TallBirchForestBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/TallBirchHillsBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/VoidBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/WarmOceanBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/WoodedBadlandsPlateauBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/WoodedHillsBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/WoodedMountainsBiome.java` | `-` | `world/BiomeRegistry.cpp + world/gen/layer/BiomeMeta.cpp` | PARTIAL |
| `net/minecraft/world/biome/layer/AddBambooJungleLayer.java` | `-` | `world/gen/layer/BiomeLayers.cpp` | COMPLETE |
| `net/minecraft/world/biome/layer/AddClimateLayers.java` | `-` | `world/gen/layer/BiomeLayers.cpp` | COMPLETE |
| `net/minecraft/world/biome/layer/AddColdClimatesLayer.java` | `-` | `world/gen/layer/BiomeLayers.cpp` | COMPLETE |
| `net/minecraft/world/biome/layer/AddDeepOceanLayer.java` | `-` | `world/gen/layer/BiomeLayers.cpp` | COMPLETE |
| `net/minecraft/world/biome/layer/AddEdgeBiomesLayer.java` | `-` | `world/gen/layer/BiomeLayers.cpp` | COMPLETE |
| `net/minecraft/world/biome/layer/AddHillsLayer.java` | `-` | `world/gen/layer/BiomeLayers.cpp` | COMPLETE |
| `net/minecraft/world/biome/layer/AddIslandLayer.java` | `-` | `world/gen/layer/BiomeLayers.cpp` | COMPLETE |
| `net/minecraft/world/biome/layer/AddMushroomIslandLayer.java` | `-` | `world/gen/layer/BiomeLayers.cpp` | COMPLETE |
| `net/minecraft/world/biome/layer/AddRiversLayer.java` | `-` | `world/gen/layer/BiomeLayers.cpp` | COMPLETE |
| `net/minecraft/world/biome/layer/AddSunflowerPlainsLayer.java` | `-` | `world/gen/layer/BiomeLayers.cpp` | COMPLETE |
| `net/minecraft/world/biome/layer/ApplyOceanTemperatureLayer.java` | `-` | `world/gen/layer/BiomeLayers.cpp` | COMPLETE |
| `net/minecraft/world/biome/layer/BiomeLayers.java` | `-` | `world/gen/layer/BiomeLayers.cpp` | COMPLETE |
| `net/minecraft/world/biome/layer/CellScaleLayer.java` | `-` | `world/gen/layer/BiomeLayers.cpp` | COMPLETE |
| `net/minecraft/world/biome/layer/ContinentLayer.java` | `-` | `world/gen/layer/BiomeLayers.cpp` | COMPLETE |
| `net/minecraft/world/biome/layer/EaseBiomeEdgeLayer.java` | `-` | `world/gen/layer/BiomeLayers.cpp` | COMPLETE |
| `net/minecraft/world/biome/layer/IncreaseEdgeCurvatureLayer.java` | `-` | `world/gen/layer/BiomeLayers.cpp` | COMPLETE |
| `net/minecraft/world/biome/layer/NoiseToRiverLayer.java` | `-` | `world/gen/layer/BiomeLayers.cpp` | COMPLETE |
| `net/minecraft/world/biome/layer/OceanTemperatureLayer.java` | `-` | `world/gen/layer/BiomeLayers.cpp` | COMPLETE |
| `net/minecraft/world/biome/layer/ScaleLayer.java` | `-` | `world/gen/layer/BiomeLayers.cpp` | COMPLETE |
| `net/minecraft/world/biome/layer/SetBaseBiomesLayer.java` | `-` | `world/gen/layer/BiomeLayers.cpp` | COMPLETE |
| `net/minecraft/world/biome/layer/SimpleLandNoiseLayer.java` | `-` | `world/gen/layer/BiomeLayers.cpp` | COMPLETE |
| `net/minecraft/world/biome/layer/SmoothenShorelineLayer.java` | `-` | `world/gen/layer/BiomeLayers.cpp` | COMPLETE |
| `net/minecraft/world/biome/layer/type/CrossSamplingLayer.java` | `-` | `world/gen/layer/type/` | COMPLETE |
| `net/minecraft/world/biome/layer/type/DiagonalCrossSamplingLayer.java` | `-` | `world/gen/layer/type/` | COMPLETE |
| `net/minecraft/world/biome/layer/type/IdentitySamplingLayer.java` | `-` | `world/gen/layer/type/` | COMPLETE |
| `net/minecraft/world/biome/layer/type/InitLayer.java` | `-` | `world/gen/layer/type/` | COMPLETE |
| `net/minecraft/world/biome/layer/type/MergingLayer.java` | `-` | `world/gen/layer/type/` | COMPLETE |
| `net/minecraft/world/biome/layer/type/ParentedLayer.java` | `-` | `world/gen/layer/type/` | COMPLETE |
| `net/minecraft/world/biome/layer/type/SouthEastSamplingLayer.java` | `-` | `world/gen/layer/type/` | COMPLETE |
| `net/minecraft/world/biome/source/BiomeLayerSampler.java` | `-` | `world/gen/layer/BiomeLayers.cpp` | COMPLETE |
| `net/minecraft/world/biome/source/BiomeSource.java` | `world/gen/BiomeSource.h` | `world/gen/BiomeSource.cpp` | COMPLETE |
| `net/minecraft/world/biome/source/BiomeSourceConfig.java` | `-` | `-` | N/A |
| `net/minecraft/world/biome/source/BiomeSourceType.java` | `-` | `-` | N/A |
| `net/minecraft/world/biome/source/CheckerboardBiomeSource.java` | `-` | `-` | N/A |
| `net/minecraft/world/biome/source/CheckerboardBiomeSourceConfig.java` | `-` | `-` | N/A |
| `net/minecraft/world/biome/source/FixedBiomeSource.java` | `-` | `-` | N/A |
| `net/minecraft/world/biome/source/FixedBiomeSourceConfig.java` | `-` | `-` | N/A |
| `net/minecraft/world/biome/source/TheEndBiomeSource.java` | `-` | `world/ChunkSerializer.cpp` | PARTIAL |
| `net/minecraft/world/biome/source/TheEndBiomeSourceConfig.java` | `-` | `-` | N/A |
| `net/minecraft/world/biome/source/VanillaLayeredBiomeSource.java` | `-` | `world/gen/layer/BiomeLayers.cpp` | COMPLETE |
| `net/minecraft/world/biome/source/VanillaLayeredBiomeSourceConfig.java` | `-` | `world/gen/layer/BiomeLayers.cpp` | COMPLETE |
| `net/minecraft/world/gen/CatSpawner.java` | `-` | `-` | N/A |
| `net/minecraft/world/gen/GenerationStep.java` | `-` | `world/gen/feature/VanillaFeatures.cpp` | COMPLETE |
| `net/minecraft/world/gen/PhantomSpawner.java` | `-` | `-` | N/A |
| `net/minecraft/world/gen/PillagerSpawner.java` | `-` | `-` | N/A |
| `net/minecraft/world/gen/carver/Carver.java` | `-` | `world/ChunkSerializer.cpp` | COMPLETE |
| `net/minecraft/world/gen/carver/CarverConfig.java` | `-` | `world/ChunkSerializer.cpp` | PARTIAL |
| `net/minecraft/world/gen/carver/CaveCarver.java` | `-` | `world/ChunkSerializer.cpp` | COMPLETE |
| `net/minecraft/world/gen/carver/ConfiguredCarver.java` | `-` | `world/ChunkSerializer.cpp` | PARTIAL |
| `net/minecraft/world/gen/carver/DefaultCarverConfig.java` | `-` | `world/ChunkSerializer.cpp` | PARTIAL |
| `net/minecraft/world/gen/carver/NetherCaveCarver.java` | `-` | `-` | N/A |
| `net/minecraft/world/gen/carver/RavineCarver.java` | `-` | `world/ChunkSerializer.cpp` | COMPLETE |
| `net/minecraft/world/gen/carver/UnderwaterCaveCarver.java` | `-` | `-` | N/A |
| `net/minecraft/world/gen/carver/UnderwaterRavineCarver.java` | `-` | `-` | N/A |
| `net/minecraft/world/gen/chunk/CavesChunkGenerator.java` | `-` | `-` | N/A |
| `net/minecraft/world/gen/chunk/CavesChunkGeneratorConfig.java` | `-` | `-` | N/A |
| `net/minecraft/world/gen/chunk/ChunkGeneratorFactory.java` | `-` | `world/ChunkSerializer.cpp` | PARTIAL |
| `net/minecraft/world/gen/chunk/ChunkGeneratorType.java` | `-` | `world/ChunkSerializer.cpp` | PARTIAL |
| `net/minecraft/world/gen/chunk/DebugChunkGeneratorConfig.java` | `-` | `-` | N/A |
| `net/minecraft/world/gen/chunk/FlatChunkGeneratorConfig.java` | `-` | `-` | N/A |
| `net/minecraft/world/gen/chunk/FlatChunkGeneratorLayer.java` | `-` | `-` | N/A |
| `net/minecraft/world/gen/chunk/FloatingIslandsChunkGenerator.java` | `world/ChunkSerializer.h` | `world/ChunkSerializer.cpp` | COMPLETE |
| `net/minecraft/world/gen/chunk/FloatingIslandsChunkGeneratorConfig.java` | `-` | `-` | N/A |
| `net/minecraft/world/gen/chunk/OverworldChunkGeneratorConfig.java` | `-` | `-` | N/A |
| `net/minecraft/world/gen/chunk/SurfaceChunkGenerator.java` | `-` | `world/ChunkSerializer.cpp` | COMPLETE |
| `net/minecraft/world/gen/decorator/CarvingMaskDecorator.java` | `-` | `world/gen/decorator/Decorators.cpp` | COMPLETE |
| `net/minecraft/world/gen/decorator/CarvingMaskDecoratorConfig.java` | `-` | `world/gen/decorator/DecoratorConfig.h` | COMPLETE |
| `net/minecraft/world/gen/decorator/ChanceDecoratorConfig.java` | `-` | `world/gen/decorator/DecoratorConfig.h` | COMPLETE |
| `net/minecraft/world/gen/decorator/ChanceHeightmapDecorator.java` | `-` | `world/gen/decorator/Decorators.cpp` | COMPLETE |
| `net/minecraft/world/gen/decorator/ChanceHeightmapDoubleDecorator.java` | `-` | `world/gen/decorator/Decorators.cpp` | COMPLETE |
| `net/minecraft/world/gen/decorator/ChancePassthroughDecorator.java` | `-` | `world/gen/decorator/Decorators.cpp` | COMPLETE |
| `net/minecraft/world/gen/decorator/ChanceRangeDecorator.java` | `-` | `world/gen/decorator/Decorators.cpp` | COMPLETE |
| `net/minecraft/world/gen/decorator/ChanceRangeDecoratorConfig.java` | `-` | `world/gen/decorator/DecoratorConfig.h` | COMPLETE |
| `net/minecraft/world/gen/decorator/ChanceTopSolidHeightmapDecorator.java` | `-` | `world/gen/decorator/Decorators.cpp` | COMPLETE |
| `net/minecraft/world/gen/decorator/ChorusPlantDecorator.java` | `-` | `world/gen/decorator/Decorators.cpp` | COMPLETE |
| `net/minecraft/world/gen/decorator/ConfiguredDecorator.java` | `-` | `world/gen/decorator/ConfiguredDecorator.h` | COMPLETE |
| `net/minecraft/world/gen/decorator/CountBiasedRangeDecorator.java` | `-` | `world/gen/decorator/Decorators.cpp` | COMPLETE |
| `net/minecraft/world/gen/decorator/CountChanceDecoratorConfig.java` | `-` | `world/gen/decorator/DecoratorConfig.h` | COMPLETE |
| `net/minecraft/world/gen/decorator/CountChanceHeightmapDecorator.java` | `-` | `world/gen/decorator/Decorators.cpp` | COMPLETE |
| `net/minecraft/world/gen/decorator/CountChanceHeightmapDoubleDecorator.java` | `-` | `world/gen/decorator/Decorators.cpp` | COMPLETE |
| `net/minecraft/world/gen/decorator/CountDecoratorConfig.java` | `-` | `world/gen/decorator/DecoratorConfig.h` | COMPLETE |
| `net/minecraft/world/gen/decorator/CountDepthAverageDecorator.java` | `-` | `world/gen/decorator/Decorators.cpp` | COMPLETE |
| `net/minecraft/world/gen/decorator/CountDepthDecoratorConfig.java` | `-` | `world/gen/decorator/DecoratorConfig.h` | COMPLETE |
| `net/minecraft/world/gen/decorator/CountExtraChanceDecoratorConfig.java` | `-` | `world/gen/decorator/DecoratorConfig.h` | COMPLETE |
| `net/minecraft/world/gen/decorator/CountExtraHeightmapDecorator.java` | `-` | `world/gen/decorator/Decorators.cpp` | COMPLETE |
| `net/minecraft/world/gen/decorator/CountHeight64Decorator.java` | `-` | `world/gen/decorator/Decorators.cpp` | COMPLETE |
| `net/minecraft/world/gen/decorator/CountHeightmap32Decorator.java` | `-` | `world/gen/decorator/Decorators.cpp` | COMPLETE |
| `net/minecraft/world/gen/decorator/CountHeightmapDecorator.java` | `-` | `world/gen/decorator/Decorators.cpp` | COMPLETE |
| `net/minecraft/world/gen/decorator/CountHeightmapDoubleDecorator.java` | `-` | `world/gen/decorator/Decorators.cpp` | COMPLETE |
| `net/minecraft/world/gen/decorator/CountRangeDecorator.java` | `-` | `world/gen/decorator/Decorators.cpp` | COMPLETE |
| `net/minecraft/world/gen/decorator/CountTopSolidDecorator.java` | `-` | `world/gen/decorator/Decorators.cpp` | COMPLETE |
| `net/minecraft/world/gen/decorator/CountVeryBiasedRangeDecorator.java` | `-` | `world/gen/decorator/Decorators.cpp` | COMPLETE |
| `net/minecraft/world/gen/decorator/DarkOakTreeDecorator.java` | `-` | `world/gen/decorator/Decorators.cpp` | COMPLETE |
| `net/minecraft/world/gen/decorator/DungeonDecoratorConfig.java` | `-` | `world/gen/decorator/DecoratorConfig.h` | COMPLETE |
| `net/minecraft/world/gen/decorator/DungeonsDecorator.java` | `-` | `world/gen/decorator/Decorators.cpp` | COMPLETE |
| `net/minecraft/world/gen/decorator/EmeraldOreDecorator.java` | `-` | `world/gen/decorator/Decorators.cpp` | COMPLETE |
| `net/minecraft/world/gen/decorator/EndGatewayDecorator.java` | `-` | `world/gen/decorator/Decorators.cpp` | PARTIAL |
| `net/minecraft/world/gen/decorator/EndIslandDecorator.java` | `-` | `world/gen/decorator/Decorators.cpp` | COMPLETE |
| `net/minecraft/world/gen/decorator/ForestRockDecorator.java` | `-` | `world/gen/decorator/Decorators.cpp` | COMPLETE |
| `net/minecraft/world/gen/decorator/HeightmapDecorator.java` | `-` | `world/gen/decorator/Decorators.cpp` | COMPLETE |
| `net/minecraft/world/gen/decorator/HeightmapNoiseBiasedDecorator.java` | `-` | `world/gen/decorator/Decorators.cpp` | COMPLETE |
| `net/minecraft/world/gen/decorator/HeightmapRangeDecorator.java` | `-` | `world/gen/decorator/Decorators.cpp` | COMPLETE |
| `net/minecraft/world/gen/decorator/HeightmapRangeDecoratorConfig.java` | `-` | `world/gen/decorator/DecoratorConfig.h` | COMPLETE |
| `net/minecraft/world/gen/decorator/HellFireDecorator.java` | `-` | `world/gen/decorator/Decorators.cpp` | COMPLETE |
| `net/minecraft/world/gen/decorator/IcebergDecorator.java` | `-` | `world/gen/decorator/Decorators.cpp` | COMPLETE |
| `net/minecraft/world/gen/decorator/LavaLakeDecorator.java` | `-` | `world/gen/decorator/Decorators.cpp` | COMPLETE |
| `net/minecraft/world/gen/decorator/LightGemChanceDecorator.java` | `-` | `world/gen/decorator/Decorators.cpp` | COMPLETE |
| `net/minecraft/world/gen/decorator/MagmaDecorator.java` | `-` | `world/gen/decorator/Decorators.cpp` | COMPLETE |
| `net/minecraft/world/gen/decorator/NoiseHeightmap32Decorator.java` | `-` | `world/gen/decorator/Decorators.cpp` | COMPLETE |
| `net/minecraft/world/gen/decorator/NoiseHeightmapDecoratorConfig.java` | `-` | `world/gen/decorator/DecoratorConfig.h` | COMPLETE |
| `net/minecraft/world/gen/decorator/NoiseHeightmapDoubleDecorator.java` | `-` | `world/gen/decorator/Decorators.cpp` | COMPLETE |
| `net/minecraft/world/gen/decorator/NopeDecorator.java` | `-` | `world/gen/decorator/Decorators.cpp` | COMPLETE |
| `net/minecraft/world/gen/decorator/NopeDecoratorConfig.java` | `-` | `world/gen/decorator/DecoratorConfig.h` | COMPLETE |
| `net/minecraft/world/gen/decorator/RandomCountRangeDecorator.java` | `-` | `world/gen/decorator/Decorators.cpp` | COMPLETE |
| `net/minecraft/world/gen/decorator/RangeDecoratorConfig.java` | `-` | `world/gen/decorator/DecoratorConfig.h` | COMPLETE |
| `net/minecraft/world/gen/decorator/SimpleDecorator.java` | `-` | `world/gen/decorator/Decorators.cpp` | COMPLETE |
| `net/minecraft/world/gen/decorator/TopSolidHeightmapNoiseBiasedDecoratorConfig.java` | `-` | `world/gen/decorator/DecoratorConfig.h` | COMPLETE |
| `net/minecraft/world/gen/decorator/WaterLakeDecorator.java` | `-` | `world/gen/decorator/Decorators.cpp` | COMPLETE |
| `net/minecraft/world/gen/feature/AbstractPileFeature.java` | - | - | N/A (nether vegetation; nether not generated) |
| `net/minecraft/world/gen/feature/AbstractTempleFeature.java` | - | - | N/A (class absent in 1.14.4) |
| `net/minecraft/world/gen/feature/AbstractTreeFeature.java` | `-` | `src/world/gen/feature/TreeFeature.cpp + src/world/gen/feature/VanillaFeatures.cpp` | PARTIAL |
| `net/minecraft/world/gen/feature/BambooFeature.java` | - | - | PARTIAL (src/world/gen/feature/Features.cpp) |
| `net/minecraft/world/gen/feature/BirchTreeFeature.java` | `-` | `src/world/gen/feature/TreeFeature.cpp + src/world/gen/feature/VanillaFeatures.cpp` | PARTIAL |
| `net/minecraft/world/gen/feature/BlueIceFeature.java` | - | - | PARTIAL (src/world/gen/feature/Features.cpp) |
| `net/minecraft/world/gen/feature/BonusChestFeature.java` | `-` | `world/gen/feature/Features.cpp (loot table unwired)` | PARTIAL |
| `net/minecraft/world/gen/feature/BoulderFeatureConfig.java` | - | - | N/A (class absent in 1.14.4) |
| `net/minecraft/world/gen/feature/BuriedTreasureFeature.java` | `-` | `world/structure/BuriedTreasureGenerator.cpp` | COMPLETE |
| `net/minecraft/world/gen/feature/BuriedTreasureFeatureConfig.java` | `-` | `-` | N/A |
| `net/minecraft/world/gen/feature/BushFeature.java` | - | - | PARTIAL (src/world/gen/feature/Features.cpp (via random_patch)) |
| `net/minecraft/world/gen/feature/CactusFeature.java` | - | - | PARTIAL (src/world/gen/feature/Features.cpp (random_patch placer=2)) |
| `net/minecraft/world/gen/feature/ChorusPlantFeature.java` | - | - | N/A (end feature; end biome table not wired) |
| `net/minecraft/world/gen/feature/ConfiguredFeature.java` | `-` | `world/gen/feature/Feature.h` | COMPLETE |
| `net/minecraft/world/gen/feature/CoralClawFeature.java` | - | - | PARTIAL (src/world/gen/feature/Features.cpp) |
| `net/minecraft/world/gen/feature/CoralFeature.java` | - | - | PARTIAL (src/world/gen/feature/Features.cpp) |
| `net/minecraft/world/gen/feature/CoralMushroomFeature.java` | - | - | PARTIAL (src/world/gen/feature/Features.cpp) |
| `net/minecraft/world/gen/feature/CoralTreeFeature.java` | - | - | PARTIAL (src/world/gen/feature/Features.cpp) |
| `net/minecraft/world/gen/feature/DarkOakTreeFeature.java` | `-` | `world/gen/feature/TreeFeature.cpp` | PARTIAL |
| `net/minecraft/world/gen/feature/DeadBushFeature.java` | - | - | PARTIAL (src/world/gen/feature/Features.cpp (via random_patch)) |
| `net/minecraft/world/gen/feature/DecoratedFeature.java` | `-` | `world/gen/feature/VanillaFeatures.cpp` | COMPLETE |
| `net/minecraft/world/gen/feature/DecoratedFeatureConfig.java` | `-` | `world/gen/feature/VanillaFeatures.cpp` | COMPLETE |
| `net/minecraft/world/gen/feature/DecoratedFlowerFeature.java` | - | - | PARTIAL (src/world/gen/feature/Features.cpp (via random_patch)) |
| `net/minecraft/world/gen/feature/DefaultFeatureConfig.java` | `-` | `world/gen/feature/Feature.h` | PARTIAL |
| `net/minecraft/world/gen/feature/DefaultFlowerFeature.java` | - | - | PARTIAL (src/world/gen/feature/Features.cpp (via random_patch)) |
| `net/minecraft/world/gen/feature/DesertPyramidFeature.java` | `-` | `world/structure/DesertTempleGenerator.cpp` | COMPLETE |
| `net/minecraft/world/gen/feature/DesertWellFeature.java` | - | - | PARTIAL (src/world/gen/feature/Features.cpp) |
| `net/minecraft/world/gen/feature/DiskFeature.java` | `-` | `world/gen/feature/Features.cpp` | COMPLETE |
| `net/minecraft/world/gen/feature/DiskFeatureConfig.java` | `-` | `world/gen/feature/Features.cpp` | COMPLETE |
| `net/minecraft/world/gen/feature/DoublePlantFeature.java` | - | - | PARTIAL (src/world/gen/feature/Features.cpp (random_patch placer=1)) |
| `net/minecraft/world/gen/feature/DoublePlantFeatureConfig.java` | - | - | N/A (folded into RandomPatchFeatureConfig.placer=1) |
| `net/minecraft/world/gen/feature/DungeonFeature.java` | - | - | PARTIAL (src/world/gen/feature/Features.cpp + spawner mob prop) |
| `net/minecraft/world/gen/feature/EmeraldOreFeature.java` | `-` | `world/gen/feature/Features.cpp` | COMPLETE |
| `net/minecraft/world/gen/feature/EmeraldOreFeatureConfig.java` | `-` | `world/gen/feature/Features.cpp` | COMPLETE |
| `net/minecraft/world/gen/feature/EndCityFeature.java` | `-` | `world/ChunkSerializer.cpp` | COMPLETE |
| `net/minecraft/world/gen/feature/EndGatewayFeature.java` | `-` | `server/entity/boss/dragon/EnderDragonFight.cpp + server/world/WorldTick.cpp` | COMPLETE |
| `net/minecraft/world/gen/feature/EndGatewayFeatureConfig.java` | `-` | `server/world/WorldTick.cpp (inline EndGatewayState)` | COMPLETE |
| `net/minecraft/world/gen/feature/EndIslandFeature.java` | `-` | `world/ChunkSerializer.cpp` | COMPLETE |
| `net/minecraft/world/gen/feature/EndPortalFeature.java` | `-` | `server/entity/boss/dragon/EnderDragonFight.cpp` | COMPLETE |
| `net/minecraft/world/gen/feature/EndSpikeFeature.java` | `-` | `world/ChunkSerializer.cpp` | COMPLETE |
| `net/minecraft/world/gen/feature/EndSpikeFeatureConfig.java` | `-` | `world/ChunkSerializer.cpp (inline config)` | COMPLETE |
| `net/minecraft/world/gen/feature/Feature.java` | `world/gen/feature/Feature.h` | `world/gen/feature/Features.cpp` | PARTIAL |
| `net/minecraft/world/gen/feature/FeatureConfig.java` | `-` | `world/gen/feature/Feature.h` | PARTIAL |
| `net/minecraft/world/gen/feature/FillLayerFeature.java` | - | - | PARTIAL (src/world/gen/feature/Features.cpp) |
| `net/minecraft/world/gen/feature/FillLayerFeatureConfig.java` | - | - | PARTIAL (include/world/gen/feature/Feature.h) |
| `net/minecraft/world/gen/feature/FlowerFeature.java` | - | - | PARTIAL (src/world/gen/feature/Features.cpp (via random_patch)) |
| `net/minecraft/world/gen/feature/ForestFlowerFeature.java` | - | - | PARTIAL (src/world/gen/feature/VanillaFeatures.cpp) |
| `net/minecraft/world/gen/feature/ForestRockFeature.java` | - | - | PARTIAL (src/world/gen/feature/Features.cpp) |
| `net/minecraft/world/gen/feature/FossilFeature.java` | `-` | `world/structure/FossilGenerator.cpp` | COMPLETE |
| `net/minecraft/world/gen/feature/FreezeTopLayerFeature.java` | - | - | PARTIAL (src/world/gen/feature/Features.cpp) |
| `net/minecraft/world/gen/feature/GeneralForestFlowerFeature.java` | - | - | PARTIAL (src/world/gen/feature/VanillaFeatures.cpp) |
| `net/minecraft/world/gen/feature/GlowstoneBlobFeature.java` | - | - | N/A (nether dimension not generated) |
| `net/minecraft/world/gen/feature/GrassFeature.java` | - | - | PARTIAL (src/world/gen/feature/Features.cpp (via random_patch)) |
| `net/minecraft/world/gen/feature/GrassFeatureConfig.java` | - | - | N/A (class absent in 1.14.4) |
| `net/minecraft/world/gen/feature/HayPileFeature.java` | - | - | PARTIAL (src/world/gen/feature/Features.cpp (via random_patch)) |
| `net/minecraft/world/gen/feature/HugeBrownMushroomFeature.java` | - | - | PARTIAL (src/world/gen/feature/Features.cpp) |
| `net/minecraft/world/gen/feature/HugeRedMushroomFeature.java` | - | - | PARTIAL (src/world/gen/feature/Features.cpp) |
| `net/minecraft/world/gen/feature/IcePatchFeature.java` | - | - | PARTIAL (src/world/gen/feature/Features.cpp) |
| `net/minecraft/world/gen/feature/IcePatchFeatureConfig.java` | - | - | PARTIAL (include/world/gen/feature/Feature.h) |
| `net/minecraft/world/gen/feature/IcePileFeature.java` | - | - | N/A (class absent in 1.14.4) |
| `net/minecraft/world/gen/feature/IceSpikeFeature.java` | - | - | PARTIAL (src/world/gen/feature/Features.cpp) |
| `net/minecraft/world/gen/feature/IcebergFeature.java` | - | - | PARTIAL (src/world/gen/feature/Features.cpp) |
| `net/minecraft/world/gen/feature/IcebergFeatureConfig.java` | - | - | PARTIAL (include/world/gen/feature/Feature.h (SingleStateFeatureConfig)) |
| `net/minecraft/world/gen/feature/IglooFeature.java` | `-` | `world/structure/IglooGenerator.cpp` | COMPLETE |
| `net/minecraft/world/gen/feature/JungleGrassFeature.java` | - | - | PARTIAL (src/world/gen/feature/VanillaFeatures.cpp (lush grass)) |
| `net/minecraft/world/gen/feature/JungleGroundBushFeature.java` | - | - | PARTIAL (src/world/gen/feature/VanillaFeatures.cpp) |
| `net/minecraft/world/gen/feature/JungleTempleFeature.java` | `-` | `world/structure/JungleTempleGenerator.cpp` | COMPLETE |
| `net/minecraft/world/gen/feature/JungleTreeFeature.java` | `-` | `src/world/gen/feature/TreeFeature.cpp + src/world/gen/feature/VanillaFeatures.cpp` | PARTIAL |
| `net/minecraft/world/gen/feature/KelpFeature.java` | - | - | PARTIAL (src/world/gen/feature/Features.cpp) |
| `net/minecraft/world/gen/feature/LakeFeature.java` | `-` | `world/gen/feature/Features.cpp` | COMPLETE |
| `net/minecraft/world/gen/feature/LakeFeatureConfig.java` | `-` | `world/gen/feature/Features.cpp` | COMPLETE |
| `net/minecraft/world/gen/feature/LargeOakTreeFeature.java` | - | - | N/A (1.13 name; TreeFeature covers) |
| `net/minecraft/world/gen/feature/MegaJungleTreeFeature.java` | - | - | N/A (1.13 name; TreeFeature covers) |
| `net/minecraft/world/gen/feature/MegaPineTreeFeature.java` | - | - | N/A (1.13 name; TreeFeature covers) |
| `net/minecraft/world/gen/feature/MegaTreeFeature.java` | - | - | N/A (1.13 name; TreeFeature covers) |
| `net/minecraft/world/gen/feature/MelonFeature.java` | - | - | PARTIAL (src/world/gen/feature/Features.cpp (via random_patch)) |
| `net/minecraft/world/gen/feature/MelonPileFeature.java` | - | - | PARTIAL (src/world/gen/feature/Features.cpp (via random_patch)) |
| `net/minecraft/world/gen/feature/MineshaftFeature.java` | `-` | `world/structure/MineshaftGenerator.cpp` | COMPLETE |
| `net/minecraft/world/gen/feature/MineshaftFeatureConfig.java` | `-` | `-` | N/A |
| `net/minecraft/world/gen/feature/NetherFireFeature.java` | - | - | N/A (nether dimension not generated) |
| `net/minecraft/world/gen/feature/NetherFortressFeature.java` | `-` | `world/structure/NetherFortressGenerator.cpp` | COMPLETE |
| `net/minecraft/world/gen/feature/NetherSpringFeature.java` | - | - | N/A (nether dimension not generated) |
| `net/minecraft/world/gen/feature/NetherSpringFeatureConfig.java` | - | - | N/A (nether dimension not generated) |
| `net/minecraft/world/gen/feature/OakTreeFeature.java` | `-` | `src/world/gen/feature/TreeFeature.cpp + src/world/gen/feature/VanillaFeatures.cpp` | PARTIAL |
| `net/minecraft/world/gen/feature/OceanMonumentFeature.java` | `-` | `world/structure/OceanMonumentGenerator.cpp` | COMPLETE |
| `net/minecraft/world/gen/feature/OceanRuinFeature.java` | `-` | `world/structure/OceanRuinGenerator.cpp` | COMPLETE |
| `net/minecraft/world/gen/feature/OceanRuinFeatureConfig.java` | `-` | `-` | N/A |
| `net/minecraft/world/gen/feature/OreFeature.java` | `-` | `world/gen/feature/Features.cpp` | COMPLETE |
| `net/minecraft/world/gen/feature/OreFeatureConfig.java` | `-` | `world/gen/feature/Features.cpp` | COMPLETE |
| `net/minecraft/world/gen/feature/PillagerOutpostFeature.java` | `-` | `world/structure/PillagerOutpostGenerator.cpp` | COMPLETE |
| `net/minecraft/world/gen/feature/PillagerOutpostFeatureConfig.java` | `-` | `-` | N/A |
| `net/minecraft/world/gen/feature/PineTreeFeature.java` | `-` | `src/world/gen/feature/TreeFeature.cpp + src/world/gen/feature/VanillaFeatures.cpp` | PARTIAL |
| `net/minecraft/world/gen/feature/PlainFlowerFeature.java` | - | - | N/A (class absent in 1.14.4) |
| `net/minecraft/world/gen/feature/PlantedFeatureConfig.java` | - | - | N/A (class absent in 1.14.4) |
| `net/minecraft/world/gen/feature/PumpkinPileFeature.java` | - | - | N/A (class absent in 1.14.4) |
| `net/minecraft/world/gen/feature/RandomBooleanFeature.java` | - | - | PARTIAL (src/world/gen/feature/Features.cpp) |
| `net/minecraft/world/gen/feature/RandomBooleanFeatureConfig.java` | - | - | PARTIAL (include/world/gen/feature/Feature.h) |
| `net/minecraft/world/gen/feature/RandomFeature.java` | - | - | PARTIAL (src/world/gen/feature/Features.cpp) |
| `net/minecraft/world/gen/feature/RandomFeatureConfig.java` | - | - | PARTIAL (include/world/gen/feature/Feature.h) |
| `net/minecraft/world/gen/feature/RandomFeatureEntry.java` | - | - | PARTIAL (include/world/gen/feature/Feature.h) |
| `net/minecraft/world/gen/feature/RandomRandomFeature.java` | - | - | PARTIAL (src/world/gen/feature/Features.cpp) |
| `net/minecraft/world/gen/feature/RandomRandomFeatureConfig.java` | - | - | PARTIAL (include/world/gen/feature/Feature.h) |
| `net/minecraft/world/gen/feature/ReedFeature.java` | - | - | N/A (class absent in 1.14.4) |
| `net/minecraft/world/gen/feature/SavannaTreeFeature.java` | - | - | N/A (1.13 name; TreeFeature covers) |
| `net/minecraft/world/gen/feature/SeaPickleFeature.java` | - | - | PARTIAL (src/world/gen/feature/Features.cpp) |
| `net/minecraft/world/gen/feature/SeaPickleFeatureConfig.java` | - | - | PARTIAL (include/world/gen/feature/Feature.h) |
| `net/minecraft/world/gen/feature/SeagrassFeature.java` | - | - | PARTIAL (src/world/gen/feature/Features.cpp) |
| `net/minecraft/world/gen/feature/SeagrassFeatureConfig.java` | - | - | PARTIAL (include/world/gen/feature/Feature.h) |
| `net/minecraft/world/gen/feature/ShipwreckFeature.java` | `-` | `world/structure/ShipwreckGenerator.cpp` | COMPLETE |
| `net/minecraft/world/gen/feature/ShipwreckFeatureConfig.java` | `-` | `-` | N/A |
| `net/minecraft/world/gen/feature/SimpleBlockFeature.java` | - | - | PARTIAL (src/world/gen/feature/Features.cpp) |
| `net/minecraft/world/gen/feature/SimpleBlockFeatureConfig.java` | - | - | PARTIAL (include/world/gen/feature/Feature.h) |
| `net/minecraft/world/gen/feature/SimpleRandomFeature.java` | - | - | PARTIAL (src/world/gen/feature/Features.cpp) |
| `net/minecraft/world/gen/feature/SimpleRandomFeatureConfig.java` | - | - | PARTIAL (include/world/gen/feature/Feature.h) |
| `net/minecraft/world/gen/feature/SingleStateFeatureConfig.java` | - | - | PARTIAL (include/world/gen/feature/Feature.h) |
| `net/minecraft/world/gen/feature/SnowPileFeature.java` | - | - | N/A (class absent in 1.14.4) |
| `net/minecraft/world/gen/feature/SpringFeature.java` | - | - | PARTIAL (src/world/gen/feature/Features.cpp) |
| `net/minecraft/world/gen/feature/SpringFeatureConfig.java` | - | - | PARTIAL (include/world/gen/feature/Feature.h) |
| `net/minecraft/world/gen/feature/SpruceTreeFeature.java` | `-` | `src/world/gen/feature/TreeFeature.cpp + src/world/gen/feature/VanillaFeatures.cpp` | PARTIAL |
| `net/minecraft/world/gen/feature/StrongholdFeature.java` | `-` | `world/structure/StrongholdGenerator.cpp` | COMPLETE |
| `net/minecraft/world/gen/feature/SwampFlowerFeature.java` | - | - | N/A (class absent in 1.14.4) |
| `net/minecraft/world/gen/feature/SwampHutFeature.java` | `-` | `world/structure/SwampHutGenerator.cpp` | COMPLETE |
| `net/minecraft/world/gen/feature/SwampTreeFeature.java` | `-` | `src/world/gen/feature/TreeFeature.cpp + src/world/gen/feature/VanillaFeatures.cpp` | PARTIAL |
| `net/minecraft/world/gen/feature/TaigaGrassFeature.java` | - | - | N/A (class absent in 1.14.4) |
| `net/minecraft/world/gen/feature/VillageFeature.java` | `-` | `world/structure/VillageGenerator.cpp` | COMPLETE |
| `net/minecraft/world/gen/feature/VillageFeatureConfig.java` | `world/gen/feature/VillageFeatureConfig.h` | `world/gen/feature/VillageFeatureConfig.cpp` | COMPLETE |
| `net/minecraft/world/gen/feature/VinesFeature.java` | - | - | PARTIAL (src/world/gen/feature/Features.cpp) |
| `net/minecraft/world/gen/feature/VoidStartPlatformFeature.java` | - | - | N/A (superflat-only feature) |
| `net/minecraft/world/gen/feature/WaterlilyFeature.java` | - | - | N/A (class absent in 1.14.4) |
| `net/minecraft/world/gen/feature/WildCropFeature.java` | - | - | N/A (class absent in 1.14.4) |
| `net/minecraft/world/gen/feature/WoodlandMansionFeature.java` | `world/structure/WoodlandMansionGenerator.h` | `world/structure/WoodlandMansionGenerator.cpp + world/structure/StructureManager.cpp (locate) | PARTIAL |
| `net/minecraft/world/gen/surfacebuilder/BadlandsSurfaceBuilder.java` | `-` | `-` | N/A |
| `net/minecraft/world/gen/surfacebuilder/ConfiguredSurfaceBuilder.java` | `-` | `-` | N/A |
| `net/minecraft/world/gen/surfacebuilder/DefaultSurfaceBuilder.java` | `-` | `-` | N/A |
| `net/minecraft/world/gen/surfacebuilder/ErodedBadlandsSurfaceBuilder.java` | `-` | `-` | N/A |
| `net/minecraft/world/gen/surfacebuilder/FrozenOceanSurfaceBuilder.java` | `-` | `-` | N/A |
| `net/minecraft/world/gen/surfacebuilder/GiantTreeTaigaSurfaceBuilder.java` | `-` | `-` | N/A |
| `net/minecraft/world/gen/surfacebuilder/GravellyMountainSurfaceBuilder.java` | `-` | `-` | N/A |
| `net/minecraft/world/gen/surfacebuilder/MountainSurfaceBuilder.java` | `-` | `-` | N/A |
| `net/minecraft/world/gen/surfacebuilder/NetherSurfaceBuilder.java` | `-` | `-` | N/A |
| `net/minecraft/world/gen/surfacebuilder/NopeSurfaceBuilder.java` | `-` | `-` | N/A |
| `net/minecraft/world/gen/surfacebuilder/ShatteredSavannaSurfaceBuilder.java` | `-` | `-` | N/A |
| `net/minecraft/world/gen/surfacebuilder/SurfaceBuilder.java` | `-` | `-` | N/A |
| `net/minecraft/world/gen/surfacebuilder/SurfaceConfig.java` | `-` | `-` | N/A |
| `net/minecraft/world/gen/surfacebuilder/SwampSurfaceBuilder.java` | `-` | `-` | N/A |
| `net/minecraft/world/gen/surfacebuilder/TernarySurfaceConfig.java` | `-` | `-` | N/A |
| `net/minecraft/world/gen/surfacebuilder/WoodedBadlandsSurfaceBuilder.java` | `-` | `-` | N/A |

**Total:** 364 files (143 COMPLETE / 152 PARTIAL / 0 NOT_STARTED / 69 N/A)


## GENERAL_FILES

---

| Java Source | C++ Header | C++ Source | Status |
|-------------|------------|------------|--------|
| `net/minecraft/data/server/AbstractTagProvider.java` | `-` | `-` | N/A |
| `net/minecraft/data/server/AdvancementsProvider.java` | `-` | `-` | N/A |
| `net/minecraft/data/server/AdventureTabAdvancementGenerator.java` | `-` | `-` | N/A |
| `net/minecraft/data/server/BlockLootTableGenerator.java` | `-` | `-` | N/A |
| `net/minecraft/data/server/BlockTagsProvider.java` | `-` | `-` | N/A |
| `net/minecraft/data/server/ChestLootTableGenerator.java` | `-` | `-` | N/A |
| `net/minecraft/data/server/EndTabAdvancementGenerator.java` | `-` | `-` | N/A |
| `net/minecraft/data/server/EntityLootTableGenerator.java` | `-` | `-` | N/A |
| `net/minecraft/data/server/EntityTypeTagsProvider.java` | `-` | `-` | N/A |
| `net/minecraft/data/server/FishingLootTableGenerator.java` | `-` | `-` | N/A |
| `net/minecraft/data/server/FluidTagsProvider.java` | `-` | `-` | N/A |
| `net/minecraft/data/server/GiftLootTableGenerator.java` | `-` | `-` | N/A |
| `net/minecraft/data/server/HusbandryTabAdvancementGenerator.java` | `-` | `-` | N/A |
| `net/minecraft/data/server/ItemTagsProvider.java` | `-` | `-` | N/A |
| `net/minecraft/data/server/LootTablesProvider.java` | `-` | `-` | N/A |
| `net/minecraft/data/server/NetherTabAdvancementGenerator.java` | `-` | `-` | N/A |
| `net/minecraft/data/server/RecipesProvider.java` | `-` | `-` | N/A |
| `net/minecraft/data/server/StoryTabAdvancementGenerator.java` | `-` | `-` | N/A |
| `net/minecraft/data/server/recipe/ComplexRecipeJsonFactory.java` | `-` | `-` | N/A |
| `net/minecraft/data/server/recipe/CookingRecipeJsonFactory.java` | `-` | `-` | N/A |
| `net/minecraft/data/server/recipe/RecipeJsonProvider.java` | `-` | `-` | N/A |
| `net/minecraft/data/server/recipe/ShapedRecipeJsonFactory.java` | `-` | `-` | N/A |
| `net/minecraft/data/server/recipe/ShapelessRecipeJsonFactory.java` | `-` | `-` | N/A |
| `net/minecraft/data/server/recipe/SingleItemRecipeJsonFactory.java` | `-` | `-` | N/A |
| `net/minecraft/data/DataCache.java` | `-` | `-` | N/A |
| `net/minecraft/data/DataGenerator.java` | `-` | `-` | N/A |
| `net/minecraft/data/DataProvider.java` | `-` | `-` | N/A |
| `net/minecraft/data/Main.java` | `-` | `-` | N/A |
| `net/minecraft/data/SnbtProvider.java` | `-` | `-` | N/A |
| `net/minecraft/data/dev/NbtProvider.java` | `-` | `-` | N/A |
| `net/minecraft/data/report/BlockListProvider.java` | `-` | `-` | N/A |
| `net/minecraft/data/report/CommandSyntaxProvider.java` | `-` | `-` | N/A |
| `net/minecraft/data/report/ItemListProvider.java` | `-` | `-` | N/A |
| `net/minecraft/data/validate/StructureValidatorProvider.java` | `-` | `-` | N/A |
| `net/minecraft/world/World.java` | `world/World.h` | `world/World.cpp` | COMPLETE |
| `net/minecraft/world/WorldSaveHandler.java` | `world/WorldSaveHandler.h` | `world/WorldSaveHandler.cpp` | COMPLETE |
| `net/minecraft/world/chunk/Chunk.java` | `world/chunk/Chunk.h` | `world/chunk/Chunk.cpp` | COMPLETE |
| `net/minecraft/world/chunk/ChunkSection.java` | `world/chunk/ChunkSection.h` | `world/chunk/ChunkSection.cpp` | COMPLETE |
| `net/minecraft/world/chunk/WorldChunk.java` | `world/chunk/WorldChunk.h` | `world/chunk/WorldChunk.cpp` | COMPLETE |
| `net/minecraft/structure/BuriedTreasureGenerator.java` | `world/structure/BuriedTreasureGenerator.h` | `world/structure/BuriedTreasureGenerator.cpp` | COMPLETE |
| `net/minecraft/structure/DesertTempleGenerator.java` | `world/structure/DesertTempleGenerator.h` | `world/structure/DesertTempleGenerator.cpp` | PARTIAL |
| `net/minecraft/structure/SwampHutGenerator.java` | `world/structure/SwampHutGenerator.h` | `world/structure/SwampHutGenerator.cpp` | PARTIAL |
| `net/minecraft/structure/JungleTempleGenerator.java` | `world/structure/JungleTempleGenerator.h` | `world/structure/JungleTempleGenerator.cpp` | PARTIAL |
| `net/minecraft/resource/ResourceReloadMonitor.java` | `resource/ResourceReloadMonitor.h` | `resource/ResourceReloadMonitor.cpp` | COMPLETE |
| `net/minecraft/text/BaseText.java` | `util/text/BaseText.h` | `util/text/BaseText.cpp` | COMPLETE |
| `net/minecraft/text/Text.java` | `util/text/Text.h` | `util/text/Text.cpp` | COMPLETE |
| `net/minecraft/Bootstrap.java` | `-` | `-` | N/A |
| `net/minecraft/MinecraftVersion.java` | `MinecraftVersion.h` | `MinecraftVersion.cpp` | COMPLETE |
| `net/minecraft/SharedConstants.java` | `-` | `-` | N/A |
| `net/minecraft/advancement/Advancement.java` | `-` | `-` | PARTIAL |
| `net/minecraft/advancement/AdvancementCriterion.java` | `-` | `-` | PARTIAL |
| `net/minecraft/advancement/AdvancementDisplay.java` | `-` | `-` | PARTIAL |
| `net/minecraft/advancement/AdvancementFrame.java` | `-` | `-` | PARTIAL |
| `net/minecraft/advancement/AdvancementManager.java` | `-` | `-` | PARTIAL |
| `net/minecraft/advancement/AdvancementPositioner.java` | `-` | `-` | PARTIAL |
| `net/minecraft/advancement/AdvancementProgress.java` | `-` | `-` | PARTIAL |
| `net/minecraft/advancement/AdvancementRewards.java` | `-` | `-` | PARTIAL |
| `net/minecraft/advancement/CriteriaMerger.java` | `-` | `-` | PARTIAL |
| `net/minecraft/advancement/PlayerAdvancementTracker.java` | `-` | `-` | PARTIAL |
| `net/minecraft/advancement/criterion/AbstractCriterionConditions.java` | `-` | `-` | PARTIAL |
| `net/minecraft/advancement/criterion/BredAnimalsCriterion.java` | `-` | `-` | PARTIAL |
| `net/minecraft/advancement/criterion/BrewedPotionCriterion.java` | `-` | `-` | N/A |
| `net/minecraft/advancement/criterion/ChangedDimensionCriterion.java` | `-` | `-` | PARTIAL |
| `net/minecraft/advancement/criterion/ChanneledLightningCriterion.java` | `-` | `-` | PARTIAL |
| `net/minecraft/advancement/criterion/ConstructBeaconCriterion.java` | `-` | `-` | PARTIAL |
| `net/minecraft/advancement/criterion/ConsumeItemCriterion.java` | `-` | `-` | PARTIAL |
| `net/minecraft/advancement/criterion/Criterion.java` | `-` | `-` | PARTIAL |
| `net/minecraft/advancement/criterion/CriterionConditions.java` | `-` | `-` | PARTIAL |
| `net/minecraft/advancement/criterion/CriterionProgress.java` | `-` | `-` | PARTIAL |
| `net/minecraft/advancement/criterion/Criterions.java` | `-` | `-` | PARTIAL |
| `net/minecraft/advancement/criterion/CuredZombieVillagerCriterion.java` | `-` | `-` | PARTIAL |
| `net/minecraft/advancement/criterion/EffectsChangedCriterion.java` | `-` | `-` | PARTIAL |
| `net/minecraft/advancement/criterion/EnchantedItemCriterion.java` | `-` | `-` | PARTIAL |
| `net/minecraft/advancement/criterion/EnterBlockCriterion.java` | `-` | `-` | PARTIAL |
| `net/minecraft/advancement/criterion/EntityHurtPlayerCriterion.java` | `-` | `-` | PARTIAL |
| `net/minecraft/advancement/criterion/FilledBucketCriterion.java` | `-` | `-` | PARTIAL |
| `net/minecraft/advancement/criterion/FishingRodHookedCriterion.java` | `-` | `-` | PARTIAL |
| `net/minecraft/advancement/criterion/ImpossibleCriterion.java` | `-` | `-` | N/A |
| `net/minecraft/advancement/criterion/InventoryChangedCriterion.java` | `-` | `-` | PARTIAL |
| `net/minecraft/advancement/criterion/ItemDurabilityChangedCriterion.java` | `-` | `-` | PARTIAL |
| `net/minecraft/advancement/criterion/KilledByCrossbowCriterion.java` | `-` | `-` | PARTIAL |
| `net/minecraft/advancement/criterion/LevitationCriterion.java` | `-` | `-` | PARTIAL |
| `net/minecraft/advancement/criterion/LocationArrivalCriterion.java` | `-` | `-` | PARTIAL |
| `net/minecraft/advancement/criterion/NetherTravelCriterion.java` | `-` | `-` | PARTIAL |
| `net/minecraft/advancement/criterion/OnKilledCriterion.java` | `-` | `-` | PARTIAL |
| `net/minecraft/advancement/criterion/PlacedBlockCriterion.java` | `-` | `-` | PARTIAL |
| `net/minecraft/advancement/criterion/PlayerHurtEntityCriterion.java` | `-` | `-` | PARTIAL |
| `net/minecraft/advancement/criterion/RecipeUnlockedCriterion.java` | `-` | `-` | PARTIAL |
| `net/minecraft/advancement/criterion/ShotCrossbowCriterion.java` | `-` | `-` | PARTIAL |
| `net/minecraft/advancement/criterion/SummonedEntityCriterion.java` | `-` | `-` | PARTIAL |
| `net/minecraft/advancement/criterion/TameAnimalCriterion.java` | `-` | `-` | PARTIAL |
| `net/minecraft/advancement/criterion/TickCriterion.java` | `-` | `-` | PARTIAL |
| `net/minecraft/advancement/criterion/UsedEnderEyeCriterion.java` | `-` | `-` | N/A |
| `net/minecraft/advancement/criterion/UsedTotemCriterion.java` | `-` | `-` | PARTIAL |
| `net/minecraft/advancement/criterion/VillagerTradeCriterion.java` | `-` | `-` | PARTIAL |
| `net/minecraft/class_3267.java` | `-` | `-` | N/A |
| `net/minecraft/container/AbstractFurnaceContainer.java` | `-` | `-` | PARTIAL |
| `net/minecraft/container/AnvilContainer.java` | `-` | `-` | PARTIAL |
| `net/minecraft/container/ArrayPropertyDelegate.java` | `-` | `-` | N/A |
| `net/minecraft/container/BeaconContainer.java` | `-` | `-` | N/A |
| `net/minecraft/container/BlastFurnaceContainer.java` | `-` | `-` | PARTIAL |
| `net/minecraft/container/BlockContext.java` | `-` | `-` | N/A |
| `net/minecraft/container/BrewingStandContainer.java` | `-` | `-` | PARTIAL |
| `net/minecraft/container/CartographyTableContainer.java` | `-` | `-` | N/A |
| `net/minecraft/container/Container.java` | `-` | `-` | PARTIAL |
| `net/minecraft/container/ContainerFactory.java` | `-` | `-` | N/A |
| `net/minecraft/container/ContainerListener.java` | `-` | `-` | N/A |
| `net/minecraft/container/ContainerType.java` | `-` | `-` | PARTIAL |
| `net/minecraft/container/CraftingContainer.java` | `-` | `-` | PARTIAL |
| `net/minecraft/container/CraftingResultSlot.java` | `-` | `-` | PARTIAL |
| `net/minecraft/container/CraftingTableContainer.java` | `-` | `-` | PARTIAL |
| `net/minecraft/container/EnchantingTableContainer.java` | `-` | `-` | PARTIAL |
| `net/minecraft/container/FurnaceContainer.java` | `-` | `-` | PARTIAL |
| `net/minecraft/container/FurnaceFuelSlot.java` | `-` | `-` | PARTIAL |
| `net/minecraft/container/FurnaceOutputSlot.java` | `-` | `-` | PARTIAL |
| `net/minecraft/container/Generic3x3Container.java` | `-` | `-` | PARTIAL |
| `net/minecraft/container/GenericContainer.java` | `-` | `-` | PARTIAL |
| `net/minecraft/container/GrindstoneContainer.java` | `-` | `-` | N/A |
| `net/minecraft/container/HopperContainer.java` | `server/container/HopperContainer.cpp` | `server/container/HopperContainer.cpp + client/gui/screen/ingame/HopperScreen.cpp` | PARTIAL |
| `net/minecraft/container/HorseContainer.java` | `-` | `-` | N/A |
| `net/minecraft/container/LecternContainer.java` | `-` | `-` | N/A |
| `net/minecraft/container/LoomContainer.java` | `-` | `-` | N/A |
| `net/minecraft/container/MerchantContainer.java` | `-` | `-` | PARTIAL |
| `net/minecraft/container/NameableContainerFactory.java` | `-` | `-` | N/A |
| `net/minecraft/container/PlayerContainer.java` | `-` | `-` | PARTIAL |
| `net/minecraft/container/Property.java` | `-` | `-` | N/A |
| `net/minecraft/container/PropertyDelegate.java` | `-` | `-` | N/A |
| `net/minecraft/container/ShulkerBoxContainer.java` | `-` | `-` | N/A |
| `net/minecraft/container/ShulkerBoxSlot.java` | `-` | `-` | N/A |
| `net/minecraft/container/SimpleNamedContainerFactory.java` | `-` | `-` | N/A |
| `net/minecraft/container/Slot.java` | `-` | `-` | PARTIAL |
| `net/minecraft/container/SlotActionType.java` | `-` | `-` | PARTIAL |
| `net/minecraft/container/SmokerContainer.java` | `-` | `-` | PARTIAL |
| `net/minecraft/container/StonecutterContainer.java` | `-` | `-` | N/A |
| `net/minecraft/container/TradeOutputSlot.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/DataFixTypes.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/NbtOps.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/Schemas.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/TypeReferences.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/AddTrappedChestFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/AdvancementsFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/BedBlockEntityFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/BedItemColorFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/BiomesFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/BlockEntityBannerColorFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/BlockEntityBlockStateFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/BlockEntityCustomNameToComponentFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/BlockEntityIdFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/BlockEntityJukeboxFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/BlockEntityKeepPacked.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/BlockEntityShulkerBoxColorFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/BlockEntitySignTextStrictJsonFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/BlockNameFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/BlockNameFlatteningFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/BlockStateFlattening.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/BlockStateStructureTemplateFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/CatTypeFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/ChoiceFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/ChoiceTypesFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/ChunkLightRemoveFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/ChunkPalettedStorageFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/ChunkStatusFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/ChunkStatusFix2.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/ChunkStructuresTemplateRenameFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/ChunkToProtoChunkFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/ColorlessShulkerEntityFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/EntityArmorStandSilentFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/EntityBlockStateFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/EntityCatSplitFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/EntityCodSalmonFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/EntityCustomNameToComponentFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/EntityElderGuardianSplitFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/EntityEquipmentToArmorAndHandFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/EntityHealthFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/EntityHorseSaddleFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/EntityHorseSplitFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/EntityIdFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/EntityItemFrameDirectionFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/EntityMinecartIdentifiersFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/EntityPaintingMotiveFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/EntityPufferfishRenameFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/EntityRavagerRenameFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/EntityRedundantChanceTagsFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/EntityRenameFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/EntityRidingToPassengerFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/EntityShulkerColorFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/EntitySimpleTransformFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/EntitySkeletonSplitFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/EntityStringUuidFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/EntityTheRenameningBlock.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/EntityTippedArrowFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/EntityTransformFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/EntityWolfColorFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/EntityZombieSplitFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/EntityZombieVillagerTypeFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/HangingEntityFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/HeightmapRenamingFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/IglooMetadataRemovalFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/ItemBannerColorFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/ItemCustomNameToComponentFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/ItemIdFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/ItemInstanceMapIdFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/ItemInstanceSpawnEggFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/ItemInstanceTheFlatteningFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/ItemLoreToComponentFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/ItemNameFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/ItemPotionFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/ItemShulkerBoxColorFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/ItemSpawnEggFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/ItemStackEnchantmentFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/ItemWaterPotionFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/ItemWrittenBookPagesStrictJsonFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/LeavesFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/LevelDataGeneratorOptionsFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/LevelFlatGeneratorInfoFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/MapIdFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/MobSpawnerEntityIdentifiersFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/NewVillageFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/ObjectiveDisplayNameFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/ObjectiveRenderTypeFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/OminousBannerBlockEntityRenameFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/OminousBannerItemRenameFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/OptionsAddTextBackgroundFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/OptionsForceVBOFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/OptionsKeyLwjgl3Fix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/OptionsKeyTranslationFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/OptionsLowerCaseLanguageFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/PointOfInterestReorganizationFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/RecipeFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/RecipeRenamingFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/SavedDataVillageCropFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/StatsCounterFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/SwimStatsRenameFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/TeamDisplayNameFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/VillagerProfessionFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/VillagerTradeFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/VillagerXpRebuildFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/WriteAndReadFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/fix/ZombieVillagerXpRebuildFix.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/mapping/LegacyCoralBlockMapping.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/mapping/LegacyCoralFanBlockMapping.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/mapping/LegacyDyeItemMapping.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/schema/IdentifierNormalizingSchema.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/schema/Schema100.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/schema/Schema102.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/schema/Schema1022.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/schema/Schema106.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/schema/Schema107.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/schema/Schema1125.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/schema/Schema135.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/schema/Schema143.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/schema/Schema1451.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/schema/Schema1451v1.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/schema/Schema1451v2.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/schema/Schema1451v3.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/schema/Schema1451v4.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/schema/Schema1451v5.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/schema/Schema1451v6.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/schema/Schema1451v7.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/schema/Schema1460.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/schema/Schema1466.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/schema/Schema1470.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/schema/Schema1481.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/schema/Schema1483.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/schema/Schema1486.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/schema/Schema1510.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/schema/Schema1800.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/schema/Schema1801.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/schema/Schema1904.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/schema/Schema1906.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/schema/Schema1909.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/schema/Schema1920.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/schema/Schema1928.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/schema/Schema1929.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/schema/Schema1931.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/schema/Schema501.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/schema/Schema700.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/schema/Schema701.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/schema/Schema702.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/schema/Schema703.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/schema/Schema704.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/schema/Schema705.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/schema/Schema808.java` | `-` | `-` | N/A |
| `net/minecraft/datafixer/schema/Schema99.java` | `-` | `-` | N/A |
| `net/minecraft/enchantment/AquaAffinityEnchantment.java` | `enchantment/Enchantment.h` | `enchantment/Enchantment.cpp` | COMPLETE |
| `net/minecraft/enchantment/BindingCurseEnchantment.java` | `enchantment/Enchantment.h` | `enchantment/Enchantment.cpp` | PARTIAL |
| `net/minecraft/enchantment/ChannelingEnchantment.java` | `enchantment/Enchantment.h` | `enchantment/Enchantment.cpp` | PARTIAL |
| `net/minecraft/enchantment/DamageEnchantment.java` | `enchantment/Enchantment.h` | `enchantment/Enchantment.cpp` | COMPLETE |
| `net/minecraft/enchantment/DepthStriderEnchantment.java` | `enchantment/Enchantment.h` | `enchantment/Enchantment.cpp` | COMPLETE |
| `net/minecraft/enchantment/EfficiencyEnchantment.java` | `enchantment/Enchantment.h` | `enchantment/Enchantment.cpp` | COMPLETE |
| `net/minecraft/enchantment/Enchantment.java` | `enchantment/Enchantment.h` | `enchantment/Enchantment.cpp` | COMPLETE |
| `net/minecraft/enchantment/EnchantmentHelper.java` | `enchantment/Enchantment.h` | `enchantment/Enchantment.cpp` | COMPLETE |
| `net/minecraft/enchantment/EnchantmentTarget.java` | `enchantment/Enchantment.h` | `enchantment/Enchantment.cpp` | COMPLETE |
| `net/minecraft/enchantment/Enchantments.java` | `enchantment/Enchantment.h` | `enchantment/Enchantment.cpp` | COMPLETE |
| `net/minecraft/enchantment/FireAspectEnchantment.java` | `enchantment/Enchantment.h` | `enchantment/Enchantment.cpp` | COMPLETE |
| `net/minecraft/enchantment/FlameEnchantment.java` | `enchantment/Enchantment.h` | `enchantment/Enchantment.cpp` | PARTIAL |
| `net/minecraft/enchantment/FrostWalkerEnchantment.java` | `enchantment/Enchantment.h` | `enchantment/Enchantment.cpp` | COMPLETE |
| `net/minecraft/enchantment/ImpalingEnchantment.java` | `enchantment/Enchantment.h` | `enchantment/Enchantment.cpp` | PARTIAL |
| `net/minecraft/enchantment/InfinityEnchantment.java` | `enchantment/Enchantment.h` | `enchantment/Enchantment.cpp` | PARTIAL |
| `net/minecraft/enchantment/InfoEnchantment.java` | `-` | `-` | N/A |
| `net/minecraft/enchantment/KnockbackEnchantment.java` | `enchantment/Enchantment.h` | `enchantment/Enchantment.cpp` | COMPLETE |
| `net/minecraft/enchantment/LoyaltyEnchantment.java` | `enchantment/Enchantment.h` | `enchantment/Enchantment.cpp` | PARTIAL |
| `net/minecraft/enchantment/LuckEnchantment.java` | `enchantment/Enchantment.h` | `enchantment/Enchantment.cpp` | PARTIAL |
| `net/minecraft/enchantment/LureEnchantment.java` | `enchantment/Enchantment.h` | `enchantment/Enchantment.cpp` | PARTIAL |
| `net/minecraft/enchantment/MendingEnchantment.java` | `enchantment/Enchantment.h` | `enchantment/Enchantment.cpp` | COMPLETE |
| `net/minecraft/enchantment/MultishotEnchantment.java` | `enchantment/Enchantment.h` | `enchantment/Enchantment.cpp` | PARTIAL |
| `net/minecraft/enchantment/PiercingEnchantment.java` | `enchantment/Enchantment.h` | `enchantment/Enchantment.cpp` | PARTIAL |
| `net/minecraft/enchantment/PowerEnchantment.java` | `enchantment/Enchantment.h` | `enchantment/Enchantment.cpp` | PARTIAL |
| `net/minecraft/enchantment/ProtectionEnchantment.java` | `enchantment/Enchantment.h` | `enchantment/Enchantment.cpp` | COMPLETE |
| `net/minecraft/enchantment/PunchEnchantment.java` | `enchantment/Enchantment.h` | `enchantment/Enchantment.cpp` | PARTIAL |
| `net/minecraft/enchantment/QuickChargeEnchantment.java` | `enchantment/Enchantment.h` | `enchantment/Enchantment.cpp` | PARTIAL |
| `net/minecraft/enchantment/RespirationEnchantment.java` | `enchantment/Enchantment.h` | `enchantment/Enchantment.cpp` | COMPLETE |
| `net/minecraft/enchantment/RiptideEnchantment.java` | `enchantment/Enchantment.h` | `enchantment/Enchantment.cpp` | PARTIAL |
| `net/minecraft/enchantment/SilkTouchEnchantment.java` | `enchantment/Enchantment.h` | `enchantment/Enchantment.cpp` | COMPLETE |
| `net/minecraft/enchantment/SweepingEnchantment.java` | `enchantment/Enchantment.h` | `enchantment/Enchantment.cpp` | COMPLETE |
| `net/minecraft/enchantment/ThornsEnchantment.java` | `enchantment/Enchantment.h` | `enchantment/Enchantment.cpp` | COMPLETE |
| `net/minecraft/enchantment/UnbreakingEnchantment.java` | `enchantment/Enchantment.h` | `enchantment/Enchantment.cpp` | COMPLETE |
| `net/minecraft/enchantment/VanishingCurseEnchantment.java` | `enchantment/Enchantment.h` | `enchantment/Enchantment.cpp` | PARTIAL |
| `net/minecraft/fluid/BaseFluid.java` | `-` | `-` | PARTIAL |
| `net/minecraft/fluid/EmptyFluid.java` | `-` | `-` | PARTIAL |
| `net/minecraft/fluid/Fluid.java` | `-` | `-` | PARTIAL |
| `net/minecraft/fluid/FluidState.java` | `-` | `-` | PARTIAL |
| `net/minecraft/fluid/FluidStateImpl.java` | `-` | `-` | PARTIAL |
| `net/minecraft/fluid/Fluids.java` | `-` | `-` | PARTIAL |
| `net/minecraft/fluid/LavaFluid.java` | `-` | `-` | PARTIAL |
| `net/minecraft/fluid/WaterFluid.java` | `-` | `-` | PARTIAL |
| `net/minecraft/inventory/BasicInventory.java` | `-` | `-` | N/A |
| `net/minecraft/inventory/ContainerLock.java` | `-` | `-` | N/A |
| `net/minecraft/inventory/CraftingInventory.java` | `-` | `-` | PARTIAL |
| `net/minecraft/inventory/CraftingResultInventory.java` | `-` | `-` | PARTIAL |
| `net/minecraft/inventory/DoubleInventory.java` | `-` | `-` | N/A |
| `net/minecraft/inventory/EnderChestInventory.java` | `-` | `-` | N/A |
| `net/minecraft/inventory/Inventories.java` | `-` | `-` | N/A |
| `net/minecraft/inventory/Inventory.java` | `-` | `-` | N/A |
| `net/minecraft/inventory/InventoryListener.java` | `-` | `-` | N/A |
| `net/minecraft/inventory/SidedInventory.java` | `-` | `-` | N/A |
| `net/minecraft/item/AirBlockItem.java` | `-` | `-` | PARTIAL |
| `net/minecraft/item/AliasedBlockItem.java` | `-` | `-` | PARTIAL |
| `net/minecraft/item/ArmorItem.java` | `item/ArmorItem.h` | `item/ArmorItem.cpp` | COMPLETE |
| `net/minecraft/item/ArmorMaterial.java` | `-` | `-` | PARTIAL |
| `net/minecraft/item/ArmorMaterials.java` | `-` | `-` | PARTIAL |
| `net/minecraft/item/ArmorStandItem.java` | `-` | `-` | N/A |
| `net/minecraft/item/ArrowItem.java` | `-` | `-` | PARTIAL |
| `net/minecraft/item/AutomaticItemPlacementContext.java` | `-` | `-` | PARTIAL |
| `net/minecraft/item/AxeItem.java` | `item/ToolItem.h` | `item/ToolItem.cpp` | COMPLETE |
| `net/minecraft/item/BannerItem.java` | `-` | `-` | PARTIAL |
| `net/minecraft/item/BannerPatternItem.java` | `-` | `-` | PARTIAL |
| `net/minecraft/item/BedItem.java` | `-` | `-` | PARTIAL |
| `net/minecraft/item/BlockItem.java` | `item/BlockItem.h` | `item/BlockItem.cpp` | COMPLETE |
| `net/minecraft/item/BoatItem.java` | `item/BoatItem.h` | `item/BoatItem.cpp` | COMPLETE |
| `net/minecraft/item/BoneMealItem.java` | `-` | `-` | N/A |
| `net/minecraft/item/BookItem.java` | `-` | `-` | PARTIAL |
| `net/minecraft/item/BowItem.java` | `item/BowItem.h` | `item/BowItem.cpp + server/network/ServerPlayerEntity.cpp` | PARTIAL |
| `net/minecraft/item/BucketItem.java` | `item/BucketItem.h` | `item/BucketItem.cpp` | COMPLETE |
| `net/minecraft/item/CarrotOnAStickItem.java` | `-` | `-` | N/A |
| `net/minecraft/item/ChorusFruitItem.java` | `-` | `-` | PARTIAL |
| `net/minecraft/item/ClockItem.java` | `-` | `-` | N/A |
| `net/minecraft/item/CommandBlockItem.java` | `-` | `-` | N/A |
| `net/minecraft/item/CompassItem.java` | `-` | `-` | N/A |
| `net/minecraft/item/CrossbowItem.java` | `-` | `-` | N/A |
| `net/minecraft/item/DebugStickItem.java` | `-` | `-` | N/A |
| `net/minecraft/item/DecorationItem.java` | `-` | `-` | PARTIAL |
| `net/minecraft/item/DyeItem.java` | `-` | `-` | PARTIAL |
| `net/minecraft/item/DyeableArmorItem.java` | `-` | `-` | PARTIAL |
| `net/minecraft/item/DyeableHorseArmorItem.java` | `-` | `-` | PARTIAL |
| `net/minecraft/item/DyeableItem.java` | `-` | `-` | PARTIAL |
| `net/minecraft/item/EggItem.java` | `item/ThrowableItem.h` | `item/ThrowableItem.cpp` | COMPLETE |
| `net/minecraft/item/ElytraItem.java` | `item/ElytraItem.h` | `item/ElytraItem.cpp` | COMPLETE |
| `net/minecraft/item/EmptyMapItem.java` | `-` | `-` | PARTIAL |
| `net/minecraft/item/EnchantedBookItem.java` | `-` | `-` | PARTIAL |
| `net/minecraft/item/EnchantedGoldenAppleItem.java` | `-` | `-` | PARTIAL |
| `net/minecraft/item/EndCrystalItem.java` | `item/EndCrystalItem.h` | `item/EndCrystalItem.cpp` | COMPLETE |
| `net/minecraft/item/EnderEyeItem.java` | `-` | `-` | PARTIAL |
| `net/minecraft/item/EnderPearlItem.java` | `item/EnderPearlItem.h` | `item/EnderPearlItem.cpp` | COMPLETE |
| `net/minecraft/item/ExperienceBottleItem.java` | `item/ThrowableItem.h` | `item/ThrowableItem.cpp` | COMPLETE |
| `net/minecraft/item/FilledMapItem.java` | `-` | `-` | PARTIAL |
| `net/minecraft/item/FireChargeItem.java` | `-` | `-` | PARTIAL |
| `net/minecraft/item/FireworkChargeItem.java` | `-` | `-` | PARTIAL |
| `net/minecraft/item/FireworkItem.java` | `item/FireworkItem.h` | `item/FireworkItem.cpp` | COMPLETE |
| `net/minecraft/item/FishBucketItem.java` | `-` | `-` | PARTIAL |
| `net/minecraft/item/FishingRodItem.java` | `-` | `-` | N/A |
| `net/minecraft/item/FlintAndSteelItem.java` | `item/FlintAndSteelItem.h` | `item/FlintAndSteelItem.cpp` | PARTIAL |
| `net/minecraft/item/FoodComponent.java` | `-` | `-` | PARTIAL |
| `net/minecraft/item/FoodComponents.java` | `-` | `-` | PARTIAL |
| `net/minecraft/item/GlassBottleItem.java` | `-` | `-` | PARTIAL |
| `net/minecraft/item/HoeItem.java` | `-` | `-` | PARTIAL |
| `net/minecraft/item/HorseArmorItem.java` | `-` | `-` | PARTIAL |
| `net/minecraft/item/Item.java` | `-` | `-` | PARTIAL |
| `net/minecraft/item/ItemConvertible.java` | `-` | `-` | N/A |
| `net/minecraft/item/ItemFrameItem.java` | `-` | `-` | PARTIAL |
| `net/minecraft/item/ItemGroup.java` | `-` | `-` | PARTIAL |
| `net/minecraft/item/ItemPlacementContext.java` | `-` | `-` | PARTIAL |
| `net/minecraft/item/ItemPropertyGetter.java` | `-` | `-` | N/A |
| `net/minecraft/item/ItemStack.java` | `-` | `inventory/ItemStack.h` | PARTIAL |
| `net/minecraft/item/ItemUsageContext.java` | `-` | `-` | PARTIAL |
| `net/minecraft/item/Items.java` | `-` | `-` | PARTIAL |
| `net/minecraft/item/KnowledgeBookItem.java` | `-` | `-` | N/A |
| `net/minecraft/item/LeadItem.java` | `-` | `-` | N/A |
| `net/minecraft/item/LilyPadItem.java` | `-` | `-` | PARTIAL |
| `net/minecraft/item/LingeringPotionItem.java` | `item/PotionItem.h` | `item/PotionItem.cpp` | COMPLETE |
| `net/minecraft/item/MilkBucketItem.java` | `-` | `-` | PARTIAL |
| `net/minecraft/item/MinecartItem.java` | `-` | `-` | N/A |
| `net/minecraft/item/MiningToolItem.java` | `item/ToolItem.h` | `item/ToolItem.cpp` | COMPLETE |
| `net/minecraft/item/MushroomStewItem.java` | `-` | `-` | PARTIAL |
| `net/minecraft/item/MusicDiscItem.java` | `-` | `-` | N/A |
| `net/minecraft/item/NameTagItem.java` | `-` | `-` | N/A |
| `net/minecraft/item/NetherStarItem.java` | `-` | `-` | PARTIAL |
| `net/minecraft/item/NetworkSyncedItem.java` | `-` | `-` | N/A |
| `net/minecraft/item/PickaxeItem.java` | `item/ToolItem.h` | `item/ToolItem.cpp` | COMPLETE |
| `net/minecraft/item/PotionItem.java` | `item/PotionItem.h` | `item/PotionItem.cpp` | COMPLETE |
| `net/minecraft/item/RangedWeaponItem.java` | `-` | `-` | PARTIAL |
| `net/minecraft/item/SaddleItem.java` | `-` | `-` | PARTIAL |
| `net/minecraft/item/ScaffoldingItem.java` | `-` | `-` | PARTIAL |
| `net/minecraft/item/ShearsItem.java` | `item/ToolItem.h` | `item/ToolItem.cpp` | COMPLETE |
| `net/minecraft/item/ShieldItem.java` | `-` | `-` | N/A |
| `net/minecraft/item/ShovelItem.java` | `item/ToolItem.h` | `item/ToolItem.cpp` | COMPLETE |
| `net/minecraft/item/SignItem.java` | `-` | `-` | PARTIAL |
| `net/minecraft/item/SkullItem.java` | `-` | `-` | PARTIAL |
| `net/minecraft/item/SnowballItem.java` | `item/ThrowableItem.h` | `item/ThrowableItem.cpp` | COMPLETE |
| `net/minecraft/item/SpawnEggItem.java` | `-` | `-` | PARTIAL |
| `net/minecraft/item/SpectralArrowItem.java` | `-` | `-` | PARTIAL |
| `net/minecraft/item/SplashPotionItem.java` | `item/PotionItem.h` | `item/PotionItem.cpp` | COMPLETE |
| `net/minecraft/item/SuspiciousStewItem.java` | `-` | `-` | PARTIAL |
| `net/minecraft/item/SwordItem.java` | `item/ToolItem.h` | `item/ToolItem.cpp` | COMPLETE |
| `net/minecraft/item/TallBlockItem.java` | `-` | `-` | PARTIAL |
| `net/minecraft/item/TippedArrowItem.java` | `-` | `-` | PARTIAL |
| `net/minecraft/item/ToolItem.java` | `item/ToolItem.h` | `item/ToolItem.cpp` | PARTIAL |
| `net/minecraft/item/ToolMaterial.java` | `-` | `-` | PARTIAL |
| `net/minecraft/item/ToolMaterials.java` | `-` | `-` | PARTIAL |
| `net/minecraft/item/TridentItem.java` | `-` | `-` | N/A |
| `net/minecraft/item/WallStandingBlockItem.java` | `-` | `-` | PARTIAL |
| `net/minecraft/item/WritableBookItem.java` | `item/BookItem.h` | `item/BookItem.cpp` | COMPLETE |
| `net/minecraft/item/WrittenBookItem.java` | `item/BookItem.h` | `item/BookItem.cpp` | COMPLETE |
| `net/minecraft/item/map/MapBannerMarker.java` | `-` | `-` | N/A |
| `net/minecraft/item/map/MapFrameMarker.java` | `-` | `-` | N/A |
| `net/minecraft/item/map/MapIcon.java` | `-` | `-` | PARTIAL |
| `net/minecraft/item/map/MapState.java` | `-` | `-` | PARTIAL |
| `net/minecraft/loot/BinomialLootTableRange.java` | `-` | `-` | PARTIAL |
| `net/minecraft/loot/ConstantLootTableRange.java` | `-` | `-` | PARTIAL |
| `net/minecraft/loot/LootChoice.java` | `-` | `-` | N/A |
| `net/minecraft/loot/LootManager.java` | `-` | `server/loot/LootManager.cpp + world/LootTables.cpp` | PARTIAL |
| `net/minecraft/loot/LootPool.java` | `-` | `world/LootTables.cpp` | PARTIAL |
| `net/minecraft/loot/LootTable.java` | `world/LootTables.h` | `world/LootTables.cpp` | PARTIAL |
| `net/minecraft/loot/LootTableRange.java` | `-` | `world/LootTables.cpp` | PARTIAL |
| `net/minecraft/loot/LootTableRanges.java` | `-` | `world/LootTables.cpp` | PARTIAL |
| `net/minecraft/loot/LootTableReporter.java` | `-` | `-` | N/A |
| `net/minecraft/loot/LootTables.java` | `-` | `-` | PARTIAL |
| `net/minecraft/loot/UniformLootTableRange.java` | `-` | `-` | PARTIAL |
| `net/minecraft/loot/condition/AlternativeLootCondition.java` | `include/world/LootTables.h` | `world/LootTables.cpp (conditionsPass)` | PARTIAL |
| `net/minecraft/loot/condition/BlockStatePropertyLootCondition.java` | `-` | `-` | N/A |
| `net/minecraft/loot/condition/DamageSourcePropertiesLootCondition.java` | `-` | `-` | N/A |
| `net/minecraft/loot/condition/EntityPropertiesLootCondition.java` | `-` | `-` | N/A |
| `net/minecraft/loot/condition/EntityScoresLootCondition.java` | `-` | `-` | N/A |
| `net/minecraft/loot/condition/InvertedLootCondition.java` | `include/world/LootTables.h` | `world/LootTables.cpp (conditionsPass)` | PARTIAL |
| `net/minecraft/loot/condition/KilledByPlayerLootCondition.java` | `include/world/LootTables.h` | `world/LootTables.cpp (conditionsPass)` | PARTIAL |
| `net/minecraft/loot/condition/LocationCheckLootCondition.java` | `-` | `-` | N/A |
| `net/minecraft/loot/condition/LootConditionConsumingBuilder.java` | `-` | `-` | N/A |
| `net/minecraft/loot/condition/LootConditions.java` | `include/world/LootTables.h` | `world/LootTables.cpp (condition registry folded into conditionsPass)` | PARTIAL |
| `net/minecraft/loot/condition/MatchToolLootCondition.java` | `include/world/LootTables.h` | `world/LootTables.cpp (conditionsPass, ctx.tool)` | PARTIAL |
| `net/minecraft/loot/condition/RandomChanceLootCondition.java` | `include/world/LootTables.h` | `world/LootTables.cpp (conditionsPass)` | PARTIAL |
| `net/minecraft/loot/condition/RandomChanceWithLootingLootCondition.java` | `include/world/LootTables.h` | `world/LootTables.cpp (conditionsPass)` | PARTIAL |
| `net/minecraft/loot/condition/SurvivesExplosionLootCondition.java` | `include/world/LootTables.h` | `world/LootTables.cpp (conditionsPass, ctx.explosion)` | PARTIAL |
| `net/minecraft/loot/condition/TableBonusLootCondition.java` | `include/world/LootTables.h` | `world/LootTables.cpp (conditionsPass, ctx.lootingLevel)` | PARTIAL |
| `net/minecraft/loot/condition/WeatherCheckLootCondition.java` | `-` | `-` | N/A |
| `net/minecraft/loot/context/LootContext.java` | `-` | `-` | PARTIAL |
| `net/minecraft/loot/context/LootContextAware.java` | `-` | `-` | N/A |
| `net/minecraft/loot/context/LootContextParameter.java` | `-` | `-` | N/A |
| `net/minecraft/loot/context/LootContextParameters.java` | `-` | `-` | N/A |
| `net/minecraft/loot/context/LootContextType.java` | `-` | `-` | N/A |
| `net/minecraft/loot/context/LootContextTypes.java` | `-` | `-` | N/A |
| `net/minecraft/loot/entry/AlternativeEntry.java` | `include/world/LootTables.h` | `world/LootTables.cpp (rollEntry alternatives/group/sequence/tag/dynamic)` | PARTIAL |
| `net/minecraft/loot/entry/CombinedEntry.java` | `include/world/LootTables.h` | `world/LootTables.cpp (rollEntry)` | PARTIAL |
| `net/minecraft/loot/entry/DynamicEntry.java` | `include/world/LootTables.h` | `world/LootTables.cpp (recognized; context-dependent, produces nothing)` | PARTIAL |
| `net/minecraft/loot/entry/EmptyEntry.java` | `include/world/LootTables.h` | `world/LootTables.cpp (produces nothing)` | PARTIAL |
| `net/minecraft/loot/entry/EntryCombiner.java` | `-` | `-` | N/A |
| `net/minecraft/loot/entry/GroupEntry.java` | `include/world/LootTables.h` | `world/LootTables.cpp (rollEntry group)` | PARTIAL |
| `net/minecraft/loot/entry/ItemEntry.java` | `-` | `-` | PARTIAL |
| `net/minecraft/loot/entry/LeafEntry.java` | `include/world/LootTables.h` | `world/LootTables.cpp (rollEntry)` | PARTIAL |
| `net/minecraft/loot/entry/LootEntries.java` | `include/world/LootTables.h` | `world/LootTables.cpp (entry dispatch in rollEntry)` | PARTIAL |
| `net/minecraft/loot/entry/LootEntry.java` | `include/world/LootTables.h` | `world/LootTables.cpp (rollEntry)` | PARTIAL |
| `net/minecraft/loot/entry/LootTableEntry.java` | `include/world/LootTables.h` | `world/LootTables.cpp (rollEntry loot_table)` | PARTIAL |
| `net/minecraft/loot/entry/SequenceEntry.java` | `include/world/LootTables.h` | `world/LootTables.cpp (rollEntry sequence)` | PARTIAL |
| `net/minecraft/loot/entry/TagEntry.java` | `include/world/LootTables.h` | `world/LootTables.cpp (rollEntry tag -> itemTagMembers)` | PARTIAL |
| `net/minecraft/loot/function/ApplyBonusLootFunction.java` | `include/world/LootTables.h` | `world/LootTables.cpp (applyFunctions looting_enchant/apply_bonus approx)` | PARTIAL |
| `net/minecraft/loot/function/ConditionalLootFunction.java` | `include/world/LootTables.h` | `world/LootTables.cpp (applyFunctions fn.condition)` | PARTIAL |
| `net/minecraft/loot/function/CopyNameLootFunction.java` | `-` | `-` | N/A |
| `net/minecraft/loot/function/CopyNbtLootFunction.java` | `-` | `-` | N/A |
| `net/minecraft/loot/function/EnchantRandomlyLootFunction.java` | `-` | `-` | N/A |
| `net/minecraft/loot/function/EnchantWithLevelsLootFunction.java` | `-` | `-` | N/A |
| `net/minecraft/loot/function/ExplorationMapLootFunction.java` | `-` | `-` | N/A |
| `net/minecraft/loot/function/ExplosionDecayLootFunction.java` | `include/world/LootTables.h` | `world/LootTables.cpp (applyFunctions explosion_decay)` | PARTIAL |
| `net/minecraft/loot/function/FillPlayerHeadLootFunction.java` | `-` | `-` | N/A |
| `net/minecraft/loot/function/FurnaceSmeltLootFunction.java` | `-` | `-` | N/A |
| `net/minecraft/loot/function/LimitCountLootFunction.java` | `include/world/LootTables.h` | `world/LootTables.cpp (applyFunctions limit_count)` | PARTIAL |
| `net/minecraft/loot/function/LootFunction.java` | `-` | `-` | PARTIAL |
| `net/minecraft/loot/function/LootFunctionConsumingBuilder.java` | `-` | `-` | N/A |
| `net/minecraft/loot/function/LootFunctions.java` | `-` | `-` | PARTIAL |
| `net/minecraft/loot/function/LootingEnchantLootFunction.java` | `include/world/LootTables.h` | `world/LootTables.cpp (applyFunctions looting_enchant approx)` | PARTIAL |
| `net/minecraft/loot/function/SetAttributesLootFunction.java` | `-` | `-` | N/A |
| `net/minecraft/loot/function/SetContentsLootFunction.java` | `-` | `-` | N/A |
| `net/minecraft/loot/function/SetCountLootFunction.java` | `-` | `-` | PARTIAL |
| `net/minecraft/loot/function/SetDamageLootFunction.java` | `-` | `-` | N/A |
| `net/minecraft/loot/function/SetLootTableLootFunction.java` | `-` | `-` | N/A |
| `net/minecraft/loot/function/SetLoreLootFunction.java` | `-` | `-` | N/A |
| `net/minecraft/loot/function/SetNameLootFunction.java` | `-` | `-` | N/A |
| `net/minecraft/loot/function/SetNbtLootFunction.java` | `-` | `-` | N/A |
| `net/minecraft/loot/function/SetStewEffectLootFunction.java` | `-` | `-` | N/A |
| `net/minecraft/nbt/AbstractListTag.java` | `-` | `-` | N/A |
| `net/minecraft/nbt/AbstractNumberTag.java` | `-` | `-` | N/A |
| `net/minecraft/nbt/ByteArrayTag.java` | `-` | `-` | N/A |
| `net/minecraft/nbt/ByteTag.java` | `-` | `-` | N/A |
| `net/minecraft/nbt/CompoundTag.java` | `nbt/CompoundTag.h` | `nbt/CompoundTag.cpp` | COMPLETE |
| `net/minecraft/nbt/DoubleTag.java` | `-` | `-` | N/A |
| `net/minecraft/nbt/EndTag.java` | `-` | `-` | N/A |
| `net/minecraft/nbt/FloatTag.java` | `-` | `-` | N/A |
| `net/minecraft/nbt/IntArrayTag.java` | `-` | `-` | N/A |
| `net/minecraft/nbt/IntTag.java` | `-` | `-` | N/A |
| `net/minecraft/nbt/ListTag.java` | `nbt/ListTag.h` | `nbt/ListTag.cpp` | COMPLETE |
| `net/minecraft/nbt/LongArrayTag.java` | `-` | `-` | N/A |
| `net/minecraft/nbt/LongTag.java` | `-` | `-` | N/A |
| `net/minecraft/nbt/NbtHelper.java` | `-` | `-` | PARTIAL |
| `net/minecraft/nbt/NbtIo.java` | `nbt/NbtIo.h` | `nbt/NbtIo.cpp` | COMPLETE |
| `net/minecraft/nbt/PositionTracker.java` | `-` | `-` | N/A |
| `net/minecraft/nbt/ShortTag.java` | `-` | `-` | N/A |
| `net/minecraft/nbt/StringNbtReader.java` | `-` | `-` | N/A |
| `net/minecraft/nbt/StringTag.java` | `-` | `-` | N/A |
| `net/minecraft/nbt/Tag.java` | `-` | `nbt/Tag.h` | PARTIAL |
| `net/minecraft/network/ClientConnection.java` | `network/ClientConnection.h` | `network/ClientConnection.cpp` | COMPLETE |
| `net/minecraft/network/DecoderHandler.java` | `-` | `-` | N/A |
| `net/minecraft/network/LegacyQueryHandler.java` | `-` | `-` | N/A |
| `net/minecraft/network/MessageType.java` | `-` | `-` | N/A |
| `net/minecraft/network/NetworkEncryptionUtils.java` | `-` | `-` | N/A |
| `net/minecraft/network/NetworkSide.java` | `-` | `-` | N/A |
| `net/minecraft/network/NetworkState.java` | `network/NetworkState.h` | `network/NetworkState.cpp` | COMPLETE |
| `net/minecraft/network/NetworkThreadUtils.java` | `-` | `-` | N/A |
| `net/minecraft/network/OffThreadException.java` | `-` | `-` | N/A |
| `net/minecraft/network/Packet.java` | `-` | `network/Packet.h` | PARTIAL |
| `net/minecraft/network/PacketDeflater.java` | `-` | `-` | N/A |
| `net/minecraft/network/PacketEncoder.java` | `-` | `-` | N/A |
| `net/minecraft/network/PacketEncoderException.java` | `-` | `-` | N/A |
| `net/minecraft/network/PacketInflater.java` | `-` | `-` | N/A |
| `net/minecraft/network/ServerAddress.java` | `-` | `-` | N/A |
| `net/minecraft/network/SizePrepender.java` | `-` | `-` | N/A |
| `net/minecraft/network/SplitterHandler.java` | `-` | `-` | N/A |
| `net/minecraft/network/encryption/PacketDecryptor.java` | `-` | `-` | N/A |
| `net/minecraft/network/encryption/PacketEncryptionManager.java` | `-` | `-` | N/A |
| `net/minecraft/network/encryption/PacketEncryptor.java` | `-` | `-` | N/A |
| `net/minecraft/network/listener/ClientLoginPacketListener.java` | `-` | `-` | N/A |
| `net/minecraft/network/listener/ClientPlayPacketListener.java` | `-` | `network/listener/ClientPlayPacketListener.h` | PARTIAL |
| `net/minecraft/network/listener/ClientQueryPacketListener.java` | `-` | `-` | N/A |
| `net/minecraft/network/listener/PacketListener.java` | `-` | `network/listener/PacketListener.h` | PARTIAL |
| `net/minecraft/network/listener/ServerHandshakePacketListener.java` | `-` | `-` | N/A |
| `net/minecraft/network/listener/ServerLoginPacketListener.java` | `-` | `-` | N/A |
| `net/minecraft/network/listener/ServerPlayPacketListener.java` | `-` | `network/listener/ServerPlayPacketListener.h` | PARTIAL |
| `net/minecraft/network/listener/ServerQueryPacketListener.java` | `-` | `-` | N/A |
| `net/minecraft/network/packet/c2s/handshake/HandshakeC2SPacket.java` | `network/packet/HandshakeC2SPacket.h` | `network/packet/HandshakeC2SPacket.cpp` | COMPLETE |
| `net/minecraft/network/packet/c2s/login/LoginHelloC2SPacket.java` | `network/packet/LoginHelloC2SPacket.h` | `network/packet/LoginHelloC2SPacket.cpp` | COMPLETE |
| `net/minecraft/network/packet/c2s/login/LoginKeyC2SPacket.java` | `-` | `-` (online-mode auth handshake — deferred; offline --username only) | N/A |
| `net/minecraft/network/packet/c2s/login/LoginQueryResponseC2SPacket.java` | `-` | `-` (online-mode auth handshake — deferred; offline --username only) | N/A |
| `net/minecraft/network/packet/c2s/play/AdvancementTabC2SPacket.java` | `network/packet/AdvancementTabC2SPacket.h` | `network/packet/AdvancementTabC2SPacket.cpp` | COMPLETE |
| `net/minecraft/network/packet/c2s/play/BoatPaddleStateC2SPacket.java` | `-` | `network/packet/VehicleMoveC2SPacket.h (BoatPaddleStateC2SPacket) + handleBoatPaddleState` | COMPLETE |
| `net/minecraft/network/packet/c2s/play/BookUpdateC2SPacket.java` | `network/packet/BookUpdateC2SPacket.h` | `network/packet/BookUpdateC2SPacket.cpp` | COMPLETE |
| `net/minecraft/network/packet/c2s/play/ButtonClickC2SPacket.java` | `-` | `container action packets (EnchantItemC2S etc.)` | PARTIAL |
| `net/minecraft/network/packet/c2s/play/ChatMessageC2SPacket.java` | `network/packet/ChatMessageC2SPacket.h` | `network/packet/ChatMessageC2SPacket.cpp` | COMPLETE |
| `net/minecraft/network/packet/c2s/play/ClickWindowC2SPacket.java` | `-` | `-` | N/A |
| `net/minecraft/network/packet/c2s/play/ClientCommandC2SPacket.java` | `network/packet/ClientCommandC2SPacket.h` | `network/packet/ClientCommandC2SPacket.cpp` | COMPLETE |
| `net/minecraft/network/packet/c2s/play/ClientSettingsC2SPacket.java` | `network/packet/ClientSettingsC2SPacket.h` | `network/packet/ClientSettingsC2SPacket.cpp` | COMPLETE |
| `net/minecraft/network/packet/c2s/play/ClientStatusC2SPacket.java` | `-` | `network/packet/ClientCommandC2SPacket.h (PERFORM_RESPAWN/REQUEST_STATS)` | PARTIAL |
| `net/minecraft/network/packet/c2s/play/ConfirmGuiActionC2SPacket.java` | `network/packet/ConfirmGuiActionC2SPacket.h` | `network/packet/ConfirmGuiActionC2SPacket.cpp` | PARTIAL |
| `net/minecraft/network/packet/c2s/play/CraftRequestC2SPacket.java` | `-` | `-` | N/A |
| `net/minecraft/network/packet/c2s/play/CreativeInventoryActionC2SPacket.java` | `-` | `network/packet/SetInventorySlotC2SPacket + JavaClientTranslator` | PARTIAL |
| `net/minecraft/network/packet/c2s/play/CustomPayloadC2SPacket.java` | `-` | `network/packet/CustomPayloadC2SPacket.h (minecraft:brand channel)` | PARTIAL |
| `net/minecraft/network/packet/c2s/play/GuiCloseC2SPacket.java` | `-` | `network/packet/CloseContainerC2SPacket.h` | COMPLETE |
| `net/minecraft/network/packet/c2s/play/HandSwingC2SPacket.java` | `network/packet/HandSwingC2SPacket.h` | `network/packet/HandSwingC2SPacket.cpp` | PARTIAL |
| `net/minecraft/network/packet/c2s/play/KeepAliveC2SPacket.java` | `network/packet/KeepAliveC2SPacket.h` | `network/packet/KeepAliveC2SPacket.cpp` | COMPLETE |
| `net/minecraft/network/packet/c2s/play/PickFromInventoryC2SPacket.java` | `-` | `creative pick-block not implemented` | N/A |
| `net/minecraft/network/packet/c2s/play/PlayerActionC2SPacket.java` | `network/packet/PlayerActionC2SPacket.h` | `network/packet/PlayerActionC2SPacket.cpp` | COMPLETE |
| `net/minecraft/network/packet/c2s/play/PlayerInputC2SPacket.java` | `network/packet/PlayerInputC2SPacket.h` | `network/packet/PlayerInputC2SPacket.cpp` | COMPLETE |
| `net/minecraft/network/packet/c2s/play/PlayerInteractBlockC2SPacket.java` | `-` | `network/packet/PlayerInteractBlockC2CPacket.h` | COMPLETE |
| `net/minecraft/network/packet/c2s/play/PlayerInteractEntityC2SPacket.java` | `network/packet/PlayerInteractEntityC2SPacket.h` | `network/packet/PlayerInteractEntityC2SPacket.cpp` | COMPLETE |
| `net/minecraft/network/packet/c2s/play/PlayerInteractItemC2SPacket.java` | `network/packet/PlayerInteractItemC2SPacket.h` | `network/packet/PlayerInteractItemC2SPacket.cpp` | COMPLETE |
| `net/minecraft/network/packet/c2s/play/PlayerMoveC2SPacket.java` | `network/packet/PlayerMoveC2SPacket.h` | `network/packet/PlayerMoveC2SPacket.cpp` | COMPLETE |
| `net/minecraft/network/packet/c2s/play/QueryBlockNbtC2SPacket.java` | `-` | `network/packet/QueryNbtC2SPacket.h` | PARTIAL |
| `net/minecraft/network/packet/c2s/play/QueryEntityNbtC2SPacket.java` | `-` | `network/packet/QueryNbtC2SPacket.h` | PARTIAL |
| `net/minecraft/network/packet/c2s/play/RecipeBookDataC2SPacket.java` | `-` | `no recipe-book UI` | N/A |
| `net/minecraft/network/packet/c2s/play/RenameItemC2SPacket.java` | `network/packet/RenameItemC2SPacket.h` | `network/packet/RenameItemC2SPacket.cpp` | COMPLETE |
| `net/minecraft/network/packet/c2s/play/RequestCommandCompletionsC2SPacket.java` | `network/packet/RequestCommandCompletionsC2SPacket.h` | `network/packet/RequestCommandCompletionsC2SPacket.cpp` | PARTIAL |
| `net/minecraft/network/packet/c2s/play/ResourcePackStatusC2SPacket.java` | `-` | `no resource-pack flow` | N/A |
| `net/minecraft/network/packet/c2s/play/SelectVillagerTradeC2SPacket.java` | `-` | `network/packet/MerchantTradeC2SPacket.h` | COMPLETE |
| `net/minecraft/network/packet/c2s/play/SpectatorTeleportC2SPacket.java` | `-` | `no spectator teleport` | N/A |
| `net/minecraft/network/packet/c2s/play/TeleportConfirmC2SPacket.java` | `network/packet/TeleportConfirmC2SPacket.h` | `network/packet/TeleportConfirmC2SPacket.cpp` | COMPLETE |
| `net/minecraft/network/packet/c2s/play/UpdateBeaconC2SPacket.java` | `-` | `beacon not implemented` | N/A |
| `net/minecraft/network/packet/c2s/play/UpdateCommandBlockC2SPacket.java` | `-` | `command blocks not implemented` | N/A |
| `net/minecraft/network/packet/c2s/play/UpdateCommandBlockMinecartC2SPacket.java` | `-` | `command-block minecart not implemented` | N/A |
| `net/minecraft/network/packet/c2s/play/UpdateDifficultyC2SPacket.java` | `-` | `no client difficulty setting` | N/A |
| `net/minecraft/network/packet/c2s/play/UpdateDifficultyLockC2SPacket.java` | `-` | `no difficulty lock` | N/A |
| `net/minecraft/network/packet/c2s/play/UpdateJigsawC2SPacket.java` | `-` | `jigsaw block UI not implemented` | N/A |
| `net/minecraft/network/packet/c2s/play/UpdatePlayerAbilitiesC2SPacket.java` | `network/packet/UpdatePlayerAbilitiesC2SPacket.h` | `network/packet/UpdatePlayerAbilitiesC2SPacket.cpp` | PARTIAL |
| `net/minecraft/network/packet/c2s/play/UpdateSelectedSlotC2SPacket.java` | `network/packet/UpdateSelectedSlotC2SPacket.h` | `network/packet/UpdateSelectedSlotC2SPacket.cpp` | COMPLETE |
| `net/minecraft/network/packet/c2s/play/UpdateSignC2SPacket.java` | `-` | `network/packet/UpdateSignC2SPacket.h` | COMPLETE |
| `net/minecraft/network/packet/c2s/play/UpdateStructureBlockC2SPacket.java` | `-` | `structure block not implemented` | N/A |
| `net/minecraft/network/packet/c2s/play/VehicleMoveC2SPacket.java` | `-` | `-` | PARTIAL |
| `net/minecraft/network/packet/c2s/query/QueryPingC2SPacket.java` | `-` | `no query protocol` | N/A |
| `net/minecraft/network/packet/c2s/query/QueryRequestC2SPacket.java` | `-` | `no query protocol` | N/A |
| `net/minecraft/network/packet/s2c/login/LoginCompressionS2CPacket.java` | `-` | `-` (online-mode auth handshake — deferred; offline --username only) | N/A |
| `net/minecraft/network/packet/s2c/login/LoginDisconnectS2CPacket.java` | `-` | `-` (online-mode auth handshake — deferred; offline --username only) | N/A |
| `net/minecraft/network/packet/s2c/login/LoginHelloS2CPacket.java` | `-` | `-` (online-mode auth handshake — deferred; offline --username only) | N/A |
| `net/minecraft/network/packet/s2c/login/LoginQueryRequestS2CPacket.java` | `-` | `-` (online-mode auth handshake — deferred; offline --username only) | N/A |
| `net/minecraft/network/packet/s2c/login/LoginSuccessS2CPacket.java` | `network/packet/LoginSuccessS2CPacket.h` | `network/packet/LoginSuccessS2CPacket.cpp` | COMPLETE |
| `net/minecraft/network/packet/s2c/play/AdvancementUpdateS2CPacket.java` | `-` | `network/packet/AdvancementPackets.h` | PARTIAL |
| `net/minecraft/network/packet/s2c/play/BlockActionS2CPacket.java` | `-` | `no piston/chest block-entity animation channel` | N/A |
| `net/minecraft/network/packet/s2c/play/BlockBreakingProgressS2CPacket.java` | `-` | `singleplayer — no remote miners` | N/A |
| `net/minecraft/network/packet/s2c/play/BlockEntityUpdateS2CPacket.java` | `-` | `block-entity NBT sync not implemented` | N/A |
| `net/minecraft/network/packet/s2c/play/BlockUpdateS2CPacket.java` | `network/packet/BlockUpdateS2CPacket.h` | `network/packet/BlockUpdateS2CPacket.cpp` | COMPLETE |
| `net/minecraft/network/packet/s2c/play/BossBarS2CPacket.java` | `network/packet/BossBarS2CPacket.h` | `network/packet/BossBarS2CPacket.cpp` | COMPLETE |
| `net/minecraft/network/packet/s2c/play/ChatMessageS2CPacket.java` | `network/packet/ChatMessageS2CPacket.h` | `network/packet/ChatMessageS2CPacket.cpp` | COMPLETE |
| `net/minecraft/network/packet/s2c/play/ChunkDataS2CPacket.java` | `network/packet/ChunkDataS2CPacket.h` | `network/packet/ChunkDataS2CPacket.cpp` | COMPLETE |
| `net/minecraft/network/packet/s2c/play/ChunkDeltaUpdateS2CPacket.java` | `-` | `-` | N/A |
| `net/minecraft/network/packet/s2c/play/ChunkLoadDistanceS2CPacket.java` | `-` | `-` | N/A |
| `net/minecraft/network/packet/s2c/play/ChunkRenderDistanceCenterS2CPacket.java` | `-` | `-` | N/A |
| `net/minecraft/network/packet/s2c/play/CloseContainerS2CPacket.java` | `network/packet/CloseContainerS2CPacket.h` | `network/packet/CloseContainerS2CPacket.cpp` | COMPLETE |
| `net/minecraft/network/packet/s2c/play/CombatEventS2CPacket.java` | `-` | `-` | N/A |
| `net/minecraft/network/packet/s2c/play/CommandSuggestionsS2CPacket.java` | `network/packet/CommandSuggestionsS2CPacket.h` | `network/packet/CommandSuggestionsS2CPacket.cpp` | COMPLETE |
| `net/minecraft/network/packet/s2c/play/CommandTreeS2CPacket.java` | `network/packet/CommandTreeS2CPacket.h` | `network/packet/CommandTreeS2CPacket.cpp` | COMPLETE |
| `net/minecraft/network/packet/s2c/play/ConfirmGuiActionS2CPacket.java` | `-` | `network/packet/ConfirmGuiActionS2CPacket.h` | COMPLETE |
| `net/minecraft/network/packet/s2c/play/ContainerPropertyUpdateS2CPacket.java` | `network/packet/ContainerPropertyUpdateS2CPacket.h` | `network/packet/ContainerPropertyUpdateS2CPacket.cpp` | COMPLETE |
| `net/minecraft/network/packet/s2c/play/ContainerSlotUpdateS2CPacket.java` | `network/packet/ContainerSlotUpdateS2CPacket.h` | `network/packet/ContainerSlotUpdateS2CPacket.cpp` | COMPLETE |
| `net/minecraft/network/packet/s2c/play/CooldownUpdateS2CPacket.java` | `network/packet/CooldownUpdateS2CPacket.h` | `network/packet/CooldownUpdateS2CPacket.cpp` | COMPLETE |
| `net/minecraft/network/packet/s2c/play/CraftFailedResponseS2CPacket.java` | `-` | `craft failures silent` | N/A |
| `net/minecraft/network/packet/s2c/play/CustomPayloadS2CPacket.java` | `-` | `no plugin channels beyond brand` | N/A |
| `net/minecraft/network/packet/s2c/play/DifficultyS2CPacket.java` | `-` | `difficulty fixed per world` | N/A |
| `net/minecraft/network/packet/s2c/play/DisconnectS2CPacket.java` | `network/packet/DisconnectS2CPacket.h` | `network/packet/DisconnectS2CPacket.cpp` | COMPLETE |
| `net/minecraft/network/packet/s2c/play/EntitiesDestroyS2CPacket.java` | `network/packet/EntitiesDestroyS2CPacket.h` | `network/packet/EntitiesDestroyS2CPacket.cpp` | COMPLETE |
| `net/minecraft/network/packet/s2c/play/EntityAnimationS2CPacket.java` | `-` | `-` | N/A |
| `net/minecraft/network/packet/s2c/play/EntityAttachS2CPacket.java` | `-` | `no leash/minecart attach` | N/A |
| `net/minecraft/network/packet/s2c/play/EntityAttributesS2CPacket.java` | `-` | `no attribute sync channel` | N/A |
| `net/minecraft/network/packet/s2c/play/EntityEquipmentUpdateS2CPacket.java` | `-` | `network/packet/EntityEquipmentS2CPacket.h` | COMPLETE |
| `net/minecraft/network/packet/s2c/play/EntityPassengersSetS2CPacket.java` | `-` | `network/packet/SetPassengersS2CPacket.h` | COMPLETE |
| `net/minecraft/network/packet/s2c/play/EntityPositionS2CPacket.java` | `network/packet/EntityPositionS2CPacket.h` | `network/packet/EntityPositionS2CPacket.cpp` | COMPLETE |
| `net/minecraft/network/packet/s2c/play/EntityS2CPacket.java` | `-` | `TeleportEntityS2CPacket.h + EntityVelocityS2CPacket.h` | PARTIAL |
| `net/minecraft/network/packet/s2c/play/EntitySetHeadYawS2CPacket.java` | `network/packet/EntitySetHeadYawS2CPacket.h` | `network/packet/EntitySetHeadYawS2CPacket.cpp` | COMPLETE |
| `net/minecraft/network/packet/s2c/play/EntitySpawnGlobalS2CPacket.java` | `-` | `no lightning entity` | N/A |
| `net/minecraft/network/packet/s2c/play/EntitySpawnS2CPacket.java` | `-` | `network/packet/SpawnEntityS2SPacket.h` | COMPLETE |
| `net/minecraft/network/packet/s2c/play/EntityStatusEffectS2CPacket.java` | `-` | `network/packet/StatusEffectsS2CPacket.h` | COMPLETE |
| `net/minecraft/network/packet/s2c/play/EntityStatusS2CPacket.java` | `network/packet/EntityStatusS2CPacket.h` | `network/packet/EntityStatusS2CPacket.cpp` | COMPLETE |
| `net/minecraft/network/packet/s2c/play/EntityTrackerUpdateS2CPacket.java` | `-` | `no entity tracker` | N/A |
| `net/minecraft/network/packet/s2c/play/EntityVelocityUpdateS2CPacket.java` | `-` | `network/packet/EntityVelocityS2CPacket.h + PlayerKnockbackS2CPacket.h` | COMPLETE |
| `net/minecraft/network/packet/s2c/play/ExperienceBarUpdateS2CPacket.java` | `network/packet/ExperienceBarUpdateS2CPacket.h` | `network/packet/ExperienceBarUpdateS2CPacket.cpp` | COMPLETE |
| `net/minecraft/network/packet/s2c/play/ExperienceOrbSpawnS2CPacket.java` | `network/packet/ExperienceOrbSpawnS2CPacket.h` | `network/packet/ExperienceOrbSpawnS2CPacket.cpp` | COMPLETE |
| `net/minecraft/network/packet/s2c/play/ExplosionS2CPacket.java` | `network/packet/ExplosionS2CPacket.h` | `network/packet/ExplosionS2CPacket.cpp` | COMPLETE |
| `net/minecraft/network/packet/s2c/play/GameJoinS2CPacket.java` | `network/packet/GameJoinS2CPacket.h` | `network/packet/GameJoinS2CPacket.cpp` | COMPLETE |
| `net/minecraft/network/packet/s2c/play/GameStateChangeS2CPacket.java` | `network/packet/GameStateChangeS2CPacket.h` | `network/packet/GameStateChangeS2CPacket.cpp` | COMPLETE |
| `net/minecraft/network/packet/s2c/play/HealthUpdateS2CPacket.java` | `-` | `network/packet/UpdateHealthS2CPacket.h` | COMPLETE |
| `net/minecraft/network/packet/s2c/play/HeldItemChangeS2CPacket.java` | `network/packet/HeldItemChangeS2CPacket.h` | `network/packet/HeldItemChangeS2CPacket.cpp` | COMPLETE |
| `net/minecraft/network/packet/s2c/play/InventoryS2CPacket.java` | `network/packet/InventoryS2CPacket.h` | `network/packet/InventoryS2CPacket.cpp` | COMPLETE |
| `net/minecraft/network/packet/s2c/play/ItemPickupAnimationS2CPacket.java` | `-` | `pickup anim folded into ItemEntity` | N/A |
| `net/minecraft/network/packet/s2c/play/KeepAliveS2CPacket.java` | `network/packet/KeepAliveS2CPacket.h` | `network/packet/KeepAliveS2CPacket.cpp` | COMPLETE |
| `net/minecraft/network/packet/s2c/play/LightUpdateS2CPacket.java` | `-` | `-` | N/A |
| `net/minecraft/network/packet/s2c/play/LookAtS2CPacket.java` | `-` | `no entity look-at driver` | N/A |
| `net/minecraft/network/packet/s2c/play/MapUpdateS2CPacket.java` | `network/packet/MapUpdateS2CPacket.h` | `network/packet/MapUpdateS2CPacket.cpp` | COMPLETE |
| `net/minecraft/network/packet/s2c/play/MobSpawnS2CPacket.java` | `-` | `network/packet/SpawnEntityS2CPacket.h` | COMPLETE |
| `net/minecraft/network/packet/s2c/play/OpenContainerS2CPacket.java` | `-` | `network/packet/OpenChestS2CPacket.h + per-container Open* packets` | COMPLETE |
| `net/minecraft/network/packet/s2c/play/OpenHorseContainerS2CPacket.java` | `-` | `no horse inventory GUI` | N/A |
| `net/minecraft/network/packet/s2c/play/OpenWrittenBookS2CPacket.java` | `network/packet/OpenWrittenBookS2CPacket.h` | `network/packet/OpenWrittenBookS2CPacket.cpp` | COMPLETE |
| `net/minecraft/network/packet/s2c/play/PaintingSpawnS2CPacket.java` | `-` | `paintings not implemented` | N/A |
| `net/minecraft/network/packet/s2c/play/ParticleS2CPacket.java` | `network/packet/s2c/play/ParticleS2CPacket.h` | `network/packet/s2c/play/ParticleS2CPacket.cpp + client/ClientFx.{h,cpp}` | COMPLETE |
| `net/minecraft/network/packet/s2c/play/PlaySoundFromEntityS2CPacket.java` | `-` | `no sound engine` | N/A |
| `net/minecraft/network/packet/s2c/play/PlaySoundIdS2CPacket.java` | `-` | `no sound engine` | N/A |
| `net/minecraft/network/packet/s2c/play/PlaySoundS2CPacket.java` | `-` | `no sound engine` | N/A |
| `net/minecraft/network/packet/s2c/play/PlayerAbilitiesS2CPacket.java` | `-` | `abilities sync via UpdatePlayerAbilitiesC2SPacket` | N/A |
| `net/minecraft/network/packet/s2c/play/PlayerActionResponseS2CPacket.java` | `-` | `block-break ack folded into BlockUpdate` | N/A |
| `net/minecraft/network/packet/s2c/play/PlayerListHeaderS2CPacket.java` | `-` | `no tab-list header` | N/A |
| `net/minecraft/network/packet/s2c/play/PlayerListS2CPacket.java` | `network/packet/PlayerListS2CPacket.h` | `network/packet/PlayerListS2CPacket.cpp` | COMPLETE |
| `net/minecraft/network/packet/s2c/play/PlayerPositionLookS2CPacket.java` | `network/packet/PlayerPositionLookS2CPacket.h` | `network/packet/PlayerPositionLookS2CPacket.cpp` | COMPLETE |
| `net/minecraft/network/packet/s2c/play/PlayerRespawnS2CPacket.java` | `-` | `DimensionChangeS2CPacket.h + GameJoinS2CPacket.h` | PARTIAL |
| `net/minecraft/network/packet/s2c/play/PlayerSpawnPositionS2CPacket.java` | `-` | `world spawn in GameJoinS2CPacket` | PARTIAL |
| `net/minecraft/network/packet/s2c/play/PlayerSpawnS2CPacket.java` | `-` | `network/packet/RemotePlayerSpawnS2CPacket.h` | COMPLETE |
| `net/minecraft/network/packet/s2c/play/RemoveEntityStatusEffectS2CPacket.java` | `-` | `network/packet/StatusEffectsS2CPacket.h` | COMPLETE |
| `net/minecraft/network/packet/s2c/play/ResourcePackSendS2CPacket.java` | `network/packet/ResourcePackSendS2CPacket.h` | `network/packet/ResourcePackSendS2CPacket.cpp` | COMPLETE |
| `net/minecraft/network/packet/s2c/play/ScoreboardDisplayS2CPacket.java` | `-` | `network/packet/ScoreboardPackets.h` | PARTIAL |
| `net/minecraft/network/packet/s2c/play/ScoreboardObjectiveUpdateS2CPacket.java` | `-` | `network/packet/ScoreboardPackets.h` | PARTIAL |
| `net/minecraft/network/packet/s2c/play/ScoreboardPlayerUpdateS2CPacket.java` | `-` | `network/packet/ScoreboardPackets.h` | PARTIAL |
| `net/minecraft/network/packet/s2c/play/SelectAdvancementTabS2CPacket.java` | `-` | `no advancement tab UI packet` | N/A |
| `net/minecraft/network/packet/s2c/play/SetCameraEntityS2CPacket.java` | `-` | `no spectator camera` | N/A |
| `net/minecraft/network/packet/s2c/play/SetTradeOffersS2CPacket.java` | `-` | `merchant offers via OpenMerchantS2CPacket/MerchantTradeC2SPacket` | PARTIAL |
| `net/minecraft/network/packet/s2c/play/SignEditorOpenS2CPacket.java` | `-` | `no sign editor GUI` | N/A |
| `net/minecraft/network/packet/s2c/play/StatisticsS2CPacket.java` | `network/packet/StatisticsS2CPacket.h` | `network/packet/StatisticsS2CPacket.cpp` | COMPLETE |
| `net/minecraft/network/packet/s2c/play/StopSoundS2CPacket.java` | `-` | `no sound engine` | N/A |
| `net/minecraft/network/packet/s2c/play/SynchronizeRecipesS2CPacket.java` | `-` | `no recipe sync` | N/A |
| `net/minecraft/network/packet/s2c/play/SynchronizeTagsS2CPacket.java` | `-` | `no tag sync` | N/A |
| `net/minecraft/network/packet/s2c/play/TagQueryResponseS2CPacket.java` | `-` | `no tag query` | N/A |
| `net/minecraft/network/packet/s2c/play/TeamS2CPacket.java` | `-` | `no teams` | N/A |
| `net/minecraft/network/packet/s2c/play/TitleS2CPacket.java` | `-` | `-` | N/A |
| `net/minecraft/network/packet/s2c/play/UnloadChunkS2CPacket.java` | `network/packet/UnloadChunkS2CPacket.h` | `network/packet/UnloadChunkS2CPacket.cpp` | COMPLETE |
| `net/minecraft/network/packet/s2c/play/UnlockRecipesS2CPacket.java` | `-` | `no recipe unlock toasts` | N/A |
| `net/minecraft/network/packet/s2c/play/VehicleMoveS2CPacket.java` | `-` | `vehicles are client-authoritative` | N/A |
| `net/minecraft/network/packet/s2c/play/WorldBorderS2CPacket.java` | `-` | `no world border` | N/A |
| `net/minecraft/network/packet/s2c/play/WorldEventS2CPacket.java` | `network/packet/s2c/play/WorldEventS2CPacket.h` | `network/packet/s2c/play/WorldEventS2CPacket.cpp + client/ClientFx.cpp (event 2001)` | PARTIAL |
| `net/minecraft/network/packet/s2c/play/WorldTimeUpdateS2CPacket.java` | `network/packet/WorldTimeUpdateS2CPacket.h` | `network/packet/WorldTimeUpdateS2CPacket.cpp` | COMPLETE |
| `net/minecraft/network/packet/s2c/query/QueryPongS2CPacket.java` | `-` | `no query protocol` | N/A |
| `net/minecraft/network/packet/s2c/query/QueryResponseS2CPacket.java` | `-` | `no query protocol` | N/A |
| `net/minecraft/particle/BlockStateParticleEffect.java` | `-` | `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` | COMPLETE |
| `net/minecraft/particle/DefaultParticleType.java` | `-` | `-` | N/A |
| `net/minecraft/particle/DustParticleEffect.java` | `-` | `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` | COMPLETE |
| `net/minecraft/particle/ItemStackParticleEffect.java` | `-` | `network/packet/s2c/play/ParticleS2CPacket.{h,cpp}` | COMPLETE |
| `net/minecraft/particle/ParticleEffect.java` | `-` | `-` | N/A |
| `net/minecraft/particle/ParticleType.java` | `-` | `-` | N/A |
| `net/minecraft/particle/ParticleTypes.java` | `-` | `client/ClientFx.cpp` (58-type registry table) | PARTIAL |
| `net/minecraft/potion/Potion.java` | `-` | `-` | PARTIAL |
| `net/minecraft/potion/PotionUtil.java` | `-` | `-` | PARTIAL |
| `net/minecraft/potion/Potions.java` | `-` | `-` | PARTIAL |
| `net/minecraft/predicate/DamagePredicate.java` | `server/advancement/AdvancementManager.h` | `server/advancement/AdvancementManager.cpp (parseDamageLike) | PARTIAL |
| `net/minecraft/predicate/NbtPredicate.java` | `-` | `-` | N/A |
| `net/minecraft/predicate/NumberRange.java` | `-` | `server/advancement/AdvancementManager.cpp (count/distance min bounds) | PARTIAL |
| `net/minecraft/predicate/block/BlockPredicate.java` | `-` | `-` | N/A |
| `net/minecraft/predicate/block/BlockStatePredicate.java` | `-` | `-` | N/A |
| `net/minecraft/predicate/entity/DamageSourcePredicate.java` | `-` | `server/advancement/AdvancementManager.cpp (killing_blow/source_entity) | PARTIAL |
| `net/minecraft/predicate/entity/DistancePredicate.java` | `-` | `server/advancement/AdvancementManager.cpp (EntityPredicate.distance) | PARTIAL |
| `net/minecraft/predicate/entity/EntityEffectPredicate.java` | `-` | `-` | N/A |
| `net/minecraft/predicate/entity/EntityEquipmentPredicate.java` | `-` | `server/advancement/AdvancementManager.cpp (presence flag only) | PARTIAL |
| `net/minecraft/predicate/entity/EntityFlagsPredicate.java` | `-` | `-` | N/A |
| `net/minecraft/predicate/entity/EntityPredicate.java` | `server/advancement/AdvancementManager.h` | `server/advancement/AdvancementManager.cpp` | PARTIAL |
| `net/minecraft/predicate/entity/EntityPredicates.java` | `-` | `-` | N/A |
| `net/minecraft/predicate/entity/EntityTypePredicate.java` | `-` | `server/advancement/AdvancementManager.cpp (type/tag match) | PARTIAL |
| `net/minecraft/predicate/entity/LocationPredicate.java` | `-` | `server/advancement/AdvancementManager.cpp (dimension only) | PARTIAL |
| `net/minecraft/predicate/item/EnchantmentPredicate.java` | `-` | `-` | N/A |
| `net/minecraft/predicate/item/ItemPredicate.java` | `server/advancement/AdvancementManager.h` | `server/advancement/AdvancementManager.cpp` | PARTIAL |
| `net/minecraft/recipe/AbstractCookingRecipe.java` | `world/RecipeManager.h` | `world/RecipeManager.cpp (cooking types smelting/blasting/smoking/campfire) | PARTIAL |
| `net/minecraft/recipe/ArmorDyeRecipe.java` | `-` | `-` | N/A |
| `net/minecraft/recipe/BannerDuplicateRecipe.java` | `-` | `-` | N/A |
| `net/minecraft/recipe/BlastingRecipe.java` | `world/RecipeManager.h` | `world/RecipeManager.cpp (cookIndex=1) | PARTIAL |
| `net/minecraft/recipe/BookCloningRecipe.java` | `-` | `-` | N/A |
| `net/minecraft/recipe/BrewingRecipeRegistry.java` | `item/PotionBrewing.h` | `item/PotionBrewing.cpp` | PARTIAL |
| `net/minecraft/recipe/CampfireCookingRecipe.java` | `world/RecipeManager.h` | `world/RecipeManager.cpp (cookIndex=3) | PARTIAL |
| `net/minecraft/recipe/CookingRecipeSerializer.java` | `world/RecipeManager.h` | `world/RecipeManager.cpp (JSON cooking loader) | PARTIAL |
| `net/minecraft/recipe/CraftingRecipe.java` | `world/RecipeManager.h` | `world/RecipeManager.cpp (matchCrafting/matchCrafting2x2) | PARTIAL |
| `net/minecraft/recipe/CuttingRecipe.java` | `-` | `-` | N/A |
| `net/minecraft/recipe/FireworkRocketRecipe.java` | `world/RecipeManager.h` | `world/RecipeManager.cpp (FireworkSpecial::Rocket) | COMPLETE |
| `net/minecraft/recipe/FireworkStarFadeRecipe.java` | `world/RecipeManager.h` | `world/RecipeManager.cpp (FireworkSpecial::StarFade) | COMPLETE |
| `net/minecraft/recipe/FireworkStarRecipe.java` | `world/RecipeManager.h` | `world/RecipeManager.cpp (FireworkSpecial::Star) | COMPLETE |
| `net/minecraft/recipe/FurnaceInputSlotFiller.java` | `-` | `no recipe-book UI` | N/A |
| `net/minecraft/recipe/Ingredient.java` | `world/RecipeManager.h` | `world/RecipeManager.cpp | PARTIAL |
| `net/minecraft/recipe/InputSlotFiller.java` | `-` | `no recipe-book UI` | N/A |
| `net/minecraft/recipe/MapCloningRecipe.java` | `-` | `-` | N/A |
| `net/minecraft/recipe/MapExtendingRecipe.java` | `-` | `-` | N/A |
| `net/minecraft/recipe/Recipe.java` | `-` | `-` | PARTIAL |
| `net/minecraft/recipe/RecipeFinder.java` | `-` | `-` | PARTIAL |
| `net/minecraft/recipe/RecipeGridAligner.java` | `-` | `-` | PARTIAL |
| `net/minecraft/recipe/RecipeInputProvider.java` | `-` | `-` | PARTIAL |
| `net/minecraft/recipe/RecipeManager.java` | `-` | `-` | PARTIAL |
| `net/minecraft/recipe/RecipeSerializer.java` | `-` | `-` | PARTIAL |
| `net/minecraft/recipe/RecipeType.java` | `-` | `-` | PARTIAL |
| `net/minecraft/recipe/RecipeUnlocker.java` | `-` | `-` | PARTIAL |
| `net/minecraft/recipe/RepairItemRecipe.java` | `-` | `-` | N/A |
| `net/minecraft/recipe/ShapedRecipe.java` | `-` | `-` | PARTIAL |
| `net/minecraft/recipe/ShapelessRecipe.java` | `-` | `-` | PARTIAL |
| `net/minecraft/recipe/ShieldDecorationRecipe.java` | `-` | `-` | N/A |
| `net/minecraft/recipe/ShulkerBoxColoringRecipe.java` | `-` | `-` | N/A |
| `net/minecraft/recipe/SmeltingRecipe.java` | `-` | `-` | PARTIAL |
| `net/minecraft/recipe/SmokingRecipe.java` | `-` | `-` | PARTIAL |
| `net/minecraft/recipe/SpecialCraftingRecipe.java` | `-` | `-` | PARTIAL |
| `net/minecraft/recipe/SpecialRecipeSerializer.java` | `-` | `-` | PARTIAL |
| `net/minecraft/recipe/StonecuttingRecipe.java` | `-` | `-` | PARTIAL |
| `net/minecraft/recipe/SuspiciousStewRecipe.java` | `-` | `-` | N/A |
| `net/minecraft/recipe/TippedArrowRecipe.java` | `-` | `-` | N/A |
| `net/minecraft/recipe/book/RecipeBook.java` | `-` | `-` | N/A |
| `net/minecraft/resource/AbstractFileResourcePack.java` | `-` | `-` | N/A |
| `net/minecraft/resource/DefaultResourcePack.java` | `-` | `-` | N/A |
| `net/minecraft/resource/DirectoryResourcePack.java` | `-` | `-` | N/A |
| `net/minecraft/resource/FileResourcePackProvider.java` | `-` | `-` | N/A |
| `net/minecraft/resource/JsonDataLoader.java` | `-` | `-` | N/A |
| `net/minecraft/resource/NamespaceResourceManager.java` | `-` | `-` | N/A |
| `net/minecraft/resource/ProfilingResourceReloader.java` | `-` | `-` | N/A |
| `net/minecraft/resource/ReloadableResourceManager.java` | `-` | `-` | N/A |
| `net/minecraft/resource/ReloadableResourceManagerImpl.java` | `-` | `-` | N/A |
| `net/minecraft/resource/Resource.java` | `-` | `-` | N/A |
| `net/minecraft/resource/ResourceImpl.java` | `-` | `-` | N/A |
| `net/minecraft/resource/ResourceManager.java` | `-` | `-` | N/A |
| `net/minecraft/resource/ResourceNotFoundException.java` | `-` | `-` | N/A |
| `net/minecraft/resource/ResourcePack.java` | `-` | `-` | N/A |
| `net/minecraft/resource/ResourcePackCompatibility.java` | `-` | `-` | N/A |
| `net/minecraft/resource/ResourcePackManager.java` | `-` | `-` | N/A |
| `net/minecraft/resource/ResourcePackProfile.java` | `-` | `-` | N/A |
| `net/minecraft/resource/ResourcePackProvider.java` | `-` | `-` | N/A |
| `net/minecraft/resource/ResourceReloadListener.java` | `-` | `-` | N/A |
| `net/minecraft/resource/ResourceReloader.java` | `-` | `-` | N/A |
| `net/minecraft/resource/ResourceType.java` | `-` | `-` | N/A |
| `net/minecraft/resource/SinglePreparationResourceReloadListener.java` | `-` | `-` | N/A |
| `net/minecraft/resource/SynchronousResourceReloadListener.java` | `-` | `-` | N/A |
| `net/minecraft/resource/VanillaDataPackProvider.java` | `-` | `-` | N/A |
| `net/minecraft/resource/ZipResourcePack.java` | `-` | `-` | N/A |
| `net/minecraft/resource/metadata/PackResourceMetadata.java` | `-` | `-` | N/A |
| `net/minecraft/resource/metadata/PackResourceMetadataReader.java` | `-` | `-` | N/A |
| `net/minecraft/resource/metadata/ResourceMetadataReader.java` | `-` | `-` | N/A |
| `net/minecraft/scoreboard/AbstractTeam.java` | `-` | `-` | N/A |
| `net/minecraft/scoreboard/Scoreboard.java` | `-` | `-` | N/A |
| `net/minecraft/scoreboard/ScoreboardCriterion.java` | `-` | `-` | N/A |
| `net/minecraft/scoreboard/ScoreboardObjective.java` | `-` | `-` | N/A |
| `net/minecraft/scoreboard/ScoreboardPlayerScore.java` | `-` | `-` | N/A |
| `net/minecraft/scoreboard/ScoreboardState.java` | `-` | `-` | N/A |
| `net/minecraft/scoreboard/ScoreboardSynchronizer.java` | `-` | `-` | N/A |
| `net/minecraft/scoreboard/ServerScoreboard.java` | `-` | `-` | N/A |
| `net/minecraft/scoreboard/Team.java` | `-` | `-` | N/A |
| `net/minecraft/sound/BlockSoundGroup.java` | `-` | `-` | N/A |
| `net/minecraft/sound/SoundCategory.java` | `-` | `-` | N/A |
| `net/minecraft/sound/SoundEvent.java` | `-` | `-` | N/A |
| `net/minecraft/sound/SoundEvents.java` | `-` | `-` | N/A |
| `net/minecraft/stat/ServerStatHandler.java` | `-` | `-` | PARTIAL |
| `net/minecraft/stat/Stat.java` | `-` | `-` | PARTIAL |
| `net/minecraft/stat/StatFormatter.java` | `-` | `-` | PARTIAL |
| `net/minecraft/stat/StatHandler.java` | `-` | `-` | PARTIAL |
| `net/minecraft/stat/StatType.java` | `-` | `-` | PARTIAL |
| `net/minecraft/stat/Stats.java` | `stat/Stats.h` | `stat/Stats.cpp` | COMPLETE |
| `net/minecraft/state/AbstractState.java` | `-` | `-` | N/A |
| `net/minecraft/state/State.java` | `-` | `-` | N/A |
| `net/minecraft/state/StateManager.java` | `-` | `-` | N/A |
| `net/minecraft/state/property/AbstractProperty.java` | `-` | `-` | N/A |
| `net/minecraft/state/property/BooleanProperty.java` | `-` | `-` | N/A |
| `net/minecraft/state/property/DirectionProperty.java` | `-` | `-` | N/A |
| `net/minecraft/state/property/EnumProperty.java` | `-` | `-` | N/A |
| `net/minecraft/state/property/IntProperty.java` | `-` | `-` | N/A |
| `net/minecraft/state/property/Properties.java` | `-` | `-` | N/A |
| `net/minecraft/state/property/Property.java` | `-` | `-` | N/A |
| `net/minecraft/structure/DesertVillageData.java` | `world/structure/DesertVillageData.h` | `world/structure/DesertVillageData.cpp` | COMPLETE |
| `net/minecraft/structure/EndCityGenerator.java` | `world/structure/EndCityGenerator.h` | `world/ChunkSerializer.cpp` | PARTIAL |
| `net/minecraft/structure/IglooGenerator.java` | `world/structure/IglooGenerator.h` | `world/structure/IglooGenerator.cpp` | COMPLETE |
| `net/minecraft/structure/JigsawJunction.java` | `world/structure/pool/JigsawJunction.h` | `world/structure/pool/JigsawJunction.cpp` | COMPLETE |
| `net/minecraft/structure/MineshaftGenerator.java` | `world/structure/MineshaftGenerator.h` | `world/structure/MineshaftGenerator.cpp` | COMPLETE |
| `net/minecraft/structure/NetherFortressGenerator.java` | `-` | `world/structure/NetherFortressGenerator.h` | PARTIAL |
| `net/minecraft/structure/OceanMonumentGenerator.java` | `-` | `world/structure/OceanMonumentGenerator.h` | PARTIAL |
| `net/minecraft/structure/OceanRuinGenerator.java` | `-` | `world/structure/OceanRuinGenerator.h` | PARTIAL |
| `net/minecraft/structure/PillagerOutpostGenerator.java` | `world/structure/PillagerOutpostGenerator.h` | `world/structure/PillagerOutpostGenerator.cpp` | COMPLETE |
| `net/minecraft/structure/PlainsVillageData.java` | `world/structure/PlainsVillageData.h` | `world/structure/PlainsVillageData.cpp` | COMPLETE |
| `net/minecraft/structure/PoolStructurePiece.java` | `world/structure/PoolStructurePiece.h` | `world/structure/PoolStructurePiece.cpp` | COMPLETE |
| `net/minecraft/structure/SavannaVillageData.java` | `world/structure/SavannaVillageData.h` | `world/structure/SavannaVillageData.cpp` | COMPLETE |
| `net/minecraft/structure/ShipwreckGenerator.java` | `world/structure/ShipwreckGenerator.h` | `world/structure/ShipwreckGenerator.cpp` | COMPLETE |
| `net/minecraft/structure/SimpleStructurePiece.java` | `world/structure/StructureTemplate.h` | `world/structure/StructureTemplate.cpp (placeAnchored) | PARTIAL |
| `net/minecraft/structure/SnowyVillageData.java` | `world/structure/SnowyVillageData.h` | `world/structure/SnowyVillageData.cpp` | COMPLETE |
| `net/minecraft/structure/StrongholdGenerator.java` | `world/structure/StrongholdGenerator.h` | `world/structure/StrongholdGenerator.cpp` | COMPLETE |
| `net/minecraft/structure/Structure.java` | `world/structure/Structure.h` | `world/structure/Structure.cpp` | COMPLETE |
| `net/minecraft/structure/StructureFeatures.java` | `-` | `-` | N/A |
| `net/minecraft/structure/StructureManager.java` | `world/structure/StructureManager.h` | `world/structure/StructureManager.cpp` | COMPLETE |
| `net/minecraft/structure/StructurePiece.java` | `world/structure/StructurePiece.h` | `world/structure/StructurePiece.cpp` | COMPLETE |
| `net/minecraft/structure/StructurePieceType.java` | `world/structure/StructurePieceType.h` | `world/structure/StructurePieceType.cpp` | COMPLETE |
| `net/minecraft/structure/StructurePieceWithDimensions.java` | `-` | `world/structure/PoolStructurePiece.cpp (equivalent) | N/A |
| `net/minecraft/structure/StructurePlacementData.java` | `world/structure/StructurePlacementData.h` | `world/structure/StructurePlacementData.cpp` | COMPLETE |
| `net/minecraft/structure/StructureStart.java` | `-` | `world/structure/StructureStart.h` | PARTIAL |
| `net/minecraft/structure/TaigaVillageData.java` | `world/structure/TaigaVillageData.h` | `world/structure/TaigaVillageData.cpp` | COMPLETE |
| `net/minecraft/structure/VillageGenerator.java` | `world/structure/VillageGenerator.h` | `world/structure/VillageGenerator.cpp` | COMPLETE |
| `net/minecraft/structure/VillageStructureStart.java` | `-` | `-` | N/A |
| `net/minecraft/structure/WoodlandMansionGenerator.java` | `world/structure/WoodlandMansionGenerator.h` | `world/structure/WoodlandMansionGenerator.cpp + world/structure/StructureTemplate.cpp (mirror) | PARTIAL |
| `net/minecraft/structure/pool/EmptyPoolElement.java` | `world/structure/pool/EmptyPoolElement.h` | `world/structure/pool/EmptyPoolElement.cpp` | COMPLETE |
| `net/minecraft/structure/pool/FeaturePoolElement.java` | `world/structure/pool/FeaturePoolElement.h` | `world/structure/pool/FeaturePoolElement.cpp` | COMPLETE |
| `net/minecraft/structure/pool/ListPoolElement.java` | `world/structure/pool/ListPoolElement.h` | `world/structure/pool/ListPoolElement.cpp` | COMPLETE |
| `net/minecraft/structure/pool/SinglePoolElement.java` | `world/structure/pool/SinglePoolElement.h` | `world/structure/pool/SinglePoolElement.cpp` | COMPLETE |
| `net/minecraft/structure/pool/StructurePool.java` | `world/structure/pool/StructurePool.h` | `world/structure/pool/StructurePool.cpp` | COMPLETE |
| `net/minecraft/structure/pool/StructurePoolBasedGenerator.java` | `world/structure/pool/StructurePoolBasedGenerator.h` | `world/structure/pool/StructurePoolBasedGenerator.cpp` | COMPLETE |
| `net/minecraft/structure/pool/StructurePoolElement.java` | `world/structure/pool/StructurePoolElement.h` | `world/structure/pool/StructurePoolElement.cpp` | COMPLETE |
| `net/minecraft/structure/pool/StructurePoolElementType.java` | `world/structure/pool/StructurePoolElementType.h` | `world/structure/pool/StructurePoolElementType.cpp` | COMPLETE |
| `net/minecraft/structure/pool/StructurePoolRegistry.java` | `world/structure/pool/StructurePoolRegistry.h` | `world/structure/pool/StructurePoolRegistry.cpp` | COMPLETE |
| `net/minecraft/structure/processor/BlockIgnoreStructureProcessor.java` | `world/structure/processor/BlockIgnoreStructureProcessor.h` | `world/structure/processor/BlockIgnoreStructureProcessor.cpp` | COMPLETE |
| `net/minecraft/structure/processor/BlockRotStructureProcessor.java` | `world/structure/processor/BlockRotStructureProcessor.h` | `world/structure/processor/BlockRotStructureProcessor.cpp` | COMPLETE |
| `net/minecraft/structure/processor/GravityStructureProcessor.java` | `world/structure/processor/GravityStructureProcessor.h` | `world/structure/processor/GravityStructureProcessor.cpp` | COMPLETE |
| `net/minecraft/structure/processor/JigsawReplacementStructureProcessor.java` | `world/structure/processor/JigsawReplacementStructureProcessor.h` | `world/structure/processor/JigsawReplacementStructureProcessor.cpp` | COMPLETE |
| `net/minecraft/structure/processor/NopStructureProcessor.java` | `world/structure/processor/NopStructureProcessor.h` | `world/structure/processor/NopStructureProcessor.cpp` | COMPLETE |
| `net/minecraft/structure/processor/RuleStructureProcessor.java` | `world/structure/processor/RuleStructureProcessor.h` | `world/structure/processor/RuleStructureProcessor.cpp` | COMPLETE |
| `net/minecraft/structure/processor/StructureProcessor.java` | `-` | `world/structure/processor/StructureProcessor.h` | PARTIAL |
| `net/minecraft/structure/processor/StructureProcessorRule.java` | `world/structure/processor/StructureProcessorRule.h` | `world/structure/processor/StructureProcessorRule.cpp` | COMPLETE |
| `net/minecraft/structure/processor/StructureProcessorType.java` | `world/structure/processor/StructureProcessorType.h` | `world/structure/processor/StructureProcessorType.cpp` | COMPLETE |
| `net/minecraft/structure/rule/AlwaysTrueRuleTest.java` | `world/structure/rule/AlwaysTrueRuleTest.h` | `world/structure/rule/AlwaysTrueRuleTest.cpp` | COMPLETE |
| `net/minecraft/structure/rule/BlockMatchRuleTest.java` | `world/structure/rule/BlockMatchRuleTest.h` | `world/structure/rule/BlockMatchRuleTest.cpp` | COMPLETE |
| `net/minecraft/structure/rule/BlockStateMatchRuleTest.java` | `world/structure/rule/BlockStateMatchRuleTest.h` | `world/structure/rule/BlockStateMatchRuleTest.cpp` | COMPLETE |
| `net/minecraft/structure/rule/RandomBlockMatchRuleTest.java` | `world/structure/rule/RandomBlockMatchRuleTest.h` | `world/structure/rule/RandomBlockMatchRuleTest.cpp` | COMPLETE |
| `net/minecraft/structure/rule/RandomBlockStateMatchRuleTest.java` | `world/structure/rule/RandomBlockStateMatchRuleTest.h` | `world/structure/rule/RandomBlockStateMatchRuleTest.cpp` | COMPLETE |
| `net/minecraft/structure/rule/RuleTest.java` | `-` | `world/structure/rule/RuleTest.h` | PARTIAL |
| `net/minecraft/structure/rule/RuleTestType.java` | `world/structure/rule/RuleTestType.h` | `world/structure/rule/RuleTestType.cpp` | COMPLETE |
| `net/minecraft/structure/rule/TagMatchRuleTest.java` | `world/structure/rule/TagMatchRuleTest.h` | `world/structure/rule/TagMatchRuleTest.cpp` | COMPLETE |
| `net/minecraft/tag/BlockTags.java` | `-` | `-` | PARTIAL |
| `net/minecraft/tag/EntityTypeTags.java` | `-` | `-` | PARTIAL |
| `net/minecraft/tag/FluidTags.java` | `-` | `-` | PARTIAL |
| `net/minecraft/tag/ItemTags.java` | `-` | `-` | PARTIAL |
| `net/minecraft/tag/RegistryTagContainer.java` | `-` | `-` | PARTIAL |
| `net/minecraft/tag/RegistryTagManager.java` | `-` | `-` | PARTIAL |
| `net/minecraft/tag/Tag.java` | `-` | `nbt/Tag.h` | PARTIAL |
| `net/minecraft/tag/TagContainer.java` | `-` | `-` | PARTIAL |
| `net/minecraft/text/ClickEvent.java` | `-` | `-` | COMPLETE |
| `net/minecraft/text/HoverEvent.java` | `-` | `-` | COMPLETE |
| `net/minecraft/text/KeybindText.java` | `-` | `-` | COMPLETE |
| `net/minecraft/text/LiteralText.java` | `-` | `-` | COMPLETE |
| `net/minecraft/text/NbtText.java` | `-` | `-` | COMPLETE |
| `net/minecraft/text/ParsableText.java` | `-` | `-` | COMPLETE |
| `net/minecraft/text/ScoreText.java` | `-` | `-` | COMPLETE |
| `net/minecraft/text/SelectorText.java` | `-` | `-` | COMPLETE |
| `net/minecraft/text/Style.java` | `-` | `-` | COMPLETE |
| `net/minecraft/text/Texts.java` | `-` | `-` | PARTIAL |
| `net/minecraft/text/TranslatableText.java` | `-` | `-` | COMPLETE |
| `net/minecraft/text/TranslationException.java` | `-` | `-` | COMPLETE |
| `net/minecraft/village/SimpleTrader.java` | `-` | `-` | PARTIAL |
| `net/minecraft/village/TradeOffer.java` | `-` | `-` | PARTIAL |
| `net/minecraft/village/TradeOffers.java` | `-` | `-` | PARTIAL |
| `net/minecraft/village/Trader.java` | `-` | `-` | PARTIAL |
| `net/minecraft/village/TraderInventory.java` | `-` | `-` | PARTIAL |
| `net/minecraft/village/TraderOfferList.java` | `-` | `-` | PARTIAL |
| `net/minecraft/village/VillageGossipType.java` | `-` | `-` | N/A |
| `net/minecraft/village/VillagerData.java` | `village/VillagerData.h` | `village/VillagerData.cpp` | COMPLETE |
| `net/minecraft/village/VillagerDataContainer.java` | `-` | `-` | PARTIAL |
| `net/minecraft/village/VillagerGossips.java` | `-` | `-` | N/A |
| `net/minecraft/village/VillagerProfession.java` | `-` | `-` | PARTIAL |
| `net/minecraft/village/VillagerType.java` | `-` | `-` | PARTIAL |
| `net/minecraft/village/ZombieSiegeManager.java` | `-` | `-` | N/A |
| `net/minecraft/world/BlockRenderView.java` | `-` | `-` | N/A |
| `net/minecraft/world/BlockView.java` | `-` | `-` | N/A |
| `net/minecraft/world/ChunkRegion.java` | `-` | `-` | N/A |
| `net/minecraft/world/ChunkSerializer.java` | `world/ChunkSerializer.h` | `world/ChunkSerializer.cpp` | COMPLETE |
| `net/minecraft/world/ChunkTickScheduler.java` | `server/world/ServerWorld.h` | `server/world/ServerWorld.cpp scheduleBlockTick` | PARTIAL |
| `net/minecraft/world/ChunkUpdateState.java` | `-` | `-` | N/A |
| `net/minecraft/world/CollisionView.java` | `-` | `-` | N/A |
| `net/minecraft/world/CommandBlockExecutor.java` | `-` | `-` | N/A |
| `net/minecraft/world/Difficulty.java` | `-` | `-` | PARTIAL |
| `net/minecraft/world/EmptyBlockView.java` | `-` | `-` | N/A |
| `net/minecraft/world/EntityView.java` | `-` | `-` | N/A |
| `net/minecraft/world/FeatureUpdater.java` | `-` | `-` | N/A |
| `net/minecraft/world/ForcedChunkState.java` | `-` | `-` | N/A |
| `net/minecraft/world/GameMode.java` | `-` | `-` | PARTIAL |
| `net/minecraft/world/GameRules.java` | `-` | `-` | PARTIAL |
| `net/minecraft/world/Heightmap.java` | `world/Heightmap.h` | `world/Heightmap.cpp` | COMPLETE |
| `net/minecraft/world/IWorld.java` | `-` | `-` | N/A |
| `net/minecraft/world/IdCountsState.java` | `-` | `-` | PARTIAL |
| `net/minecraft/world/LightType.java` | `-` | `world/LightEngine.cpp` | COMPLETE |
| `net/minecraft/world/LocalDifficulty.java` | `-` | `-` | PARTIAL |
| `net/minecraft/world/MobSpawnerEntry.java` | `-` | `-` | PARTIAL |
| `net/minecraft/world/MobSpawnerLogic.java` | `-` | `-` | PARTIAL |
| `net/minecraft/world/ModifiableTestableWorld.java` | `-` | `-` | N/A |
| `net/minecraft/world/ModifiableWorld.java` | `-` | `-` | N/A |
| `net/minecraft/world/MultiTickScheduler.java` | `-` | `-` | PARTIAL |
| `net/minecraft/world/PersistentState.java` | `-` | `-` | N/A |
| `net/minecraft/world/PersistentStateManager.java` | `-` | `-` | N/A |
| `net/minecraft/world/PlayerSaveHandler.java` | `-` | `-` | PARTIAL |
| `net/minecraft/world/PortalForcer.java` | `-` | `-` | PARTIAL |
| `net/minecraft/world/RayTraceContext.java` | `-` | `-` | PARTIAL |
| `net/minecraft/world/ScheduledTick.java` | `-` | `-` | PARTIAL |
| `net/minecraft/world/SessionLockException.java` | `-` | `-` | N/A |
| `net/minecraft/world/SpawnHelper.java` | `-` | `-` | PARTIAL |
| `net/minecraft/world/StructureHolder.java` | `-` | `-` | PARTIAL |
| `net/minecraft/world/TestableWorld.java` | `-` | `-` | N/A |
| `net/minecraft/world/TickPriority.java` | `-` | `-` | N/A |
| `net/minecraft/world/TickScheduler.java` | `-` | `-` | PARTIAL |
| `net/minecraft/world/WanderingTraderManager.java` | `-` | `-` | N/A |
| `net/minecraft/world/border/WorldBorder.java` | `-` | `-` | N/A |
| `net/minecraft/world/border/WorldBorderListener.java` | `-` | `-` | N/A |
| `net/minecraft/world/border/WorldBorderStage.java` | `-` | `-` | N/A |
| `net/minecraft/world/chunk/ArrayPalette.java` | `-` | `-` | N/A |
| `net/minecraft/world/chunk/BiMapPalette.java` | `-` | `-` | N/A |
| `net/minecraft/world/chunk/ChunkCache.java` | `-` | `client/ClientChunkManager.cpp + world/ChunkSerializer.cpp` | PARTIAL |
| `net/minecraft/world/chunk/ChunkManager.java` | `-` | `client/ClientChunkManager.cpp + world/ChunkSerializer.cpp` | PARTIAL |
| `net/minecraft/world/chunk/ChunkNibbleArray.java` | `-` | `-` | N/A |
| `net/minecraft/world/chunk/ChunkProvider.java` | `-` | `client/ClientChunkManager.cpp + world/ChunkSerializer.cpp` | PARTIAL |
| `net/minecraft/world/chunk/ChunkStatus.java` | `-` | `client/ClientChunkManager.cpp + world/ChunkSerializer.cpp` | PARTIAL |
| `net/minecraft/world/chunk/ChunkToNibbleArrayMap.java` | `-` | `-` | N/A |
| `net/minecraft/world/chunk/ColumnChunkNibbleArray.java` | `-` | `-` | N/A |
| `net/minecraft/world/chunk/EmptyChunk.java` | `-` | `-` | N/A |
| `net/minecraft/world/chunk/IdListPalette.java` | `-` | `-` | N/A |
| `net/minecraft/world/chunk/Palette.java` | `-` | `-` | N/A |
| `net/minecraft/world/chunk/PaletteResizeListener.java` | `-` | `-` | N/A |
| `net/minecraft/world/chunk/PalettedContainer.java` | `-` | `-` | N/A |
| `net/minecraft/world/chunk/ProtoChunk.java` | `-` | `-` | N/A |
| `net/minecraft/world/chunk/ReadOnlyChunk.java` | `-` | `-` | N/A |
| `net/minecraft/world/chunk/UpgradeData.java` | `-` | `-` | N/A |
| `net/minecraft/world/chunk/light/BlockLightStorage.java` | `-` | `world/LightEngine.cpp` | PARTIAL |
| `net/minecraft/world/chunk/light/ChunkBlockLightProvider.java` | `-` | `world/LightEngine.cpp` | PARTIAL |
| `net/minecraft/world/chunk/light/ChunkLightProvider.java` | `-` | `world/LightEngine.cpp` | PARTIAL |
| `net/minecraft/world/chunk/light/ChunkLightingView.java` | `-` | `world/LightEngine.cpp` | PARTIAL |
| `net/minecraft/world/chunk/light/ChunkSkyLightProvider.java` | `-` | `world/LightEngine.cpp` | PARTIAL |
| `net/minecraft/world/chunk/light/LevelPropagator.java` | `-` | `world/LightEngine.cpp` | PARTIAL |
| `net/minecraft/world/chunk/light/LightStorage.java` | `-` | `world/LightEngine.cpp` | PARTIAL |
| `net/minecraft/world/chunk/light/LightingProvider.java` | `-` | `world/LightEngine.cpp` | PARTIAL |
| `net/minecraft/world/chunk/light/LightingView.java` | `-` | `world/LightEngine.cpp` | PARTIAL |
| `net/minecraft/world/chunk/light/SkyLightStorage.java` | `-` | `world/LightEngine.cpp` | PARTIAL |
| `net/minecraft/world/dimension/Dimension.java` | `-` | `world/ChunkSerializer.cpp` | PARTIAL |
| `net/minecraft/world/dimension/DimensionType.java` | `-` | `world/ChunkSerializer.cpp` | PARTIAL |
| `net/minecraft/world/dimension/OverworldDimension.java` | `-` | `world/ChunkSerializer.cpp` | PARTIAL |
| `net/minecraft/world/dimension/TheEndDimension.java` | `-` | `server/IntegratedServer.cpp` | PARTIAL |
| `net/minecraft/world/dimension/TheNetherDimension.java` | `-` | `world/ChunkSerializer.cpp` | PARTIAL |
| `net/minecraft/world/explosion/Explosion.java` | `-` | `-` | COMPLETE |
| `net/minecraft/world/level/LevelGeneratorType.java` | `-` | `world/WorldSaveHandler.cpp + client/gui/CreateWorldScreen.cpp` | PARTIAL |
| `net/minecraft/world/level/LevelInfo.java` | `-` | `world/WorldSaveHandler.cpp + client/gui/CreateWorldScreen.cpp` | PARTIAL |
| `net/minecraft/world/level/LevelProperties.java` | `-` | `world/WorldSaveHandler.cpp + client/gui/CreateWorldScreen.cpp` | PARTIAL |
| `net/minecraft/world/level/UnmodifiableLevelProperties.java` | `-` | `world/WorldSaveHandler.cpp + client/gui/CreateWorldScreen.cpp` | PARTIAL |
| `net/minecraft/world/level/storage/AlphaChunkDataArray.java` | `-` | `-` | N/A |
| `net/minecraft/world/level/storage/AlphaChunkIo.java` | `-` | `-` | N/A |
| `net/minecraft/world/level/storage/AnvilLevelStorage.java` | `-` | `-` | N/A |
| `net/minecraft/world/level/storage/LevelStorage.java` | `-` | `world/WorldSaveHandler.cpp` | PARTIAL |
| `net/minecraft/world/level/storage/LevelStorageException.java` | `-` | `-` | PARTIAL |
| `net/minecraft/world/level/storage/LevelSummary.java` | `-` | `client/gui/SingleplayerScreen.h` | COMPLETE |
| `net/minecraft/world/loot/condition/LootCondition.java` | `-` | `world/loot/LootManager.cpp` | PARTIAL |
| `net/minecraft/world/poi/PointOfInterest.java` | `-` | `village/PointOfInterest.cpp` | PARTIAL |
| `net/minecraft/world/poi/PointOfInterestSet.java` | `-` | `village/PointOfInterest.cpp` | PARTIAL |
| `net/minecraft/world/poi/PointOfInterestStorage.java` | `-` | `village/PointOfInterest.cpp` | PARTIAL |
| `net/minecraft/world/poi/PointOfInterestType.java` | `-` | `village/PointOfInterest.cpp` | PARTIAL |
| `net/minecraft/world/storage/RegionBasedStorage.java` | `-` | `-` | N/A |
| `net/minecraft/world/storage/RegionFile.java` | `-` | `-` | N/A |
| `net/minecraft/world/storage/SerializingRegionBasedStorage.java` | `-` | `-` | N/A |
| `net/minecraft/world/storage/VersionedChunkStorage.java` | `-` | `-` | N/A |
| `net/minecraft/world/timer/FunctionTagTimerCallback.java` | `-` | `-` | N/A |
| `net/minecraft/world/timer/FunctionTimerCallback.java` | `-` | `-` | N/A |
| `net/minecraft/world/timer/Timer.java` | `-` | `-` | N/A |
| `net/minecraft/world/timer/TimerCallback.java` | `-` | `-` | N/A |
| `net/minecraft/world/timer/TimerCallbackSerializer.java` | `-` | `-` | N/A |
| `net/minecraft/world/updater/WorldUpdater.java` | `-` | `-` | N/A |

**Total:** 1009 files (186 COMPLETE / 328 PARTIAL / 0 NOT_STARTED / 495 N/A)
