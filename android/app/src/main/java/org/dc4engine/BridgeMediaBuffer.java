package org.dc4engine;

import java.io.EOFException;
import java.io.IOException;
import java.io.InterruptedIOException;
import java.util.Arrays;
import java.util.LinkedHashMap;
import java.util.concurrent.ArrayBlockingQueue;
import java.util.concurrent.CancellationException;
import java.util.concurrent.ExecutionException;
import java.util.concurrent.FutureTask;
import java.util.concurrent.ThreadPoolExecutor;
import java.util.concurrent.TimeUnit;
import java.util.concurrent.TimeoutException;

/** Up to four compressed chunks, including the one being decoded. No files are written. */
final class BridgeMediaBuffer {
    interface Source { byte[] fetch(long block, int size) throws IOException; }

    private static final int CHUNKS = 4;
    private final ThreadPoolExecutor workers;
    private final Source source;
    private final long length;
    private final int chunk;
    private final LinkedHashMap<Long, FutureTask<byte[]>> queue = new LinkedHashMap<>(CHUNKS, 1, true);
    private boolean stopped;

    static ThreadPoolExecutor workers() {
        // One slot on the PC remains available to UI, voice and script reads.
        ThreadPoolExecutor pool = new ThreadPoolExecutor(2, 2, 15, TimeUnit.SECONDS,
                new ArrayBlockingQueue<>(CHUNKS * 2));
        pool.allowCoreThreadTimeOut(true);
        return pool;
    }

    BridgeMediaBuffer(ThreadPoolExecutor workers, Source source, long length, int window) {
        if (length <= 0 || window < 1 || window > BridgeTransfer.MAX_BLOCKS) throw new IllegalArgumentException();
        this.workers = workers;
        this.source = source;
        this.length = length;
        chunk = window * BridgeTransfer.BLOCK;
    }

    private void discard(FutureTask<byte[]> task) {
        task.cancel(true);
        workers.remove(task);
    }

    private FutureTask<byte[]> schedule(long offset, long base) {
        FutureTask<byte[]> data = queue.get(offset);
        if (data != null) return data;
        if (queue.size() == CHUNKS) {
            for (long old : queue.keySet()) {
                if (old >= base && old < base + (long) chunk * CHUNKS) continue;
                discard(queue.remove(old));
                break;
            }
        }
        int bytes = (int) Math.min(chunk, length - offset);
        FutureTask<byte[]> next = new FutureTask<>(() -> {
            byte[] payload = source.fetch(offset / BridgeTransfer.BLOCK, bytes);
            if (payload == null || payload.length != bytes) throw new EOFException();
            return payload;
        });
        workers.execute(next);
        queue.put(offset, next);
        return next;
    }

    // FFmpeg can jump to the end to probe duration, then immediately return to the opening.
    byte[] read(long block, int size, int timeoutMs) throws IOException, InterruptedException, TimeoutException {
        if (block < 0 || block > (length - 1) / BridgeTransfer.BLOCK) throw new EOFException();
        long offset = block * BridgeTransfer.BLOCK;
        if (size != Math.min(BridgeTransfer.BLOCK, length - offset)) throw new EOFException();
        long base = offset - offset % chunk;
        FutureTask<byte[]> current;
        boolean cached;
        synchronized (this) {
            if (stopped) throw new InterruptedIOException();
            cached = queue.containsKey(base);
            current = schedule(base, base);
            for (long ahead = base + chunk; ahead < length && ahead < base + (long) chunk * CHUNKS; ahead += chunk)
                schedule(ahead, base);
            queue.get(base);
        }
        long deadline = System.nanoTime() + TimeUnit.MILLISECONDS.toNanos(timeoutMs);
        for (;;) {
            try {
                byte[] bytes = current.get(deadline - System.nanoTime(), TimeUnit.NANOSECONDS);
                int start = (int) (offset - base);
                return size == bytes.length ? bytes : Arrays.copyOfRange(bytes, start, start + size);
            } catch (CancellationException e) {
                throw new InterruptedIOException();
            } catch (ExecutionException e) {
                IOException error = e.getCause() instanceof IOException io ? io : new IOException(e.getCause());
                synchronized (this) {
                    if (stopped || !queue.remove(base, current)) throw new InterruptedIOException();
                    if (!cached || !BridgeTransfer.transientFailure(error) || System.nanoTime() >= deadline) throw error;
                    // A speculative fetch may have failed long before playback reached it.
                    current = schedule(base, base);
                    cached = false;
                }
            }
        }
    }

    synchronized void stop() {
        stopped = true;
        for (FutureTask<byte[]> f : queue.values()) discard(f);
        queue.clear();
    }
}
