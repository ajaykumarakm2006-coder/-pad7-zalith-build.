# Pad7 Freedreno Env Fix — Zalith RendererPlugin v2

**Purpose:** Fix the specific `/lib/arm64/(null)` crash caused by `LIB_MESA_NAME` missing when Zalith uses built-in `gallium_freedreno`.

This is an **Android APK renderer plugin** recognized by Zalith Launcher 2 via `fclPlugin_V2` metadata. It does NOT contain a GPU library, does NOT replace VulkanMod, and does NOT modify JVM arguments. It uses Zalith's already-shipped `libOSMesa_8.so`.

### Native environment
```
POJAV_RENDERER=gallium_freedreno
LIB_MESA_NAME=libOSMesa_8.so
```

The renderer ID is provided via the plugin's `rendererId` metadata; the variable via its `NormalEnv`. This keeps the native bridge's Freedreno configuration unchanged.

### Install
1. Install the signed `Pad7-Freedreno-EnvFix-debug.apk` artifact, as an app.
2. Fully close/reopen Zalith.
3. In **Renderer**, choose **Freedreno (Pad7 env fix)** (rather than built-in Freedreno).
4. In the version-specific settings for Minecraft **1.21.11**, ensure this plugin renderer is selected.
5. Launch and check the Env Map for `LIB_MESA_NAME=libOSMesa_8.so`. The prior `/arm64/(null)` should be gone.

If the plugin does not appear, check Zalith's plugin scanning in Settings, and check launcher logs.

### Important limits
- Does not provide new drivers or guarantee compatibility/performance.
- Target max supported version 26.2 (same as built-in Freedreno's displayed support; Zalith source uses 26.3-snapshot-3 internally).
- Renderer may fail for other reasons after the missing-path bug is fixed.
- If it fails, select MobileGlues again. It is independent and retains original launcher data.
- NEVER add `-DLIB_MESA_NAME` to JVM args; a Java property is not a native process environment variable.

### Build
```bash
gradle :app:assembleDebug
```
Built with Android Gradle Plugin 8.7.3, compileSdk 35, Java 17.
