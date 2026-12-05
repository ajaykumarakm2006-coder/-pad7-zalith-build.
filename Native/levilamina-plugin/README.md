# Native LeviLamina test adapter

This optional module embeds the **same Native C++ TCP/session/protocol core** into an isolated LeviLamina Bedrock Dedicated Server process.

## Exact compatibility target

- LeviLamina: **26.60.13**
- BDS: **1.26.60.6**
- Target: the isolated test server in `/opt/java2bedrock-native-test`
- Listener: `127.0.0.1:25579/TCP` only

It must not be loaded into the production BDS 1.26.66.1 binary. LeviLamina is version-coupled to BDS, and this adapter is compiled against the 26.60.13/1.26.60.6 pair.

## What it proves

The module loads in the BDS process and starts the Native C++ status/session gateway from its `enable()` lifecycle. It uses the project’s shared `JavaTcpGateway`, rather than a separate proxy/JVM or a duplicate status implementation.

The listener is loopback-only and status-only. It answers Java 26.3 server-list status and ping, then returns a Java Login Disconnect message. It **does not** authenticate a Java account, create a Bedrock peer/player, or translate gameplay packets.

## Build

On Windows x64 with xmake, LLVM/clang-cl, and the LeviMC package repository:

```powershell
xmake repo -u
xmake f -a x64 -m release -p windows --target_type=server -y
xmake -v -y
```

The GitHub Actions workflow produces a `native-java-gateway-server-win-x64` artifact for this exact test ABI.

## Next hard blocker

The LeviLamina API reference marks `ServerNetworkSystem::onNewIncomingConnection` as not publicly available. A supported BDS peer-injection route therefore needs explicit MCAPI access or another documented public API. Do not guess private symbols, forge player identities, or bypass Bedrock authentication.
