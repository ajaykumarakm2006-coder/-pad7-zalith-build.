# Native Java-to-Bedrock gateway prototype

This is an isolated LeviLamina server mod prototype. The current module targets Windows x64 BDS 1.26.60.6 / LeviLamina 26.60.13. It is not a production plugin.

## Runtime platform support

LeviMC documents the supported Linux server route as the Windows x64 BDS runtime under Wine, managed by `lip`. The native module remains a Windows x64 DLL; it is not a Linux ELF module and must not be copied into the existing Linux-native BDS process.

The CI workflow has a Linux runner that:
- installs `lip` using LeviMC's official install script;
- installs the supported Windows BDS + LeviLamina pair in an isolated temporary directory;
- loads the generated DLL through Wine;
- checks the loopback Java status handshake and ping;
- uploads the Wine startup log.

This establishes a Linux-hosting route for an isolated Wine-based server only after the Linux/Wine CI job passes. It does not migrate the production BDS container, reuse its world, or open any public ports. A production move from Linux-native BDS to Wine-based BDS would require a separate world-copy, performance, and compatibility test.

## Exact game-version compatibility

LeviMC's published supported-version table lists the LeviLamina 26.60.x line for BDS 1.26.60.6 and does not list BDS 1.26.66.1. The current workflow therefore asks `lip` to resolve the newest official loader for the three-part game version `1.26.66`. A successful setup is the compatibility signal; a failed setup is recorded as an informational warning. The test does not touch production.

The `lip setup --game` argument uses the three-part game version (for example, `1.26.60`), while BDS itself reports its full four-part build (for example, `1.26.60.6`). The production probe therefore uses `1.26.66` for the reported BDS build `1.26.66.1`; it lets `lip` choose a matching loader rather than assuming LeviLamina 26.60.13 is compatible.

Do not work around an unsupported pairing by changing only the xmake dependency version or copying a loader built for another BDS release into the production directory.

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
3. The Linux/Wine CI job is now configured with the documented three-part `lip` game-version syntax; see its result before treating Linux/Wine as verified.
4. The production-version probe now uses `lip`'s automatic loader resolution for game line 1.26.66; see the probe artifact before claiming production compatibility.
5. Java Login Start currently receives a deliberate disconnect; this is not a working Java login.
6. The test-only PacketPipe smoke test checks the in-memory bounded mailbox, including inbound/outbound metadata, timestamps, close behavior and the byte cap.

## What the PacketPipe test does NOT prove

- It does not call `NetworkSystem::onNewIncomingConnection`.
- It does not create a `NetworkIdentifier` or register a BDS connection.
- It does not implement RakNet/NetherNet transport, Bedrock packet translation, encryption, or login authentication.
- It does not create a player, load a world for a Java client, or enable gameplay.

PacketPipeNetworkPeer is only a thread-safe, bounded mailbox at the BDS NetworkPeer interface. Its incoming data must already be valid Bedrock packet-stream data; outgoing BDS packets still need Java protocol translation before they can be sent over TCP.

## Remaining engineering work

1. Establish a supported BDS-side connection identity and register a real peer through the server's normal network path.
2. Implement the Bedrock transport/framing expected by the BDS network pipeline.
3. Implement Java-to-Bedrock login and identity handling without weakening production authentication.
4. Build packet codecs for the required gameplay systems and maintain Java/Bedrock protocol-version compatibility.
5. Keep the production BDS 1.26.66.1 deployment blocked until the official resolver confirms a matching LeviLamina package set or a separately validated adaptation is completed.
