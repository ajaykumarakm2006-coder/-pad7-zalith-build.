package org.pad7.prismanative.backend.vulkanmod;

import org.junit.jupiter.api.Test;

import java.util.concurrent.atomic.AtomicInteger;

import static org.junit.jupiter.api.Assertions.*;

/** Tests scoped allocation ownership without loading a Vulkan device. */
class PipelineConstructionScopeTest {
    @Test void failedCandidateReleasesEachRecordedAllocationExactlyOnce() {
        AtomicInteger releases = new AtomicInteger();
        Object first = new Object(), second = new Object();
        try (PipelineConstructionScope scope = PipelineConstructionScope.begin()) {
            PipelineConstructionScope.track(first, releases::incrementAndGet);
            PipelineConstructionScope.track(first, releases::incrementAndGet);
            PipelineConstructionScope.track(second, releases::incrementAndGet);
            RuntimeException failure = new RuntimeException("injected after allocation");
            scope.abort(failure);
            scope.abort(failure);
            assertEquals(2, releases.get());
        }
    }

    @Test void successfulCandidateTransfersOwnershipWithoutEarlyFree() {
        AtomicInteger releases = new AtomicInteger();
        try (PipelineConstructionScope scope = PipelineConstructionScope.begin()) {
            PipelineConstructionScope.track(new Object(), releases::incrementAndGet);
            scope.commit();
            scope.abort(new RuntimeException("ignored after commit"));
        }
        assertEquals(0, releases.get());
    }

    @Test void oneCleanupFailureDoesNotPreventOtherAllocationsFromReleasing() {
        AtomicInteger releases = new AtomicInteger();
        RuntimeException failure = new RuntimeException("construction failed");
        try (PipelineConstructionScope scope = PipelineConstructionScope.begin()) {
            PipelineConstructionScope.track(new Object(), () -> { throw new IllegalStateException("free failed"); });
            PipelineConstructionScope.track(new Object(), releases::incrementAndGet);
            scope.abort(failure);
        }
        assertEquals(1, releases.get());
        assertEquals(1, failure.getSuppressed().length);
    }

    @Test void stockConstructionOutsideScopeRecordsNothingAndNestedScopeIsRejected() {
        AtomicInteger releases = new AtomicInteger();
        PipelineConstructionScope.track(new Object(), releases::incrementAndGet);
        try (PipelineConstructionScope scope = PipelineConstructionScope.begin()) {
            assertThrows(IllegalStateException.class, PipelineConstructionScope::begin);
            scope.commit();
        }
        try (PipelineConstructionScope another = PipelineConstructionScope.begin()) { another.commit(); }
        assertEquals(0, releases.get());
    }
}
