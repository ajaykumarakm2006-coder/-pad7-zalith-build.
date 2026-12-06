# Native

**Native** is the standalone C++ project for integrating Java Edition players directly into the existing Bedrock Dedicated Server (BDS) process.

The long-term goal is an in-process native translation module: one BDS process, no embedded JVM, and no additional ViaProxy process. BDS remains the authoritative server for the world, entities, inventories, and gameplay.

**Status: experimental / foundation stage**

The first milestones are a portable C++20 protocol core, bounded in-process TCP transport, and per-connection frame-session manager. They currently implement:

- Bounded Java Minecraft VarInt decoding and encoding.
- Incremental Java packet-frame decoding across fragmented TCP reads.
- Multiple-frame decoding from one input buffer.
- Rejection of malformed, overlong, empty, and oversized frames.
- Per-connection decoder state and a global cap on retained incomplete-frame memory.
- Parser buffers grow only as bytes arrive, rather than reserving a client-declared frame size immediately.
- A one-I/O-thread TCP listener with bounded per-connection/global outbound queues and per-client read/write work budgets for fairness.
- A loopback integration test for accepting a client, receiving bytes, replying, and disconnecting.
- A Java handshake/status/login-start protocol state machine, wired into each TCP session.
- A native Bedrock Login packet encoder that accepts an already-issued Bedrock multiplayer JWT and skin JWT, preserves the Full/SelfSigned mode explicitly, rejects expired/malformed credentials, and emits the current ViaBedrock Login field layout.
- A tested Java online-mode server-hash helper (SHA-1 over server ID + shared secret + DER public key, rendered as Minecraft's signed hexadecimal integer).
- A Mojang `hasJoined` verifier that validates HTTP status, profile UUID, and case-insensitive profile-name matching; its URL and JSON handling are covered by mock-transport tests.
- A bounded Java online-mode authentication worker pool that validates RSA responses, enables AES/CFB8, and runs `hasJoined` off the shared socket I/O thread. The authenticated callback receives Mojang's verified profile independently of the untrusted Login Start UUID.
- A Windows WinHTTP HTTPS GET client for the BDS adapter, with TLS certificate validation enabled and a bounded response body.
- A read-only importer for ViaProxy's saved `accountsV4` BedrockAccount records, including the saved P-384 session key, optional P-256 device key, XUID/Bedrock UUID, multiplayer token, certificate chain and MSA refresh credentials.
- An ES384-signed Bedrock skin-JWT builder using the imported P-384 key, ViaBedrock-compatible `x5u`/skin claims, FNV1 ClientRandomId and device-platform mapping; tests verify its JOSE signature cryptographically.
- RSA/PKCS#1-v1.5 key exchange for Java Login Encryption Request/Response, constant-time verify-token checking, and continuous AES-128/CFB8 encrypt/decrypt contexts.
- A transport write hook and per-connection gateway encryption state so the outer packet-length VarInt is encrypted together with packet ID and payload.
- Parsing of bounded RSA-encrypted fields in Encryption Response and transition to Login Acknowledged after encryption.
- Validation of handshake fields and UTF-8 server address strings.
- Recognition of status request, status ping, and Login Start without pretending login is authenticated.
- A native Login Start / Encryption Response handoff wired to the isolated BDS module's bounded online-mode authenticator worker pool.
- Protocol-state validation before raw packet callbacks are dispatched.
- A standalone status-only listener executable for testing Java server-list ping/response and basic public TCP reachability.
- An explicit encrypted Java Login Disconnect after successful online-mode authentication, until the BDS player/peer integration is proven.
- Standalone CMake tests that do not require BDS or LeviLamina; OpenSSL Crypto is required for RSA/AES primitives.

**The isolated BDS module now performs Java online-mode authentication but cannot yet accept playable Java clients.** The `native_status_server` executable is strictly a server-list status/ping test: it responds to status queries and then explicitly rejects login attempts. Java online-mode login authentication is now wired into the isolated LeviLamina module: valid Java sessions are checked through Mojang's HTTPS `hasJoined` endpoint and then explicitly disconnected with a clear message. That is an authentication integration test, not a playable Java-to-Bedrock join. Microsoft/Xbox token acquisition and refresh, secure existing Bedrock account-state import/storage, Bedrock ECDSA session-key handling, verified BDS peer registration/player creation, compression, and gameplay translation are not implemented. The isolated BDS module currently verifies Java identity through Mojang's HTTPS `hasJoined` endpoint, then explicitly disconnects because the native Bedrock account and BDS peer path is not ready. The new Bedrock Login encoder is only a packet-building primitive: it does not verify JWT signatures or mint/refresh credentials; BDS must validate the signed tokens.

## Design constraints

1. Keep all translation code native C++; do not embed a JVM.
2. Keep the live Bedrock server, world, account mappings, authentication settings, and ports unchanged during development.
3. Do not create a second production proxy or a second BDS instance.
4. Reuse existing valid Bedrock account mappings; never fabricate identity tokens or bypass Microsoft/Xbox authentication.
5. Bound per-connection buffers and queues. Reject invalid input before allocating large buffers.
6. Treat each BDS build as a separate compatibility target. Do not load a native module built for a different server/loader ABI.
7. Prove memory usage with measurements before claiming a saving.

## Build and test

Requirements: CMake 3.20+, a C++20 compiler, and OpenSSL 3.x (Crypto).

```sh
cmake -S Native -B Native/build -DCMAKE_BUILD_TYPE=Release
cmake --build Native/build --config Release
ctest --test-dir Native/build --build-config Release --output-on-failure
./Native/build/native_status_server 0.0.0.0 25580
```

OpenSSL Crypto is required for the RSA and AES login exchange.

## Repository layout

- `include/native/protocol`: portable protocol primitives.
- `src/protocol`: protocol implementations.
- `include/native/net` and `src/net`: bounded TCP transport.
- `tests`: dependency-free test executable.
- `docs/architecture.md`: target architecture and integration boundaries.
- `docs/roadmap.md`: staged implementation plan.

## Relationship to the earlier prototype

The earlier `native-bedrock-java-gateway` folder remains an isolated research prototype. Native is a separate implementation path with a standalone core; it does not overwrite or depend on that prototype's current LeviLamina build.

## Current compatibility note

The official LeviLamina supported-versions page currently maps LeviLamina 26.60.x to BDS 1.26.60.6. The production server is 1.26.66.1, so the project must not assume that this loader/API is compatible with the production binary. See [LeviLamina supported versions](https://levimc.org/LeviLamina/versions/) and [LeviLamina's release history](https://github.com/LiteLDev/LeviLamina/releases).

A standalone C++ protocol core lets development continue while the exact BDS integration ABI is verified.
