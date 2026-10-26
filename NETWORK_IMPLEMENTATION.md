# Network Implementation Summary

## Overview
This document describes the Java-compatible network protocol implementation for JavaStone, following the structure of Minecraft Java Edition's networking.

## Architecture

### File Structure (Following Java)

```
include/network/
├── NetworkState.h           - Network state enum with packet registry
├── NetworkConnection.h      - Packet encoding/decoding handler
├── Packet.h                 - Base packet interface
├── PacketByteBuf.h          - Java-compatible serialization
├── PacketRegistry.h         - Packet registration initialization
├── listener/
│   ├── PacketListener.h     - Base listener interface
│   ├── ClientPlayPacketListener.h  - Client-side play listener
│   └── ServerPlayPacketListener.h  - Server-side play listener
└── packet/
    ├── c2s/
    │   ├── handshake/
    │   │   └── HandshakeC2SPacket.h
    │   ├── login/
    │   │   └── LoginHelloC2SPacket.h
    │   └── play/
    │       ├── ChatMessageC2SPacket.h   - Commands via /locate
    │       └── PlayerMoveC2SPacket.h    - Position updates
    └── s2c/
        ├── login/
        │   └── LoginSuccessS2CPacket.h
        └── play/
            ├── GameJoinS2CPacket.h
            ├── ChunkDataS2CPacket.h
            ├── ChatMessageS2CPacket.h   - Command responses
            └── PlayerPositionLookS2CPacket.h

include/client/
└── network/
    └── ClientPlayNetworkHandler.h  - Mirrors net.minecraft.client.network.ClientPlayNetworkHandler

include/server/
└── network/
    └── ServerPlayNetworkHandler.h  - Mirrors net.minecraft.server.network.ServerPlayNetworkHandler

include/client/gui/
└── ChatScreen.h  - Mirrors net.minecraft.client.gui.screen.ChatScreen
```

## Command Flow (Java-style)

### Before (Old - Client-Side Only)
```
InGameScreen::executeCommand()
  ↓
StructureManager::locateStructure()  [LOCAL]
  ↓
Display result locally
```

### After (New - Network-Based)
```
ChatScreen (GUI)
  ↓ sendChatMessage(text)
ClientPlayNetworkHandler
  ↓ sendPacket(new ChatMessageC2SPacket(text))
  ↓ Network socket (TCP)
ServerPlayNetworkHandler
  ↓ onChatMessage(packet)
CommandManager::execute(commandLine, source)
  ↓ StructureManager::locateStructure()  [SERVER-SIDE]
  ↓ sendChatMessage(result)
  ↓ ChatMessageS2CPacket
  ↓ Network socket
ClientPlayNetworkHandler
  ↓ onChatMessage(packet)
ChatScreen displays result
```

## Implemented Packets

### Handshake State
- **HandshakeC2SPacket (0x00)** - Client initiates connection, specifies next state

### Login State
- **LoginHelloC2SPacket (0x00)** - Client sends player name
- **LoginSuccessS2CPacket (0x02)** - Server accepts login

### Play State - Clientbound (Server → Client)
- **GameJoinS2CPacket (0x26)** - World join, seed, dimension
- **ChunkDataS2CPacket (0x22)** - Chunk data transmission
- **ChatMessageS2CPacket (0x0F)** - Chat messages and command responses
- **PlayerPositionLookS2CPacket (0x35)** - Server position correction

### Play State - Serverbound (Client → Server)
- **ChatMessageC2SPacket (0x03)** - Chat messages and commands (starts with /)
- **PlayerMoveC2SPacket (0x14)** - On-ground only
- **PlayerMoveC2SPacket_PositionOnly (0x15)** - Position update
- **PlayerMoveC2SPacket_LookOnly (0x16)** - Look update
- **PlayerMoveC2SPacket_Both (0x17)** - Position and look

## Key Components

### NetworkStateRegistry
- Singleton pattern for packet ID → class mapping
- Supports all network states (HANDSHAKING, PLAY, STATUS, LOGIN)
- Dynamic packet creation by ID

### PacketByteBuf
- Java-compatible VarInt encoding
- String length limits
- Big-endian multi-byte values
- Matches Minecraft protocol exactly

### NetworkConnection
- Packet serialization/deserialization
- Length-prefixed packet framing
- State management

### ClientPlayNetworkHandler
- Sends packets to server
- Receives packets from server
- Callbacks for UI integration

### ServerPlayNetworkHandler
- Receives packets from client
- Executes commands via CommandManager
- Sends responses to client

## Command Processing

Commands now execute **server-side**:
1. Client types `/locate Village` in ChatScreen
2. ChatScreen calls `ClientPlayNetworkHandler::sendChatMessage()`
3. Packet serialized and sent over network
4. Server receives in `ServerPlayNetworkHandler::onChatMessage()`
5. `CommandManager::execute()` processes the command
6. Server sends `ChatMessageS2CPacket` with result
7. Client receives and displays result

## What's Implemented

✅ Network state and packet registry system
✅ Java-compatible PacketByteBuf serialization
✅ Handshake and login packets
✅ Chat/command packets (both directions)
✅ Player movement packets (all variants)
✅ Position correction packet
✅ Client and server network handlers
✅ ChatScreen GUI (separated from InGameScreen)
✅ Server-side command processing
✅ All 15 structure types in /locate command

## What Remains

🔄 Actual TCP socket implementation
🔄 Full integration with existing client/server
🔄 Chunk data serialization (NBT)
🔄 Remaining 140+ Java packets
🔄 Entity tracking
🔄 Player authentication
🔄 World loading via network

## Usage Example

```cpp
// Client side
auto clientHandler = std::make_shared<client::network::ClientPlayNetworkHandler>(
    [](const network::Packet& packet) {
        // Send packet over TCP socket
    }
);

clientHandler->setChatMessageCallback([](const std::string& msg) {
    // Display chat message
});

// Open chat screen
auto chatScreen = std::make_shared<Client::Gui::ChatScreen>(
    clientHandler,
    [this]() { closeChat(); }
);

// Server side
auto serverHandler = std::make_shared<server::network::ServerPlayNetworkHandler>(
    [](const network::Packet& packet) {
        // Send packet over TCP socket
    }
);

server::command::CommandSource source;
source.worldSeed = worldSeed;
source.x = playerX;
source.z = playerZ;
source.biomeAt = biomeLookupFunction;
serverHandler->setCommandSource(source);
```

## Java Compatibility

This implementation mirrors the Java Minecraft file structure:
- `net.minecraft.network.NetworkState` → `network::NetworkState`
- `net.minecraft.client.network.ClientPlayNetworkHandler` → `client::network::ClientPlayNetworkHandler`
- `net.minecraft.server.network.ServerPlayNetworkHandler` → `server::network::ServerPlayNetworkHandler`
- `net.minecraft.client.gui.screen.ChatScreen` → `Client::Gui::ChatScreen`
- `net.minecraft.server.command.CommandManager` → `server::command::CommandManager`

Packet IDs and serialization match Java exactly for implemented packets.
