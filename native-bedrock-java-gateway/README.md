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

The CI workflow builds only the server mod on a Windows runner.

## Milestones

1. Load and unload the native module safely.
2. Verify Java status handshake and ping response on loopback.
3. Investigate LeviLamina/BDS NetworkSystem integration.
4. Prototype a synthetic Bedrock transport/session in an isolated branch.
5. Add Java login, authentication mapping and packet translation only after session injection is validated.

This is not yet a playable Java gateway.
