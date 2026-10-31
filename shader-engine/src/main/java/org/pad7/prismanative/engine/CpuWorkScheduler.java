package org.pad7.prismanative.engine;

import java.util.concurrent.ArrayBlockingQueue;
import java.util.concurrent.Callable;
import java.util.concurrent.CompletableFuture;
import java.util.concurrent.RejectedExecutionException;
import java.util.concurrent.ThreadPoolExecutor;
import java.util.concurrent.TimeUnit;
import java.util.concurrent.atomic.AtomicInteger;
import java.util.concurrent.atomic.AtomicLong;

/**
 * Bounded CPU-only jobs, never arbitrary Vulkan calls or mutable Minecraft world reads.
 * Android/Linux owns core placement. Reserving cores for simulation/rendering prevents
 * a background compile or scan from starving the game's main thread.
 */
public final class CpuWorkScheduler implements AutoCloseable {
    public record Snapshot(int workers, int queued, long submitted, long completed,
                           long failed, long rejected) {}

    private final ThreadPoolExecutor pool;
    private final int workers;
    private final AtomicLong submitted = new AtomicLong();
    private final AtomicLong completed = new AtomicLong();
    private final AtomicLong failed = new AtomicLong();
    private final AtomicLong rejected = new AtomicLong();

    public CpuWorkScheduler(int cores, int maxWorkers, int queueCapacity) {
        if (cores < 1 || maxWorkers < 1 || queueCapacity < 1)
            throw new IllegalArgumentException("CPU worker limits must be positive");
        workers = Math.max(1, Math.min(Math.max(1, cores - 2), Math.min(4, maxWorkers)));
        AtomicInteger serial = new AtomicInteger();
        pool = new ThreadPoolExecutor(workers, workers, 10L, TimeUnit.SECONDS,
                new ArrayBlockingQueue<>(queueCapacity), command -> {
                    Thread worker = new Thread(command, "PrismaNative-cpu-" + serial.incrementAndGet());
                    worker.setDaemon(true);
                    worker.setPriority(Math.max(Thread.MIN_PRIORITY, Thread.NORM_PRIORITY - 1));
                    return worker;
                }, new ThreadPoolExecutor.AbortPolicy());
        pool.allowCoreThreadTimeOut(true);
    }

    public static CpuWorkScheduler forDevice() {
        return new CpuWorkScheduler(Runtime.getRuntime().availableProcessors(), 4, 8);
    }

    public <T> CompletableFuture<T> submit(Callable<T> work) {
        if (work == null) throw new IllegalArgumentException("No CPU work supplied");
        CompletableFuture<T> result = new CompletableFuture<>();
        try {
            pool.execute(() -> {
                if (result.isCancelled()) return;
                try {
                    T output = work.call();
                    completed.incrementAndGet();
                    result.complete(output);
                } catch (Throwable failure) {
                    failed.incrementAndGet();
                    result.completeExceptionally(failure);
                }
            });
            submitted.incrementAndGet();
        } catch (RejectedExecutionException rejection) {
            rejected.incrementAndGet();
            result.completeExceptionally(rejection);
        }
        return result;
    }

    public Snapshot snapshot() {
        return new Snapshot(workers, pool.getQueue().size(), submitted.get(),
                completed.get(), failed.get(), rejected.get());
    }

    @Override public void close() {
        pool.shutdownNow();
    }
}
