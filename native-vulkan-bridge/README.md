# BROKEN — DO NOT INSTALL THE CURRENT BRIDGE JAR

The initial `Pad7_NativeVulkan_26.3_Bridge_Experimental.jar` was compiled using an incorrect **class** stub for the real Fabric Loader **interface**. It causes the confirmed 26.3 startup crash:

```
java.lang.IncompatibleClassChangeError:
Method net.fabricmc.loader.api.FabricLoader.getInstance()
must be InterfaceMethodref constant
```

The GitHub Actions green build only established Java compilation, **not runtime compatibility**. Remove this mod from the mods folder. It is not a port of VulkanMod and offers no GPU-engine functionality; the native Vulkan choice is available in Minecraft 26.3 Video Settings itself.

**Full VulkanMod 26.3 port remains UNBUILT.** Do not distribute the old bridge artifact as working.

---

# Pad7 Native Vulkan Bridge (Minecraft 26.3)
This is a **separate native-Vulkan preference helper**, NOT a port of VulkanMod and NOT a performance engine. Minecraft 26.3 already has Vulkan support. The Fabric preLaunch entrypoint modifies the graphics preference once and backs up options.txt. After a crash, the preference is NOT repeatedly forced. No Minecraft world, gameplay, HUD or controls are modified. Requires 26.3, Fabric Loader 0.19.5+, Java 25. Build using bash build.sh and JDK 21+. The compile-only Fabric API stubs are NOT bundled in the JAR. The full VulkanMod engine port is tracked by this branch's parent README.
