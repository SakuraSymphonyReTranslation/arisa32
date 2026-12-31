package org.dc4engine;

import java.io.File;
import java.io.IOException;
import java.util.HashMap;
import java.util.ArrayList;
import java.util.List;
import java.util.Map;
import java.util.concurrent.locks.ReentrantLock;

final class SaveFileAccess {
    private static final ReentrantLock transfer = new ReentrantLock();
    private static final Map<Object, List<String>> games = new HashMap<>();

    static final class BusyException extends IOException {
        BusyException() { super("Saves are in use. Try again after the game or save operation finishes."); }
    }

    static final class Lease implements AutoCloseable {
        private boolean closed;

        @Override public void close() {
            synchronized (SaveFileAccess.class) {
                if (closed) return;
                closed = true;
                transfer.unlock();
            }
        }
    }

    static Lease acquire(File directory) throws IOException {
        return acquireForPausedGame(directory, null);
    }

    // The caller must stop and join its engine thread before allowing its own transfer.
    static synchronized Lease acquireForPausedGame(File directory, Object pausedOwner) throws IOException {
        String path = directory.getCanonicalPath();
        for (Map.Entry<Object, List<String>> active : games.entrySet()) {
            if (active.getKey() == pausedOwner) continue;
            for (String gamePath : active.getValue()) {
                if (overlaps(path, gamePath)) throw new BusyException();
            }
        }
        if (!transfer.tryLock()) throw new BusyException();
        return new Lease();
    }

    static synchronized boolean beginGame(Object owner, File... directories) throws IOException {
        if (transfer.isLocked() && !transfer.isHeldByCurrentThread()) return false;
        List<String> paths = new ArrayList<>();
        for (File directory : directories) paths.add(directory.getCanonicalPath());
        games.put(owner, paths);
        return true;
    }

    static synchronized void endGame(Object owner) { games.remove(owner); }

    private static boolean overlaps(String first, String second) {
        return first.equals(second) || first.startsWith(second + File.separator)
                || second.startsWith(first + File.separator);
    }
}
