#!/data/data/com.termux/files/usr/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
root="$PWD"
classes="$(mktemp -d)"
sandbox="$(mktemp -d)"
trap 'rm -rf "$classes" "$sandbox"' EXIT
javac --release 21 -d "$classes" src/main/java/org/pad7/prismanative/NativePackSource.java src/main/java/org/pad7/prismanative/pack/*.java src/main/java/org/pad7/prismanative/settings/EngineSettings.java tests/NativePackSourceTest.java
mkdir -p "$sandbox/config" "$sandbox/shaderpacks"
java -cp "$classes" org.pad7.prismanative.NativePackSourceTest "$sandbox" disabled
cp "$root/dist/PrismaNative-Natural-v0.3.zip" "$sandbox/shaderpacks/"
printf 'enabled=true\npack=PrismaNative-Natural-v0.3.zip\n' > "$sandbox/config/prismanative.properties"
java -cp "$classes" org.pad7.prismanative.NativePackSourceTest "$sandbox" enabled
printf 'enabled=true\npack=../escape.zip\n' > "$sandbox/config/prismanative.properties"
java -cp "$classes" org.pad7.prismanative.NativePackSourceTest "$sandbox" disabled
