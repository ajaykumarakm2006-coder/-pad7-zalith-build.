package org.pad7.prismanative.engine;

import org.junit.jupiter.api.Test;

import java.util.ArrayList;
import java.util.List;

import static org.junit.jupiter.api.Assertions.*;

class EngineSessionTest {
    @Test void failedCandidateKeepsPreviousAndNeverSubmitsCandidate() {
        List<String> retired = new ArrayList<>(), discarded = new ArrayList<>();
        EngineSession<String> session = new EngineSession<>(retired::add, discarded::add);
        session.stage("good");
        assertEquals("good", session.select("stock", p -> {}, e -> fail(e)));
        session.stage("invalid");
        List<Throwable> errors = new ArrayList<>();
        assertEquals("good", session.select("stock", p -> {
            if (p.equals("invalid")) throw new IllegalArgumentException("bad pipeline state");
        }, errors::add));
        assertEquals(List.of("invalid"), discarded);
        assertTrue(retired.isEmpty());
        assertEquals(1, errors.size());
    }

    @Test void swapAndDisableRetireUntilFenceOwnerReleases() {
        List<String> queued = new ArrayList<>(), destroyed = new ArrayList<>();
        EngineSession<String> session = new EngineSession<>(queued::add, destroyed::add);
        session.stage("one"); session.select("stock", p -> {}, e -> fail(e));
        session.stage("two"); session.select("stock", p -> {}, e -> fail(e));
        assertEquals(List.of("one"), queued);
        assertTrue(destroyed.isEmpty());
        session.disable();
        assertEquals(List.of("one", "two"), queued);
        assertEquals("stock", session.select("stock", p -> {}, e -> fail(e)));
        // Only the backend's completed-frame callback destroys queued objects.
        destroyed.addAll(queued);
        assertEquals(List.of("one", "two"), destroyed);
    }

    @Test void laterLazyStateFailureFallsBackBeforeDrawing() {
        List<String> retired = new ArrayList<>();
        EngineSession<String> session = new EngineSession<>(retired::add, p -> {});
        session.stage("active"); session.select("stock", p -> {}, e -> fail(e));
        assertEquals("stock", session.select("stock", p -> {
            throw new IllegalStateException("new blend variant rejected");
        }, e -> {}));
        assertNull(session.active());
        assertEquals(List.of("active"), retired);
    }

    @Test void replacingAnUnsubmittedCandidateDiscardsItImmediately() {
        List<String> discarded = new ArrayList<>();
        EngineSession<String> session = new EngineSession<>(p -> fail("Never submitted"), discarded::add);
        session.stage("one"); session.stage("two");
        assertEquals(List.of("one"), discarded);
        session.disable();
        assertEquals(List.of("one", "two"), discarded);
    }

    @Test void nativeLinkageFailureFallsBackBeforeCandidateIsPublished() {
        List<String> discarded = new ArrayList<>();
        EngineSession<String> session = new EngineSession<>(p -> fail("Never submitted"), discarded::add);
        session.stage("candidate");
        List<Throwable> errors = new ArrayList<>();
        assertEquals("stock", session.select("stock", p -> {
            throw new UnsatisfiedLinkError("missing native symbol");
        }, errors::add));
        assertNull(session.active());
        assertEquals(List.of("candidate"), discarded);
        assertInstanceOf(UnsatisfiedLinkError.class, errors.getFirst());
    }

    @Test void retirementFailureCannotDiscardTheNewlyCommittedGeneration() {
        List<String> discarded = new ArrayList<>();
        EngineSession<String> session = new EngineSession<>(p -> {
            throw new IllegalStateException("retirement queue failed");
        }, discarded::add);
        session.stage("old"); session.select("stock", p -> {}, e -> fail(e));
        session.stage("new");
        assertThrows(IllegalStateException.class, () -> session.select("stock", p -> {}, e -> fail(e)));
        assertEquals("new", session.active());
        assertTrue(discarded.isEmpty());
    }
}
