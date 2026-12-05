# Native Java-to-Bedrock gateway prototype

This is an isolated LeviLamina server mod prototype. The current Windows build is pinned to BDS 1.26.60 / LeviLamina 26.60.13. It is not a production plugin.

## Safety boundary

- Test workspace only; production BDS, its world, accounts, authentication and ports are not modified.
- The Java TCP listener binds to 127.0.0.1:25578 only.
- Java server-list handshake/status and ping are implemented.
- Java Login Start is parsed and deliberately rejected with a clear "translation not implemented" disconnect.
- No Bedrock authentication is fabricated or bypassed.
- No player is created by the current code.

## Build

The current CI target uses the LeviLamina 26.60 mod toolchain (Windows x64, clang-cl, Visual Studio C++/Windows SDK):

    xmake repo -u
    xmake f -a x64 -m release -p windows --target_type=server --packet_pipe_smoke_test=y -y
    xmake -v -y

The CI workflow packages source as a tarball because the repository name ends with a period and cannot be used as a Windows checkout directory. It initializes local Git metadata for LeviBuildScript's mod packer.

## Verified milestones

1. The native Windows x64 DLL compiles against the pinned LeviLamina 26.60.13 SDK (CI run #25).
2. Earlier isolated startup testing verified the mod loader and Java status/ping endpoint.
3. Java Login Start currently receives a deliberate disconnect; this is not a working Java login.
4. The test-only PacketPipe smoke test checks the in-memory bounded mailbox, including inbound/outbound metadata, timestamps, close behavior and the byte cap.

## What the PacketPipe test does NOT prove

- It does not call NetworkSystem::onNewIncomingConnection.
- It does not create a NetworkIdentifier or register a BDS connection.
- It does not implement RakNet transport, Bedrock packet translation, encryption, or login authentication.
- It does not create a player, load a world for a Java client, or enable gameplay.

PacketPipeNetworkPeer is only a thread-safe, bounded mailbox at the BDS NetworkPeer interface. Its incoming data must already be valid Bedrock packet-stream data; outgoing BDS packets still need Java protocol translation before they can be sent over TCP.

## Remaining engineering work

1. Establish a supported BDS-side connection identity and register a real peer through the server's normal network path.
2. Implement the Bedrock transport/framing expected by the BDS network pipeline.
3. Implement Java-to-Bedrock login and identity handling without weakening production authentication.
4. Build packet codecs for the required gameplay systems and maintain Java/Bedrock protocol-version compatibility.
5. Produce a separate Linux x64 package for the production Linux BDS image, if the target LeviLamina runtime supports that platform.

The Windows test artifact is not deployable to the production Linux BDS container.
