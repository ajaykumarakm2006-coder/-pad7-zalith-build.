# Native Java-to-Bedrock gateway prototype

This is an isolated LeviLamina server mod prototype. The current module targets Windows x64 BDS 1.26.60.6 / LeviLamina 26.60.13. It is not a production plugin.

## Runtime and game-version compatibility

LeviLamina's supported Linux server route is Windows x64 BDS under Wine, managed by `lip`. This is not a Linux ELF plugin for your current native BDS container.

The corrected `lip setup --game 1.26.66` production probe returned: no LeviLamina version supports game line 1.26.66. The supported isolated test remains game line 1.26.60 (which resolves to BDS 1.26.60.6) with LeviLamina 26.60.13. Do not copy this DLL into production BDS 1.26.66.1.

## What the code currently does

- Starts a loopback-only Java TCP listener on 127.0.0.1:25578.
- Handles Java server-list status and ping.
- Parses Java Login Start, but deliberately disconnects because login translation is not implemented.
- Provides a bounded in-memory `NetworkPeer` mailbox for future packet transport.
- Has CI smoke tests for the mailbox and, separately, the BDS `NetworkSystem::onNewIncomingConnection` handoff. The latter supplies a synthetic peer and identifier, verifies BDS creates a connection record, then closes the peer. It does not send a Bedrock Login packet or create a player.

## What is still required for a playable Java client

1. Java online-mode/session authentication and secure profile validation.
2. Safe identity mapping into a valid Bedrock login chain without bypassing Xbox Live authentication.
3. Bedrock transport/framing, negotiation and encryption for the BDS peer.
4. Java/Bedrock packet translation for login/configuration, chunks, movement, entities, inventory, blocks, chat, and dimensions.
5. An official LeviLamina release matching production BDS 1.26.66, or a separately validated native Linux extension path for that exact BDS build.

The NetworkSystem smoke test only validates a BDS connection-registration seam. It is not an end-to-end Java login, and no client should be asked to join yet.

## Safety boundary

- Production BDS, its world, account mappings, authentication and ports are not modified.
- The test runtime uses a separate temporary server and no public listener.
- The production-version compatibility probe is read-only and runs in an isolated CI directory.
- No authentication bypass or fabricated player identity is included.

## Build

```sh
xmake repo -u
xmake f -a x64 -m release -p windows --target_type=server --packet_pipe_smoke_test=y --network_registration_smoke_test=y -y
xmake -v -y
```

The CI workflow packages the source as a tarball because the private repository name ends with a period, which Windows cannot use as a checkout directory.
