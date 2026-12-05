# Native Java-to-Bedrock gateway prototype

This is an isolated LeviLamina server mod prototype. The current tested native module targets Windows x64 BDS 1.26.60.6 / LeviLamina 26.60.13. It is not a production plugin.

## Runtime platform support

LeviLamina's supported server route on Linux is the Windows x64 BDS runtime under Wine, managed by `lip`. The native module remains a Windows x64 DLL; it is not a Linux ELF module and must not be copied into the existing Linux-native BDS process.

The CI workflow now has a Linux runner that:
- installs `lip` using LeviMC's official install script;
- installs the supported Windows BDS + LeviLamina pair in an isolated temporary directory;
- loads the generated DLL through Wine;
- checks the loopback Java status handshake and ping;
- uploads the Wine startup log.

This establishes a Linux-hosting route for an isolated Wine-based server. It does not migrate the production BDS container, reuse its world, or open any public ports. A production move from Linux-native BDS to Wine-based BDS would require a separate migration and performance/compatibility test.

## Exact game-version compatibility

LeviMC's currently published supported-version table lists the LeviLamina 26.60.x line for BDS 1.26.60.6. It does not list BDS 1.26.66.1. The workflow therefore runs a separate, non-destructive `lip setup` probe for production's reported 1.26.66.1 version.

The 1.26.66.1 probe is informational: a failure means no matching loader package was resolved; it does not alter the production container. Do not work around an unsupported pairing by changing only the xmake dependency version or copying a 26.60 loader into a 26.66 BDS directory.

## Safety boundary

- Test workspace only; production BDS, its world, accounts, authentication and ports are not modified.
- The Java TCP listener binds to 127.0.0.1:25578 only.
- Java server-list handshake/status and ping are implemented.
- Java Login Start is parsed and deliberately rejected with a clear "translation not implemented" disconnect.
- No Bedrock authentication is fabricated or bypassed.
- No player is created by the current code.

## Build

The current CI target uses LeviLamina's Windows x64 mod toolchain (clang-cl, Visual Studio C++/Windows SDK):

    xmake repo -u
    xmake f -a x64 -m release -p windows --target_type=server --packet_pipe_smoke_test=y -y
    xmake -v -y

The CI workflow packages source as a tarball because the repository name ends with a period and cannot be used as a Windows checkout directory. It initializes local Git metadata for LeviBuildScript's mod packer.

## Verified milestones

1. The native Windows x64 DLL compiles against the pinned LeviLamina 26.60.13 SDK (CI run #25).
2. Earlier isolated startup testing verified the mod loader and Java status/ping endpoint on the isolated runtime.
3. Linux/Wine runtime startup is checked by a dedicated CI job; see its result before treating Linux/Wine as verified.
4. Java Login Start currently receives a deliberate disconnect; this is not a working Java login.
5. The test-only PacketPipe smoke test checks the in-memory bounded mailbox, including inbound/outbound metadata, timestamps, close behavior and the byte cap.

## What the PacketPipe test does NOT prove

- It does not call NetworkSystem::onNewIncomingConnection.
- It does not create a NetworkIdentifier or register a BDS connection.
- It does not implement RakNet/NetherNet transport, Bedrock packet translation, encryption, or login authentication.
- It does not create a player, load a world for a Java client, or enable gameplay.

PacketPipeNetworkPeer is only a thread-safe, bounded mailbox at the BDS NetworkPeer interface. Its incoming data must already be valid Bedrock packet-stream data; outgoing BDS packets still need Java protocol translation before they can be sent over TCP.

## Remaining engineering work

1. Establish a supported BDS-side connection identity and register a real peer through the server's normal network path.
2. Implement the Bedrock transport/framing expected by the BDS network pipeline.
3. Implement Java-to-Bedrock login and identity handling without weakening production authentication.
4. Build packet codecs for the required gameplay systems and maintain Java/Bedrock protocol-version compatibility.
5. Keep the production BDS 1.26.66.1 deployment blocked until an official matching LeviLamina release exists or a separately validated adaptation is completed.
