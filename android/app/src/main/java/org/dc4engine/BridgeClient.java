package org.dc4engine;

import android.os.Looper;
import android.os.SystemClock;
import android.util.Log;

import org.json.JSONObject;

import java.io.EOFException;
import java.io.InterruptedIOException;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.Proxy;
import java.net.SocketTimeoutException;
import java.net.URL;
import java.nio.charset.StandardCharsets;
import java.security.GeneralSecurityException;
import java.security.MessageDigest;
import java.security.cert.CertificateException;
import java.security.cert.X509Certificate;
import java.util.Arrays;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.ExecutionException;
import java.util.concurrent.Executors;
import java.util.concurrent.Future;
import java.util.concurrent.ScheduledExecutorService;
import java.util.concurrent.ThreadPoolExecutor;
import java.util.concurrent.TimeUnit;
import java.util.concurrent.atomic.AtomicBoolean;
import java.util.concurrent.atomic.AtomicReference;
import javax.net.ssl.HttpsURLConnection;
import javax.net.ssl.SSLContext;
import javax.net.ssl.SSLSocketFactory;
import javax.net.ssl.TrustManager;
import javax.net.ssl.X509TrustManager;

final class BridgeClient {
    private final String base;
    private final String invite;
    private final SSLSocketFactory tls;
    private final ScheduledExecutorService heartbeat = Executors.newSingleThreadScheduledExecutor();
    private final ExecutorService reads = Executors.newSingleThreadExecutor();
    private final ThreadPoolExecutor mediaReads = BridgeMediaBuffer.workers();
    private final Media movie = new Media(), replay = new Media();
    private volatile boolean endingPlayback;
    private final AtomicBoolean closed = new AtomicBoolean();
    private final AtomicBoolean lost = new AtomicBoolean();
    private final AtomicBoolean checkSoon = new AtomicBoolean();
    interface ReadFailure { void failed(Exception cause); }
    private final AtomicReference<ReadFailure> readFailure = new AtomicReference<>();
    private final Runnable onLost;
    final BridgePing ping = new BridgePing();
    private volatile String session;
    private volatile HttpsURLConnection preparing;
    private volatile BridgeProgress.Listener progress;
    private volatile long generation;
    private volatile long revision;
    private volatile long availableRevision;
    private volatile Runnable connectionChanged;
    private long lastReply;
    private volatile int missed;
    private boolean needsReturn;
    private int blockWindow = 1;
    private boolean supportsProgress;
    private volatile int game = -1;
    private boolean mounted;
    private native boolean mount(String root, byte[] manifest, String overlay, int window);
    private native void unmount();

    BridgeClient(BridgeCode code, Runnable onLost) throws GeneralSecurityException {
        SSLContext context = SSLContext.getInstance("TLS");
        context.init(null, new TrustManager[]{new PinnedHost(code.pin)}, null);
        tls = context.getSocketFactory();
        base = "https://" + code.ip + ":32432/v1/";
        invite = code.invite;
        this.onLost = onLost;
    }

    static final class Rejected extends IOException {
        final int status;
        final String path;
        Rejected(int status, String path) { this.status = status; this.path = path; }
    }

    private static final class PinnedHost implements X509TrustManager {
        private final byte[] pin;
        PinnedHost(byte[] pin) { this.pin = pin; }
        @Override public void checkServerTrusted(X509Certificate[] chain, String auth) throws CertificateException {
            if (chain == null || chain.length != 1) throw new CertificateException();
            chain[0].checkValidity();
            try {
                byte[] hash = MessageDigest.getInstance("SHA-256").digest(chain[0].getEncoded());
                if (!MessageDigest.isEqual(pin, Arrays.copyOf(hash, 16))) throw new CertificateException();
            } catch (GeneralSecurityException e) { throw new CertificateException(e); }
        }
        @Override public void checkClientTrusted(X509Certificate[] chain, String auth) throws CertificateException {
            throw new CertificateException();
        }
        @Override public X509Certificate[] getAcceptedIssuers() { return new X509Certificate[0]; }
    }

    private byte[] request(String path, String post, int limit) throws IOException {
        return request(path, post, limit, 3000, 5000);
    }

