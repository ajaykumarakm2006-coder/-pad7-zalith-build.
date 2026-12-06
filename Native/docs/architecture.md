# Native architecture

## Goal

Accept a Java Edition TCP connection inside the BDS process, translate the Java protocol to the Bedrock-side packet/session model, and hand the resulting player session to BDS. Responses follow the reverse path.

The translation engine is C++ throughout. No JVM is loaded into BDS, and no second proxy process is required in the target design.

## Data path

```text
Java client
    |
    | Java TCP protocol
    v
In-process TCP transport
    |
    v
Java protocol codec
    |  framing, compression, encryption, packet-state handling
    v
Authentication and account mapper
    |  validated Java session + existing linked Bedrock account
    v
Java <-> Bedrock semantic translator
    |  login, chunks, movement, entities, inventory, blocks, chat, dimensions
    v
BDS adapter / internal peer
    |
    v
Existing BDS NetworkSystem and gameplay
```

The diagram is the intended design, not a claim that all stages exist today.

## Components and responsibilities

### 1. In-process TCP transport

Owns Java client sockets inside the BDS process. It uses bounded read buffers, a 64 KiB per-client read budget per I/O pass, a 256 KiB per-client write budget per pass, explicit connection limits, timeouts, and deterministic shutdown. The per-client read budget prevents a continuously readable socket from monopolizing the single I/O thread. A listener must remain loopback-only in early tests; a public listener is not enabled by the protocol-core milestone.

### 2. Java protocol codec

Owns Java packet framing, VarInts, packet IDs, protocol states, compression, encryption, and version-specific packet schemas. It must not call BDS APIs directly. The code currently implements the outer VarInt frame boundary and a minimal per-connection state parser wired into JavaTcpGateway for the handshake, status request/ping, and identification of Login Start. The gateway exposes native Login Start and Encryption Response handoff callbacks; without handlers it rejects login. Java RSA/PKCS#1-v1.5 key exchange, constant-time verify-token validation, signed-hex server hash generation, and continuous per-direction AES-128/CFB8 stream encryption are implemented. The stream transform operates before packet framing on inbound bytes and after framing on outbound bytes, so packet-length VarInts are encrypted too. The core includes a strict `hasJoined` response validator and the Windows BDS adapter includes a WinHTTP HTTPS GET transport with TLS validation. The bounded `JavaLoginAuthenticator` can connect the gateway's Login Start and Encryption Response callbacks to RSA validation and an asynchronous `hasJoined` worker pool. It returns the Mojang-verified profile to an application callback; that callback must still resolve the preserved Bedrock account mapping and schedule BDS player/peer work on the server thread. The module is not yet wired to a complete BDS player creation path. Compression, full packet schemas, and version negotiation are not implemented. Native keeps a separate incremental decoder per connection, caps input chunks, and enforces an aggregate ceiling on retained incomplete-frame buffers. The parser grows its buffer only as payload bytes arrive rather than reserving the full client-declared length.

### 3. Authentication and account mapper

Validates the Java player's online-mode session and maps the authenticated identity to the player's already-linked Bedrock account record. A Bedrock-side login must use valid Bedrock authentication/session material. A Java Microsoft account token is not silently treated as a Bedrock multiplayer token. The native core now has a bounded Bedrock Login packet encoder matching ViaBedrock's current authInfo/skin-JWT field layout. It accepts a Bedrock multiplayer JWT, skin JWT, explicit Full/SelfSigned mode, and multiplayer-token expiry. It performs structural/expiry checks only; it does not create credentials, refresh tokens, verify JWT signatures, or replace Microsoft/Xbox account authentication. The C++ core now has a read-only importer for ViaProxy's saved accountsV4 BedrockAccount records. It loads the saved multiplayer JWT, certificate JWTs, device ID, P-384 session keypair, optional P-256 device keypair and MSA refresh token into wipe-on-release secret buffers. It preserves each account's original array index and derives the same Bedrock UUID from XUID. It does not refresh tokens, modify saves.json, or choose a Bedrock account for a Java UUID; an explicit mapping provider is still required. A P-384 ES384 skin-JWT builder now accepts the selected account's session key, derived Bedrock UUID, saved device ID, verified Java display name, endpoint and a caller-provided RGBA skin/geometry resource. It produces the compact JWT with JOSE R||S signature encoding and ViaBedrock-style skin claims. It has not yet been wired to a default skin resource or live player mapping.

Existing player-account registrations must be preserved. No registration reset, fabricated JWT, token substitution, or authentication bypass is allowed.

### 4. Semantic translation

Converts equivalent game concepts, not merely packet numbers. Translation must account for differences in player login, item/block identifiers, entity metadata, inventory rules, chunk encoding, dimensions, movement, commands, chat, and resource packs.

Packet families are enabled incrementally only after round-trip or in-game tests demonstrate correct behavior.

### 5. BDS adapter

The adapter is the only component allowed to depend on a particular BDS/loader ABI. An opt-in registrar schedules a custom NetworkPeer on BDS's server thread and passes a synthetic RakNet-style NetworkIdentifier through the public virtual NetworkSystem::onNewIncomingConnection callback. This avoids calling private NetworkConnection constructors directly. The helper is not invoked automatically, and its runtime acceptance/teardown behavior has not yet been validated. If BDS accepts it, BDS still performs its own login and authentication checks; Native must supply valid Bedrock-side login packets and tokens. BDS remains responsible for world simulation and persistence.

The existing isolated LeviLamina prototype has a status-only listener; it does not register a player or demonstrate gameplay. The current API reference declares `NetworkSystem::onNewIncomingConnection` as a public virtual callback, but that alone does not prove a safe injection path: the engine's `NetworkConnection` constructor is still marked unavailable, and the peer identifier, authentication state, scheduler ownership, packet security, and teardown behavior need an isolated runtime test. A new `JavaTranslationPeer` implements only the abstract `NetworkPeer` packet handoff with bounded queues; it is not yet registered with BDS and is not a playable adapter. Do not guess private symbols or load the 1.26.60 adapter into a different BDS build.

## Version and loader boundary

LeviLamina is version-coupled to BDS. The current official releases and compatibility guidance show LeviLamina 26.60.x targeting BDS 1.26.60.6; the production server is 1.26.66.1. Do not build a production DLL against the 1.26.60 SDK and load it into 1.26.66.1.

The project therefore keeps its protocol core independent of LeviLamina. The BDS adapter will be added only after a matching supported loader/SDK or a separately validated native integration path is available.

## Memory strategy

The expected advantage is removing the extra Java process/JVM and the proxy-to-BDS network hop. It does not make active player sessions free.

Memory safeguards:

- One connection context per Java player.
- Bounded packet frames and per-session queues.
- No unbounded packet history or duplicate world/chunk cache.
- Reuse immutable packet schemas and translation tables.
- Keep large resource-pack/blob data on disk or stream it where possible.
- Track process RSS, allocator usage, per-session buffers, and queue high-water marks.
- Compare against the current proxy baseline under the same player count and gameplay workload.

No heap or RAM reduction percentage is promised until those measurements exist.

## Production isolation

During development, the production BDS instance, world, ports, Bedrock account records, and existing gateway remain untouched. Integration tests use an isolated server/runtime and test accounts. A cutover requires a separate explicit approval after compatibility, authentication, gameplay, stability, and rollback tests pass.
