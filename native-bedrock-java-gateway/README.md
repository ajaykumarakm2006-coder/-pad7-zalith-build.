# Native Java-to-Bedrock gateway prototype

This is an isolated LeviLamina server mod for the BDS 1.26.60 / LeviLamina 26.60 line.

## Safety boundary

- Runs only in the test workspace, never in the production BDS container.
- Initial listener binds to 127.0.0.1:25578 only.
- Initial milestone implements Java protocol handshake and status/ping only.
- Login is explicitly rejected until native Bedrock session integration exists.
- No production player authentication, account mappings, world data, or ports are touched.

## Build

This mod uses the official LeviLamina 26.60 mod toolchain (Windows x64, clang-cl, Visual Studio C++/Windows SDK):

    xmake repo -u
    xmake f -a x64 -m release -p windows --target_type=server -y
    xmake -v -y

The CI workflow builds only the server mod on a Windows runner. It packages source as a tarball because the repository's trailing-period name cannot be used as a Windows checkout directory; the workflow initializes local Git metadata for LeviBuildScript's mod packer.

## Transport boundary

PacketPipeNetworkPeer implements the three required NetworkPeer operations and provides bounded, thread-safe incoming/outgoing queues. The queues cap memory at 256 packets and 8 MiB per direction, with a 2 MiB per-packet limit. Queue overflow marks the peer broken instead of silently dropping data.

Important: this is only the mailbox between a future translator and BDS. Incoming data must already be in the Bedrock packet stream expected by BDS; outgoing data still needs Java protocol translation before it can be written to the Java TCP connection. The class is not registered with NetworkSystem yet.

## Milestones

1. Load and unload the native module safely.
2. Verify Java status handshake and ping response on loopback.
3. Implement a bounded NetworkPeer transport boundary.
4. Validate synthetic peer registration and BDS connection lifecycle in an isolated server.
5. Add the first narrow Java login/Bedrock login mapping, using a test-only offline authentication mode if BDS supports it.
6. Expand the Java/Bedrock packet translation and account identity handling only after the login path is proven.

This is not yet a playable Java gateway.


## Build note

The Windows CI build compiles the pinned LeviLamina dependency from source when no compatible package cache is available. Allow up to 60 minutes for a cold build before evaluating the native module build itself.