    private byte[] request(String path, String post, int limit, int connectMs, int readMs) throws IOException {
        if ((closed.get() || lost.get()) && !path.equals("logout")) throw new IOException();
        HttpsURLConnection conn = (HttpsURLConnection) new URL(base + path).openConnection(Proxy.NO_PROXY);
        conn.setSSLSocketFactory(tls);
        conn.setConnectTimeout(connectMs);
        boolean borrowing = path.startsWith("borrow/");
        boolean launching = borrowing || path.startsWith("index/");
        boolean pulse = path.equals("heartbeat");
        BridgeProgress.Listener listener = (pulse || borrowing) ? progress : null;
        if (borrowing && revision > 0) conn.setRequestProperty("X-Arisa32-Revision", Long.toString(revision));
        if (path.startsWith("block/") && limit > BridgeTransfer.BLOCK) {
            int blocks = (limit + BridgeTransfer.BLOCK - 1) / BridgeTransfer.BLOCK;
            conn.setRequestProperty("X-Arisa32-Blocks", Integer.toString(blocks));
        }
        // Returning a large game waits for Windows to close all its file handles.
        int timeout = path.equals("return") ? 30_000 : readMs;
        conn.setReadTimeout(borrowing ? 600_000 : timeout);
        conn.setUseCaches(false);
        conn.setInstanceFollowRedirects(false);
        conn.setRequestProperty("Accept-Encoding", "identity");
        String token = session;
        if (token != null) conn.setRequestProperty("Authorization", "Bearer " + token);
        boolean complete = false;
        try {
            if (launching) preparing = conn;
            if (post != null) {
                byte[] bytes = post.getBytes(StandardCharsets.UTF_8);
                conn.setRequestMethod("POST");
                conn.setRequestProperty("Content-Type", "text/plain");
                conn.setDoOutput(true);
                conn.setFixedLengthStreamingMode(bytes.length);
                try (OutputStream out = conn.getOutputStream()) { out.write(bytes); }
            }
            int status = conn.getResponseCode();
            if (status != 200) throw new Rejected(status, path);
            byte[] result;
            try (InputStream in = conn.getInputStream()) {
                result = BridgeTransfer.read(in, conn.getContentLength(), limit);
            }
            complete = true;
            if (listener != null && listener == progress) {
                BridgeProgress p = BridgeProgress.parse(conn.getHeaderField("X-Arisa32-Progress"));
                if (p != null) listener.onProgress(p);
            }
            if (pulse) availableRevision = conn.getHeaderFieldInt("X-Arisa32-Revision", 0);
            return result;
        } finally {
            if (launching) preparing = null;
            // A fully consumed response can return its authenticated TLS socket to the pool.
            if (!complete || path.equals("logout")) conn.disconnect();
        }
    }

    JSONObject challenge() throws Exception {
        return new JSONObject(new String(request("challenge", invite, 2048), StandardCharsets.UTF_8));
    }
    synchronized JSONObject pair(String proof, Runnable onConnectionChanged) throws Exception {
        JSONObject reply = new JSONObject(new String(request("pair", proof, 32768), StandardCharsets.UTF_8));
        String token = reply.getString("token");
        if (!token.matches("[a-zA-Z0-9_-]{43}")) throw new IOException();
        session = token;
        revision = reply.optLong("revision", 0);
        connectionChanged = onConnectionChanged;
        supportsProgress = reply.optBoolean("fileProgress");
        blockWindow = Math.max(1, Math.min(BridgeTransfer.MAX_BLOCKS, reply.optInt("blockWindow", 1)));
        lastReply = SystemClock.elapsedRealtime();
        heartbeat.scheduleWithFixedDelay(this::checkConnection, 1, 1, TimeUnit.SECONDS);
        return reply;
    }
    boolean needsRefresh() { return revision > 0 && availableRevision > revision; }
    JSONObject library() throws Exception {
        return new JSONObject(new String(request("games", null, 32768), StandardCharsets.UTF_8));
    }
    void accepted(long value) { revision = value; }
    boolean reconnecting() { return missed > 0 && !lost.get(); }
    void checkSoon() { checkSoon.set(true); }

