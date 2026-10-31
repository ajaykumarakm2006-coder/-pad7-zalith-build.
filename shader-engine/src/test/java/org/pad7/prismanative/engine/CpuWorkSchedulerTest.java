package org.pad7.prismanative.engine;

import org.junit.jupiter.api.Test;
import java.util.concurrent.CompletionException;
import java.util.concurrent.CountDownLatch;
import java.util.concurrent.TimeUnit;
import java.util.concurrent.atomic.AtomicInteger;
import static org.junit.jupiter.api.Assertions.*;

class CpuWorkSchedulerTest {
    @Test void limitsWorkersAndKeepsCpuTasksOffCallerThread() {
        String caller = Thread.currentThread().getName();
        try (CpuWorkScheduler workers = new CpuWorkScheduler(8, 4, 8)) {
            assertEquals(4, workers.snapshot().workers());
            String executed = workers.submit(() -> Thread.currentThread().getName()).join();
            assertTrue(executed.startsWith("PrismaNative-cpu-"));
            assertNotEquals(caller, executed);
            assertEquals(1, workers.snapshot().submitted());
            assertEquals(1, workers.snapshot().completed());
        }
    }

    @Test void boundedQueueRejectsOverloadInsteadOfBlockingRenderThread() throws Exception {
        try (CpuWorkScheduler workers = new CpuWorkScheduler(2, 1, 1)) {
            CountDownLatch started = new CountDownLatch(1);
            CountDownLatch release = new CountDownLatch(1);
            var running = workers.submit(() -> {
                started.countDown();
                release.await(5, TimeUnit.SECONDS);
                return "first";
            });
            assertTrue(started.await(5, TimeUnit.SECONDS));
            var queued = workers.submit(() -> "second");
            try {
                var rejected = workers.submit(() -> "third");
                assertThrows(CompletionException.class, rejected::join);
                assertEquals(1, workers.snapshot().rejected());
                assertEquals(1, workers.snapshot().queued());
            } finally {
                release.countDown();
            }
            assertEquals("first", running.join());
            assertEquals("second", queued.join());
        }
    }

    @Test void failuresAreReportedWithoutTakingDownOtherWorkers() {
        try (CpuWorkScheduler workers = new CpuWorkScheduler(4, 2, 3)) {
            assertThrows(CompletionException.class, workers.submit(() -> {
                throw new IllegalStateException("broken source");
            })::join);
            assertEquals(42, workers.submit(() -> 42).join());
            assertEquals(1, workers.snapshot().failed());
            assertEquals(1, workers.snapshot().completed());
        }
    }

    @Test void independentCpuJobsActuallyExecuteInParallel() throws Exception {
        try (CpuWorkScheduler workers = new CpuWorkScheduler(8, 2, 4)) {
            CountDownLatch bothStarted = new CountDownLatch(2);
            CountDownLatch release = new CountDownLatch(1);
            var first = workers.submit(() -> {
                bothStarted.countDown();
                release.await(5, TimeUnit.SECONDS);
                return "terrain";
            });
            var second = workers.submit(() -> {
                bothStarted.countDown();
                release.await(5, TimeUnit.SECONDS);
                return "clouds";
            });
            try {
                assertTrue(bothStarted.await(5, TimeUnit.SECONDS),
                        "Both CPU jobs must start before either is released");
            } finally {
                release.countDown();
            }
            assertEquals("terrain", first.join());
            assertEquals("clouds", second.join());
        }
    }

    @Test void noOversubscriptionOnTinyDevices() {
        try (CpuWorkScheduler workers = new CpuWorkScheduler(1, 4, 4)) {
            assertEquals(1, workers.snapshot().workers());
        }
    }
}
