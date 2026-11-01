package org.pad7.prismanative.post;

/** CPU frame-pacing heuristic, not GPU timing. Hysteresis avoids oscillation. */
public final class AdaptiveBloomPolicy {
    public enum Quality { BALANCED, LITE }
    private final long targetNanos;
    private Quality quality = Quality.BALANCED;
    private int slowFrames, fastFrames;
    private long observedFrames, lastFrameNanos;

    public AdaptiveBloomPolicy(double targetMillis) {
        if (!(targetMillis >= 8.0 && targetMillis <= 100.0))
            throw new IllegalArgumentException("Frame budget must be 8..100ms");
        targetNanos = (long)(targetMillis * 1_000_000.0);
    }
    public Quality observe(long nanos) {
        if (nanos <= 0 || nanos > 1_000_000_000L) return quality;
        observedFrames++;
        lastFrameNanos = nanos;
        if (nanos > targetNanos * 1.30) {
            slowFrames++;
            fastFrames = 0;
        } else if (nanos < targetNanos * 0.94) {
            fastFrames++;
            slowFrames = 0;
        } else {
            slowFrames = Math.max(0, slowFrames-1);
            fastFrames = Math.max(0, fastFrames-1);
        }
        if (quality == Quality.BALANCED && slowFrames >= 24) {
            quality = Quality.LITE;
            slowFrames = fastFrames = 0;
        } else if (quality == Quality.LITE && fastFrames >= 180) {
            quality = Quality.BALANCED;
            slowFrames = fastFrames = 0;
        }
        return quality;
    }
    public Quality quality() { return quality; }
    public long observedFrames() { return observedFrames; }
    public double lastFrameMillis() { return lastFrameNanos/1_000_000.0; }
}