    private void checkConnection() {
        long start = SystemClock.elapsedRealtime();
        if (closed.get() || lost.get()) return;
        movie.clearIfIdle(start);
        replay.clearIfIdle(start);
        if (!checkSoon.getAndSet(false) && progress == null && missed == 0 && !ping.due(start)) return;
        try {
            request("heartbeat", "", 16, 2000, 3000);
            lastReply = SystemClock.elapsedRealtime();
            ping.received(start, lastReply);
            boolean recovered = missed > 0;
            if (recovered) Log.i("Arisa32Bridge", "Heartbeat recovered after " + missed + " missed replies");
            missed = 0;
            if (recovered || needsRefresh()) connectionChanged.run();
        } catch (IOException e) {
            if (closed.get()) return;
            ++missed;
            long gap = SystemClock.elapsedRealtime() - lastReply;
            Log.w("Arisa32Bridge", "Heartbeat " + BridgeTransfer.reason(e) + ", last reply " + gap + " ms ago");
            if (!BridgeTransfer.keepSession(e, gap)) disconnected("heartbeat", e);
            else if (missed == 1) connectionChanged.run();
        }
    }
    byte[] borrow(int index, BridgeProgress.Listener observer, Runnable onLocked) throws IOException {
        long ticket = generation;
        if (needsReturn && !returnGame()) throw new IOException();
        if (ticket != generation || closed.get() || lost.get()) throw new InterruptedIOException();
        game = index;
        // The PC may have acquired the files even if the borrow reply never arrives.
        needsReturn = true;
        long start = SystemClock.elapsedRealtime();
        if (supportsProgress) progress = observer;
        try { request("borrow/" + index, "", 16); }
        finally { progress = null; }
        if (closed.get() || lost.get() || generation != ticket) throw new InterruptedIOException();
        long locked = SystemClock.elapsedRealtime();
        Log.i("Arisa32Bridge", "Game locked in " + (locked - start) + " ms");
        onLocked.run();
        byte[] indexData = readAsset("index/" + index, 8 * 1024 * 1024, ticket, false);
        Log.i("Arisa32Bridge", "Received game index in " + (SystemClock.elapsedRealtime() - locked)
                + " ms, " + indexData.length + " bytes");
        return indexData;
    }
    boolean attach(GameLibrary.Entry entry, byte[] index, ReadFailure failure) {
        if (closed.get() || lost.get() || mounted) return false;
        long start = SystemClock.elapsedRealtime();
        mounted = mount(entry.path, index, entry.overlay(), blockWindow);
        endingPlayback = false;
        if (mounted) readFailure.set(failure);
        if (mounted) Log.i("Arisa32Bridge", "Game assets mounted in " + (SystemClock.elapsedRealtime() - start) + " ms");
        return mounted;
    }
    void detach() {
        generation++;
        readFailure.set(null);
        game = -1;
        endPlayback();
        progress = null;
        if (mounted) unmount();
        mounted = false;
        HttpsURLConnection pending = preparing;
        if (pending != null) reads.execute(pending::disconnect);
    }
    // Only the launch worker may return or borrow. A failed return must not block library refreshes.
    boolean returnGame() {
        if (!needsReturn || closed.get() || lost.get()) return true;
        try {
            request("return", "", 16);
            needsReturn = false;
            Log.i("Arisa32Bridge", "PC game returned, library connected");
            return true;
        } catch (IOException e) {
            if (BridgeTransfer.sessionRejected(e)) { disconnected("return", e); return true; }
            Log.w("Arisa32Bridge", "Game return pending after " + BridgeTransfer.reason(e));
            checkSoon();
            return false;
        }
    }
    private void disconnected(String operation, Exception e) {
        if (closed.get() || !lost.compareAndSet(false, true)) return;
        Log.w("Arisa32Bridge", "Connection ended during " + operation + " (" + BridgeTransfer.reason(e) + ")");
        onLost.run();
    }
    private byte[] readAsset(String path, int limit, long ticket, boolean ui) throws IOException {
        boolean block = path.startsWith("block/");
        long deadline = SystemClock.elapsedRealtime() + (ui ? BridgeTransfer.UI_BUDGET_MS : BridgeTransfer.READ_BUDGET_MS);
        for (int attempt = 0; ; attempt++) {
            if (ticket != generation || lost.get() || closed.get() || Thread.currentThread().isInterrupted())
                throw new InterruptedIOException();
            int remaining = (int) (deadline - SystemClock.elapsedRealtime());
            if (remaining < 2) throw new SocketTimeoutException();
            int connectMs = Math.min(ui ? 600 : 2000, remaining / 2);
            int readMs = Math.min(ui ? 1100 : 4000, remaining - connectMs);
            try {
                byte[] data = request(path, null, limit, connectMs, readMs);
                if (ticket != generation || lost.get() || closed.get()) throw new InterruptedIOException();
                if (block && data.length != limit) throw new EOFException();
                if (attempt > 0) Log.i("Arisa32Bridge", "Asset read recovered on attempt " + (attempt + 1));
                return data;
            } catch (IOException e) {
                int delay = BridgeTransfer.retryDelay(e, attempt, deadline - SystemClock.elapsedRealtime());
                if (delay < 0 || ticket != generation) throw e;
                Log.w("Arisa32Bridge", "Retrying " + (block ? "block" : "index") + " after " + BridgeTransfer.reason(e));
                try { Thread.sleep(delay); }
                catch (InterruptedException stop) {
                    Thread.currentThread().interrupt();
                    throw new InterruptedIOException();
                }
            }
        }
    }
    void endPlayback() {
        endingPlayback = true;
        replay.clear();
        movie.clear();
    }

