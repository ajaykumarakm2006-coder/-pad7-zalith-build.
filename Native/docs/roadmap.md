# Native implementation roadmap

## Milestone 0 — portable protocol core

Status: **started**

- [x] C++20/CMake project independent of BDS SDK.
- [x] Java VarInt codec with malformed and overlong input checks.
- [x] Incremental Java packet frame decoder.
- [x] Per-frame size limit and fail-closed decoder state.
- [x] Avoid reserving the entire untrusted frame length before payload bytes arrive.
- [x] Per-connection decoders with an aggregate retained-buffer memory ceiling.
- [x] Unit tests and CI build.
- [ ] Fuzz/property tests for frame and VarInt parsing.

Exit criteria: clean build, all tests pass, parser has bounded allocation behavior.

## Milestone 1 — connection/session foundation

Status: **transport foundation implemented; load validation remains**

- [x] One I/O thread owns sockets; no thread-per-player design.
- [x] Loopback-first IPv4 listener with OS-assigned ephemeral test port.
- [x] Connection limit (maximum 48 for the select-based portable backend).
- [x] Bounded outbound queues by bytes and queued-write count, per connection and globally.
- [x] Per-client read/write work budgets per I/O pass to limit starvation under sustained traffic.
- [x] Idle connection timeout and deterministic stop/disconnect callbacks.
- [x] Loopback integration test covers accept, receive, queued reply, and disconnect.
- [x] Per-connection Java frame sessions, input-chunk cap, and aggregate incomplete-frame buffer limit.
- [ ] Stress tests for concurrent clients, queue pressure, slow readers, and shutdown races.
- [x] Unit tests for fragmented frames across independent sessions and aggregate memory-budget rejection.
- [ ] Integrate the session manager in the TCP callback and stress concurrent clients.

No BDS login or public listener is enabled at this milestone.

Exit criteria: many idle/test sessions remain bounded and shut down cleanly under stress.

## Milestone 2 — Java handshake and protocol-state foundation

Status: **handshake/status/login-start parser and status-only response path implemented**

- [x] Parse the Java handshake packet and validate protocol version, host string, port and intended next state.
- [x] Validate the server address UTF-8 encoding and packet boundaries.
- [x] Recognize status request and status ping payloads.
- [x] Identify Login Start but do not treat it as authenticated or create a Bedrock player.
- [x] Wire the handshake/status/login-start state machine into JavaTcpGateway.
- [x] Implement correct status JSON response and ping echo handling.
- [x] Add a standalone status-only listener to verify TCP reachability and Minecraft server-list polling.
- [x] Pin the status endpoint to current Java 26.3 protocol 777 and verify the handshake/status/ping path from an external GitHub runner.
- [x] Return an explicit Login Disconnect reason instead of silently closing a status-only connection.

## Milestone 3 — Java login and identity

- Pin an explicitly supported Java client protocol version.
- Implement login-state packet handling, modern encryption/compression negotiation, and online-mode session verification.
- Define a secure mapping contract to the existing linked Bedrock account records.
- Obtain and validate the Bedrock-side session material required by BDS.
- Preserve all existing registrations and identity mappings.

Exit criteria: no player is admitted with an unverified Java identity or missing/invalid Bedrock session.

## Milestone 4 — BDS native peer adapter

Current status: a bounded custom `NetworkPeer` packet handoff primitive and an opt-in `BdsPeerRegistrar` have been added. The registrar queues work via `ServerInstance::queueForServerThread` and calls the public virtual `NetworkSystem::onNewIncomingConnection` with a synthetic RakNet-style identifier. It is not called automatically; compile and isolated runtime acceptance/teardown still need verification. Authentication state, valid Bedrock login material, packet security, and gameplay are not implemented. No matching official LeviLamina build for production BDS 1.26.66.1 has been confirmed. The isolated 1.26.60.6 test BDS can only be used for ABI experiments, not as evidence of production compatibility.


- [x] Add a bounded `NetworkPeer` queue bridge with FIFO metadata/timestamp preservation and graceful/fatal close semantics.
- [x] Add portable tests for packet-count, per-packet, aggregate-byte, FIFO, close, and concurrent-producer behavior.
- [x] Add an opt-in BDS peer registrar using the server-thread queue and public virtual incoming-connection callback.
- [ ] Compile the registrar against the exact isolated LeviLamina SDK.
- [ ] Runtime-test acceptance, authentication rejection, and teardown in isolated BDS.
- Select a loader/API that exactly matches the test BDS binary, or validate a direct BDS ABI adapter.
- Validate whether the public virtual `NetworkSystem::onNewIncomingConnection` callback can safely register a custom peer on the pinned SDK.
- Revalidate incoming-peer registration and connection lifetime.
- Feed only valid Bedrock protocol packets through the BDS networking path.
- Test teardown, timeout, malformed packets, and server shutdown.

Exit criteria: one synthetic test session reaches BDS login safely without creating a production player.

## Milestone 5 — minimum playable translation

Implement and test in this order:

1. Login, play configuration, keepalive, disconnect.
2. Join game, player abilities, position and rotation.
3. Chunk and dimension data.
4. Entity spawn, metadata and movement.
5. Blocks and interactions.
6. Inventory, items and container transactions.
7. Chat, commands, resource packs and remaining gameplay.

Each feature needs protocol tests and isolated in-game tests before the next family is enabled.

## Milestone 6 — load, memory and cutover validation

- Test 1, then 3–5, then the planned 15-player load.
- Measure BDS process RSS and memory attributable to Native.
- Compare against the existing shared ViaProxy setup under equivalent conditions.
- Validate disconnect/reconnect, multiple mapped accounts, and resource-pack delivery.
- Prepare rollback and only then consider a production cutover.

## Non-goals for early milestones

- Do not replace BDS with a Java server.
- Do not add a second proxy to production.
- Do not modify the live world, account map, authentication configuration, or ports.
- Do not claim Java clients can join until the complete login and gameplay path is tested.
