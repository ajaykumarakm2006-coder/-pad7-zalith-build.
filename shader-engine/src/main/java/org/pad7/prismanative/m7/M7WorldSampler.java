package org.pad7.prismanative.m7;

import net.minecraft.client.Camera;
import net.minecraft.client.Minecraft;
import net.minecraft.client.multiplayer.ClientLevel;
import net.minecraft.core.BlockPos;
import net.minecraft.world.item.BlockItem;
import net.minecraft.world.item.ItemStack;
import net.minecraft.world.level.material.FogType;
import net.minecraft.world.phys.Vec3;
import net.minecraft.world.attribute.EnvironmentAttributes;
import org.joml.Matrix4f;
import org.joml.Vector3fc;
import java.util.ArrayList;
import java.util.Comparator;
import java.util.List;

/**
 * World reads happen ONLY on Minecraft's client/render thread; never a shaderc
 * worker. Four nearby luminous blocks are cached and reused across frames.
 * This does not modify simulation, vanilla light propagation, or light levels.
 */
public final class M7WorldSampler {
    public record Light(float x, float y, float z, float radius) {}
    public record Frame(float sunU, float sunV, float sunStrength, float rain,
                        float inWater, float seconds, float darkening,
                        Matrix4f inverseViewProjection, List<Light> lights) {
        public Frame { lights = List.copyOf(lights); }
    }

    private record WorldLight(double x, double y, double z, float radius) {}
    private final ArrayList<WorldLight> cachedWorldLights = new ArrayList<>();
    private ClientLevel sampledLevel;
    private int framesSinceScan = 100;
    private int cachedX = Integer.MIN_VALUE, cachedY, cachedZ;
    private long scans;
    private int lastCandidates;

    private static float[] values(Vector3fc v) {
        return new float[]{v.x(), v.y(), v.z()};
    }

    public Frame capture(Minecraft mc, M7Options options, float partialTick, float fov) {
        Camera camera = mc.gameRenderer.getMainCamera();
        Vec3 pos = camera.position();
        if (mc.level != sampledLevel) {
            reset();
            sampledLevel = mc.level;
        }
        if (mc.level == null)
            return new Frame(-10f, -10f, 0f, 0f, 0f, 0f, 1f, new Matrix4f(),
                    List.of());

        long time = mc.level.getDayTime();
        float rain = mc.level.getRainLevel(partialTick);
        // Use the same interpolated environment angle as Minecraft's sun disc,
        // including dimension/datapack timelines, rather than a linear clock.
        float sunDegrees = camera.attributeProbe().getValue(EnvironmentAttributes.SUN_ANGLE, partialTick);
        var sun = M7SunMath.fromSkyAngle((float)Math.toRadians(sunDegrees),
                mc.level.dimensionType().hasSkyLight() ? mc.level.getSkyDarken() : 15, rain);
        float width = Math.max(1, mc.getWindow().getWidth());
        float height = Math.max(1, mc.getWindow().getHeight());
        float[] sunUv = M7SunMath.project(sun,
                values(camera.leftVector()), values(camera.upVector()),
                values(camera.forwardVector()),
                (float) Math.toRadians(fov), width / height);

        Matrix4f view = new Matrix4f().lookAlong(camera.forwardVector(), camera.upVector());
        Matrix4f inverse = new Matrix4f(mc.gameRenderer.getProjectionMatrix(fov))
                .mul(view).invert();

        int bx = (int)Math.floor(pos.x);
        int by = (int)Math.floor(pos.y);
        int bz = (int)Math.floor(pos.z);
        if (options.localLights()
                && (++framesSinceScan >= 30 || Math.abs(bx-cachedX) >= 3
                    || Math.abs(by-cachedY) >= 2 || Math.abs(bz-cachedZ) >= 3)) {
            scanLights(mc, bx, by, bz, pos);
            cachedX = bx; cachedY = by; cachedZ = bz;
            framesSinceScan = 0;
        }
        ArrayList<Light> visible = new ArrayList<>(4);
        if (options.localLights()) {
            if (mc.player != null) {
                int held = Math.max(itemLight(mc.player.getMainHandItem()),
                        itemLight(mc.player.getOffhandItem()));
                if (held >= 6)
                {
                    var offset = M7CameraMath.heldLight(camera.upVector(), camera.forwardVector());
                    visible.add(new Light(offset.x, offset.y, offset.z, held * 0.58f));
                }
            }
            for (WorldLight light : cachedWorldLights) {
                if (visible.size() >= 4) break;
                visible.add(new Light((float)(light.x() - pos.x),
                        (float)(light.y() - pos.y), (float)(light.z() - pos.z),
                        light.radius()));
            }
        }
        boolean underwater = options.underwater() && camera.getFluidInCamera() == FogType.WATER;
        // Daylight must not turn off when the player looks away from the sun.
        return new Frame(sunUv[0], sunUv[1], sun.strength(), rain,
                underwater ? 1.0f : 0.0f,
                Math.floorMod(time, 24000L) * 0.05f,
                Math.max(0, Math.min(1, mc.level.getSkyDarken() / 15.0f)),
                inverse, visible);
    }

    private static int itemLight(ItemStack item) {
        if (item.isEmpty() || !(item.getItem() instanceof BlockItem block)) return 0;
        return Math.max(0, block.getBlock().defaultBlockState().getLightEmission());
    }

    private void scanLights(Minecraft mc, int bx, int by, int bz, Vec3 camera) {
        scans++;
        cachedWorldLights.clear();
        ArrayList<WorldLight> found = new ArrayList<>();
        BlockPos.MutableBlockPos p = new BlockPos.MutableBlockPos();
        for (int y = -4; y <= 4; y++) {
            for (int x = -6; x <= 6; x++) {
                for (int z = -6; z <= 6; z++) {
                    p.set(bx + x, by + y, bz + z);
                    if (!mc.level.hasChunkAt(p)) continue;
                    int emission = mc.level.getBlockState(p).getLightEmission();
                    if (emission < 7) continue;
                    double cx = p.getX() + 0.5, cy = p.getY() + 0.5, cz = p.getZ() + 0.5;
                    found.add(new WorldLight(cx, cy, cz, emission * 0.57f));
                }
            }
        }
        found.sort(Comparator.comparingDouble(l -> {
            double dx = l.x()-camera.x, dy=l.y()-camera.y, dz=l.z()-camera.z;
            return dx*dx+dy*dy+dz*dz;
        }));
        lastCandidates = found.size();
        for (int i=0;i<Math.min(4,found.size());i++) cachedWorldLights.add(found.get(i));
    }

    public long scans() { return scans; }
    public int lastCandidates() { return lastCandidates; }

    public void reset() {
        cachedWorldLights.clear();
        sampledLevel = null;
        framesSinceScan = 100;
        cachedX = Integer.MIN_VALUE;
        cachedY = cachedZ = lastCandidates = 0;
        scans = 0;
    }
}