    private final class Media {
        private BridgeMediaBuffer buffer;
        private int file = -1;
        private long lastRead;

        synchronized void clear() {
            if (buffer != null) buffer.stop();
            buffer = null;
            file = -1;
        }

        synchronized void clearIfIdle(long now) {
            if (buffer != null && now - lastRead > 2L * BridgeTransfer.READ_BUDGET_MS) clear();
        }

        synchronized BridgeMediaBuffer open(int id, int selected, long length, long ticket) throws IOException {
            if (closed.get() || lost.get() || endingPlayback || generation != ticket) throw new InterruptedIOException();
            lastRead = SystemClock.elapsedRealtime();
            if (file == id) return buffer;
            clear();
            String prefix = "block/" + selected + "/" + id + "/";
            buffer = new BridgeMediaBuffer(mediaReads, (block, size) -> {
                try { return readAsset(prefix + block, size, ticket, false); }
                catch (IOException e) {
                    if (ticket == generation && BridgeTransfer.sessionRejected(e)) disconnected("media", e);
                    throw e;
                }
            }, length, blockWindow);
            file = id;
            return buffer;
        }
    }

    // Called by the native asset stream. Only complete blocks enter the cache.
    private byte[] readBlock(int id, long block, int size, long streamBytes, boolean musicReplay) {
        long ticket = generation;
        int selected = game;
        ReadFailure failed = readFailure.get();
        if (selected < 0 || failed == null || closed.get() || lost.get() || size < 1 || size > blockWindow * BridgeTransfer.BLOCK) return null;
        String path = "block/" + selected + "/" + id + "/" + block;
        Future<byte[]> pending = null;
        try {
            boolean ui = Looper.myLooper() == Looper.getMainLooper();
            if (streamBytes > 0) {
                BridgeMediaBuffer buffer = (musicReplay ? replay : movie).open(id, selected, streamBytes, ticket);
                byte[] bytes = buffer.read(block, size, ui ? BridgeTransfer.UI_BUDGET_MS : BridgeTransfer.READ_BUDGET_MS);
                return ticket == generation && !lost.get() && !closed.get() ? bytes : null;
            }
            if (!ui) return readAsset(path, size, ticket, false);
            pending = reads.submit(() -> readAsset(path, size, ticket, true));
            return pending.get(BridgeTransfer.UI_BUDGET_MS, TimeUnit.MILLISECONDS);
        } catch (Exception e) {
            if (pending != null) pending.cancel(true);
            if (e instanceof InterruptedException) Thread.currentThread().interrupt();
            Exception cause = e instanceof ExecutionException && e.getCause() instanceof Exception inner ? inner : e;
            if (ticket != generation || endingPlayback || Thread.currentThread().isInterrupted()) return null;
            if (BridgeTransfer.sessionRejected(cause)) disconnected("block", cause);
            else if (musicReplay) checkSoon();
            else if (readFailure.compareAndSet(failed, null)) {
                checkSoon();
                failed.failed(cause);
            }
            return null;
        }
    }
    void close() {
        if (!closed.compareAndSet(false, true)) return;
        heartbeat.shutdownNow();
        detach();
        mediaReads.shutdownNow();
        reads.execute(this::logout);
        reads.shutdown();
    }
    private synchronized void logout() {
        if (session == null) return;
        try { request("logout", "", 16); } catch (IOException ignored) { }
        session = null;
    }
}
