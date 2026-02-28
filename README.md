# gramarye-network

Reusable game networking library built on [Steam Game Networking Sockets](https://github.com/ValveSoftware/GameNetworkingSockets) (GNS). Exposes a C API and can be built with or without the Steamworks SDK.

- **Standalone (default):** Uses the open-source GameNetworkingSockets library only. No Steam runtime or SDK required. Suitable for development and non-Steam releases.
- **Steam build:** Links against the Steamworks SDK for Steam release builds (Steam Datagram Relay, Steam IDs, etc.).

Depends on [gramarye-libcore](https://github.com/noahspoling/gramarye-libcore).

## Build options

| Option | Default | Description |
|--------|---------|-------------|
| `BUILD_STEAM` | OFF | When ON, build with Steamworks SDK (requires `STEAMWORKS_SDK`). When OFF, use standalone GNS. |
| `BUILD_SHARED_LIBS` | OFF | Build shared instead of static library. |
| `BUILD_TESTS` | ON | Build the test executable (disabled for Emscripten). |

### Standalone build (no Steam)

Requires **OpenSSL** and **Protobuf** on the system (GNS dependencies). On Ubuntu/Debian:

```bash
sudo apt install libssl-dev libprotobuf-dev protobuf-compiler
```

Then:

```bash
mkdir build && cd build
cmake ..
cmake --build .
```

### Steam build

1. Download the [Steamworks SDK](https://partner.steamgames.com/doc/sdk) and unpack it.
2. Configure with the SDK path:

```bash
mkdir build && cd build
cmake .. -DBUILD_STEAM=ON -DSTEAMWORKS_SDK=/path/to/steamworks/sdk
cmake --build .
```

Alternatively set `Steamworks_ROOT` to the SDK root.

## Usage

Include the public API:

```c
#include "gramarye_network/net.h"
```

Typical flow:

1. `Net_Context *ctx = Net_init();`
2. Server: `Net_ListenSocket *listen = Net_listen(ctx, port);`
3. Client: `Net_Connection conn = Net_connect(ctx, "127.0.0.1", port);`
4. Every frame: call `Net_poll(ctx, &event)` in a loop to pump the network and drain events (`NET_EVENT_CONNECTED`, `NET_EVENT_DISCONNECTED`, `NET_EVENT_MESSAGE`).
5. Send with `Net_send(ctx, conn, data, size, reliable);`
6. Shutdown with `Net_shutdown(ctx);`

Event payloads for `NET_EVENT_MESSAGE` are owned by the library and valid until the next `Net_poll` call (or `Net_shutdown`). Copy the data if you need to keep it longer.

## Integration in another project

Using FetchContent (e.g. from a parent CMake project):

```cmake
include(FetchContent)
FetchContent_Declare(
    gramarye_network
    GIT_REPOSITORY "https://github.com/noahspoling/gramarye-network.git"
    GIT_TAG main
    GIT_PROGRESS TRUE
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(gramarye_network)
# ...
target_link_libraries(your_target PRIVATE gramarye-network)
```

If you already use gramarye-libcore in the parent, the network library will use that; otherwise it fetches libcore as well.

## License

See repository license. GameNetworkingSockets is Valve’s open-source library; when using the Steam build, Steamworks SDK terms apply.
