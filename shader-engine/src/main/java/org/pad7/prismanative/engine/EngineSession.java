package org.pad7.prismanative.engine;

import java.util.Objects;
import java.util.function.Consumer;

/** Render-thread transaction. A candidate is never published before preflight. */
public final class EngineSession<T> {
    private final Consumer<T> retire;
    private final Consumer<T> discard;
    private T active;
    private T pending;

    public EngineSession(Consumer<T> retire, Consumer<T> discard) {
        this.retire = Objects.requireNonNull(retire);
        this.discard = Objects.requireNonNull(discard);
    }

    public void stage(T candidate) {
        Objects.requireNonNull(candidate);
        if (pending != null) discard.accept(pending);
        pending = candidate;
    }

    public T select(T stock, Consumer<T> preflight, Consumer<Throwable> error) {
        if (pending != null) {
            T candidate = pending;
            pending = null;
            try {
                preflight.accept(candidate);
            } catch (RuntimeException | LinkageError failure) {
                discard.accept(candidate); // No draw has ever referenced this candidate.
                error.accept(failure);
                candidate = null;
            }
            if (candidate != null) {
                T previous = active;
                active = candidate;
                if (previous != null) retire.accept(previous);
                return active;
            }
        }
        if (active != null) {
            try {
                preflight.accept(active); // A new fixed-function state can fail lazily.
                return active;
            } catch (RuntimeException | LinkageError failure) {
                T rejected = active;
                active = null;
                retire.accept(rejected);
                error.accept(failure);
            }
        }
        return stock;
    }

    public void disable() {
        if (pending != null) {
            discard.accept(pending);
            pending = null;
        }
        if (active != null) {
            retire.accept(active);
            active = null;
        }
    }

    /** Used only at the renderer's idle teardown, never during a draw/reload. */
    public void destroy(Consumer<T> destroy) {
        if (pending != null) destroy.accept(pending);
        if (active != null) destroy.accept(active);
        pending = active = null;
    }

    public T active() { return active; }
    public T pending() { return pending; }
}
