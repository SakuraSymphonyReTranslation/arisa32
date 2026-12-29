package org.dc4engine;

/** Only sample the authenticated heartbeat. Asset requests include transfer time. */
final class BridgePing {
    static final int WAITING = -1, STALE = -2;
    static final int STALE_MS = 3000;
    private static final int LIBRARY_INTERVAL_MS = 7000;
    private long lastReply;
    private boolean visible;
    private long sampledAt;
    private int ms = WAITING;

    synchronized void setVisible(boolean enabled, long now) {
        if (visible == enabled) return;
        sampledAt = now;
        ms = WAITING;
        visible = enabled;
    }

    synchronized boolean due(long now) {
        return visible || now - lastReply >= LIBRARY_INTERVAL_MS;
    }

    synchronized void received(long start, long end) {
        lastReply = end;
        if (!visible || start < sampledAt) return;
        sampledAt = end;
        ms = (int) Math.max(1, end - start);
    }

    synchronized int reading(long now) {
        if (!visible) return WAITING;
        return now - sampledAt >= STALE_MS ? STALE : ms;
    }

    static int bars(int ms) {
        if (ms < 0) return 0;
        if (ms <= 50) return 3;
        return ms <= 150 ? 2 : 1;
    }
}
