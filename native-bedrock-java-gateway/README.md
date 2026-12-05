# Native Java-to-Bedrock gateway prototype

This is an isolated LeviLamina server mod for the BDS 1.26.60 / LeviLamina 26.60 line.

## Safety boundary

- Runs only in the test workspace, never in the production BDS container.
- The Java status listener binds to 127.0.0.1:25578 only.
- The initial milestone implements Java protocol handshake and status/ping.
- Java Login Start is deliberately rejected until protocol translation and Bedrock identity handling are implemented.
- No production player authentication, account mappings, world data, or ports are touched.

## Build

This mod uses the official LeviLamina 26.60 mod toolchain (Windows x64, clang-cl, Visual Studio C++/Windows SDK):

    xmake repo -u
    xmake f -a x64 -m release -p windows --target_type=server --peer_probe=y -y
    xmake -v -y

The `peer_probe` option is a test-only compile flag. It is enabled by the isolated CI workflow to exercise `NetworkSystem::onNewIncomingConnection` with a synthetic loopback peer and request immediate cleanup. Omit `--peer_probe=y` from production builds.

The CI workflow packages source as a tarball because the repository's trailing-period name cannot be used as a Windows checkout directory; it initializes local Git metadata for LeviBuildScript's mod packer.

## Verified milestones

1. Native DLL compiles against the pinned LeviLamina 26.60.13 SDK.
2. LeviLamina loads and enables the module on isolated BDS 1.26.60.
3. Java status handshake and ping succeed on loopback TCP 25578.
4. Java Login Start is parsed and receives the deliberate "translation not implemented" disconnect.
5. The bounded `PacketPipeNetworkPeer` mailbox compiles, with a 256-packet, 8 MiB per-direction queue cap and a 2 MiB per-packet limit.

The isolated CI build is now probing the BDS incoming-connection API. That test does not create a player, does not bypass authentication, and is not a playable Java gateway.

## Transport boundary

`PacketPipeNetworkPeer` provides a thread-safe, bounded mailbox for a future protocol translator. Incoming payloads must already be valid Bedrock packet-stream data; outgoing BDS packets still need Java protocol translation before TCP delivery. The peer-registration smoke test is separate from translation and authentication.
