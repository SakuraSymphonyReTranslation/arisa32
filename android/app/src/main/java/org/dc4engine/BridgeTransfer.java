package org.dc4engine;

import java.io.ByteArrayOutputStream;
import java.io.EOFException;
import java.io.IOException;
import java.io.InputStream;
import java.io.InterruptedIOException;
import java.net.HttpRetryException;
import java.net.ProtocolException;
import java.net.SocketTimeoutException;
import java.security.cert.CertificateException;
import javax.net.ssl.SSLHandshakeException;
import javax.net.ssl.SSLPeerUnverifiedException;

final class BridgeTransfer {
    static final int BLOCK = 256 * 1024;
    static final int MAX_BLOCKS = 4;
    static final int UI_BUDGET_MS = 3600;
    static final int READ_BUDGET_MS = 12000;
    // The PC expires the lease after 30 seconds without an authenticated heartbeat.
    private static final int HEARTBEAT_GRACE_MS = 30000;

    static boolean sessionRejected(Exception e) {
        if (e instanceof BridgeClient.Rejected r) return r.status == 401 || r.status == 403;
        if (e instanceof HttpRetryException r) return r.responseCode() == 401 || r.responseCode() == 403;
        for (Throwable cause = e; cause != null; cause = cause.getCause()) {
            if (cause instanceof SSLPeerUnverifiedException || cause instanceof SSLHandshakeException
                    || cause instanceof CertificateException) return true;
        }
        return false;
    }

    static boolean transientFailure(IOException e) {
        if (e instanceof BridgeClient.Rejected rejected) {
            return switch (rejected.status) {
                case 408, 429, 500, 502, 503, 504 -> true;
                default -> false;
            };
        }
        if (sessionRejected(e) || e instanceof ProtocolException) return false;
        return !(e instanceof InterruptedIOException) || e instanceof SocketTimeoutException;
    }

    static boolean keepSession(IOException e, long sinceReply) {
        return sinceReply < HEARTBEAT_GRACE_MS && transientFailure(e);
    }

    static int retryDelay(IOException e, int attempt, long remaining) {
        if (attempt >= 2 || !transientFailure(e)) return -1;
        int delay = attempt == 0 ? 140 : 400;
        return remaining > delay + 250 ? delay : -1;
    }

    static String reason(Exception e) {
        return e instanceof BridgeClient.Rejected r ? "HTTP " + r.status : e.getClass().getSimpleName();
    }

    static byte[] read(InputStream in, int length, int limit) throws IOException {
        if (length > limit) throw new ProtocolException();
        if (length >= 0) {
            byte[] data = new byte[length];
            int at = 0;
            while (at < length) {
                int n = in.read(data, at, length - at);
                if (n < 0) throw new EOFException();
                at += n;
            }
            if (in.read() != -1) throw new ProtocolException();
            return data;
        }
        byte[] buffer = new byte[Math.min(16384, limit)];
        ByteArrayOutputStream out = new ByteArrayOutputStream();
        int n;
        while ((n = in.read(buffer)) != -1) {
            if (out.size() + n > limit) throw new ProtocolException();
            out.write(buffer, 0, n);
        }
        return out.toByteArray();
    }
}
