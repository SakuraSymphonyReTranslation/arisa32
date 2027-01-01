package org.dc4engine;

import java.io.EOFException;
import java.io.InterruptedIOException;
import java.net.SocketTimeoutException;
import java.util.Arrays;
import java.util.concurrent.CountDownLatch;
import java.util.concurrent.ThreadPoolExecutor;
import java.util.concurrent.TimeUnit;
import java.util.concurrent.atomic.AtomicInteger;
import java.util.concurrent.atomic.AtomicIntegerArray;
import org.junit.After;
import org.junit.Test;

import static org.junit.Assert.*;

public class BridgeMediaBufferTest {
    private static final int BLOCK = BridgeTransfer.BLOCK;
    private final ThreadPoolExecutor pool = BridgeMediaBuffer.workers();

    @After public void finish() { pool.shutdownNow(); }

    @Test public void prefetchIsBoundedAndDoesNotDropOpeningOnEndProbe() throws Exception {
        AtomicIntegerArray requests = new AtomicIntegerArray(33);
        CountDownLatch firstWindow = new CountDownLatch(4);
        BridgeMediaBuffer buffer = new BridgeMediaBuffer(pool, (block, bytes) -> {
            requests.incrementAndGet((int) block);
            byte[] result = new byte[bytes];
            for (int i = 0; i < bytes; i += BLOCK)
                Arrays.fill(result, i, Math.min(i + BLOCK, bytes), (byte) (block + i / BLOCK));
            firstWindow.countDown();
            return result;
        }, 32L * BLOCK + 7, 4);
        assertEquals(2, buffer.read(2, BLOCK, 3000)[BLOCK - 1]);
        assertTrue(firstWindow.await(3, TimeUnit.SECONDS));
        assertEquals(2, pool.getMaximumPoolSize());
        for (int block = 0; block < requests.length(); ++block)
            assertEquals("initial prefetch block " + block,
                    block < 16 && block % 4 == 0 ? 1 : 0, requests.get(block));
        assertEquals(32, buffer.read(32, 7, 3000)[6]);
        assertEquals(0, buffer.read(0, BLOCK, 3000)[0]);
        assertEquals(1, requests.get(0));
        assertEquals(15, buffer.read(15, BLOCK, 3000)[0]);
        assertThrows(EOFException.class, () -> buffer.read(32, 8, 100));
        assertThrows(EOFException.class, () -> buffer.read(33, 1, 100));
        assertThrows(EOFException.class, () -> buffer.read(-1, BLOCK, 100));
        buffer.stop();
        assertThrows(InterruptedIOException.class, () -> buffer.read(0, BLOCK, 100));
        assertTrue(pool.getQueue().isEmpty());
    }

    @Test public void legacyWindowAndSpeculativeNetworkFailure() throws Exception {
        AtomicInteger tries = new AtomicInteger();
        CountDownLatch failure = new CountDownLatch(1);
        BridgeMediaBuffer buffer = new BridgeMediaBuffer(pool, (block, size) -> {
            if (size != BLOCK) throw new EOFException();
            if (block == 1 && tries.getAndIncrement() == 0) {
                failure.countDown();
                throw new SocketTimeoutException();
            }
            return new byte[size];
        }, 3L * BLOCK, 1);
        assertEquals(BLOCK, buffer.read(0, BLOCK, 3000).length);
        assertTrue(failure.await(3, TimeUnit.SECONDS));
        assertEquals(BLOCK, buffer.read(1, BLOCK, 3000).length);
        assertEquals(2, tries.get());
    }

    @Test public void shortPayloadAndRejectedPrefetchCannotEnterCache() throws Exception {
        AtomicInteger tries = new AtomicInteger();
        BridgeMediaBuffer buffer = new BridgeMediaBuffer(pool, (block, size) -> {
            if (block == 0) return new byte[size - 1];
            tries.incrementAndGet();
            throw new BridgeClient.Rejected(403, "block");
        }, 2L * BLOCK, 1);
        assertThrows(EOFException.class, () -> buffer.read(0, BLOCK, 3000));
        assertThrows(BridgeClient.Rejected.class, () -> buffer.read(1, BLOCK, 3000));
        assertEquals(1, tries.get());
    }

    @Test public void cancellationWakesBlockedDecoderAndDropsQueuedReads() throws Exception {
        CountDownLatch active = new CountDownLatch(2), gate = new CountDownLatch(1);
        BridgeMediaBuffer buffer = new BridgeMediaBuffer(pool, (block, size) -> {
            active.countDown();
            try { gate.await(4, TimeUnit.SECONDS); }
            catch (InterruptedException ignored) { throw new InterruptedIOException(); }
            return new byte[size];
        }, 30L * BLOCK, 1);
        java.util.concurrent.FutureTask<byte[]> read = new java.util.concurrent.FutureTask<>(() -> buffer.read(0, BLOCK, 5000));
        new Thread(read).start();
        try {
            assertTrue(active.await(3, TimeUnit.SECONDS));
            buffer.stop();
            Exception failure = assertThrows(java.util.concurrent.ExecutionException.class, () -> read.get(1, TimeUnit.SECONDS));
            assertTrue(failure.getCause() instanceof InterruptedIOException);
            assertTrue(pool.getQueue().isEmpty());
        } finally { gate.countDown(); }
    }
}
