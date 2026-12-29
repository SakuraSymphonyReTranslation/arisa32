package org.dc4engine;

import org.junit.Test;
import java.io.ByteArrayInputStream;
import java.io.EOFException;
import java.io.IOException;
import java.io.InterruptedIOException;
import java.net.HttpRetryException;
import java.net.ProtocolException;
import java.net.SocketException;
import java.net.SocketTimeoutException;
import javax.net.ssl.SSLHandshakeException;
import javax.net.ssl.SSLException;
import javax.net.ssl.SSLPeerUnverifiedException;

import static org.junit.Assert.*;

public class BridgeTransferTest {
    @Test public void onlyCompleteBoundedBodiesAreAccepted() throws Exception {
        byte[] buf = new byte[BridgeTransfer.BLOCK * BridgeTransfer.MAX_BLOCKS];
        buf[buf.length - 1] = 77;
        for (int length : new int[]{-1, buf.length}) {
            assertArrayEquals(buf, BridgeTransfer.read(new ByteArrayInputStream(buf), length, buf.length));
            assertThrows(ProtocolException.class,
                    () -> BridgeTransfer.read(new ByteArrayInputStream(buf), length, buf.length - 1));
        }
        assertThrows(EOFException.class, () -> BridgeTransfer.read(new ByteArrayInputStream(buf, 0, 64), 99, 128));
        assertThrows(ProtocolException.class, () -> BridgeTransfer.read(new ByteArrayInputStream(buf), 100, 128));
    }

    @Test public void temporaryInterruptionsHaveABoundedRetryBudget() {
        for (IOException error : new IOException[]{new SocketTimeoutException(), new SocketException(), new EOFException(),
                new SSLException("connection closed"),
                new BridgeClient.Rejected(429, "block"), new BridgeClient.Rejected(503, "heartbeat")}) {
            assertTrue(BridgeTransfer.keepSession(error, 5000));
            assertTrue(BridgeTransfer.keepSession(error, 18000));
            assertTrue(BridgeTransfer.keepSession(error, 29999));
            assertFalse(BridgeTransfer.keepSession(error, 30000));
            assertEquals(140, BridgeTransfer.retryDelay(error, 0, 8000));
            assertEquals(400, BridgeTransfer.retryDelay(error, 1, 8000));
            assertEquals(-1, BridgeTransfer.retryDelay(error, 2, 8000));
            assertEquals(-1, BridgeTransfer.retryDelay(error, 0, 150));
        }
    }

    @Test public void authenticationAndCertificateFailuresEndPairingButAssetErrorsDoNot() {
        for (IOException error : new IOException[]{new BridgeClient.Rejected(401, "heartbeat"),
                new BridgeClient.Rejected(403, "block"), new HttpRetryException("", 401),
                new HttpRetryException("", 403), new SSLHandshakeException(""),
                new SSLPeerUnverifiedException(""), new IOException(new java.security.cert.CertificateException())}) {
            assertTrue(BridgeTransfer.sessionRejected(error));
            assertFalse(BridgeTransfer.keepSession(error, 0));
        }
        for (int status : new int[]{404, 409, 412, 423, 503}) {
            assertFalse(BridgeTransfer.sessionRejected(new BridgeClient.Rejected(status, "block")));
        }
        assertFalse(BridgeTransfer.sessionRejected(new SocketTimeoutException()));
    }

    @Test public void staleLeaseBadCredentialsAndInvalidDataFailImmediately() {
        for (IOException error : new IOException[]{new ProtocolException(), new SSLHandshakeException("private"),
                new InterruptedIOException(), new BridgeClient.Rejected(401, "heartbeat"),
                new BridgeClient.Rejected(403, "heartbeat"), new BridgeClient.Rejected(404, "block"),
                new BridgeClient.Rejected(409, "block"), new BridgeClient.Rejected(412, "borrow")}) {
            assertFalse(BridgeTransfer.keepSession(error, 1));
            assertEquals(-1, BridgeTransfer.retryDelay(error, 0, 20000));
            assertFalse(BridgeTransfer.reason(error).contains("private"));
        }
    }

    @Test public void progressIsMonotonicAndCountsAreReal() {
        BridgeProgress initial = BridgeProgress.parse("scan 0 1");
        BridgeProgress counting = BridgeProgress.parse("scan 8888 20");
        BridgeProgress partial = BridgeProgress.parse("check 8192 25800 57 112");
        BridgeProgress done = BridgeProgress.parse("check 25800 25800 112 112");
        assertTrue(initial.counting && counting.follows(initial));
        assertFalse(initial.follows(counting));
        assertTrue(partial.follows(counting) && !partial.counting);
        assertEquals(8192 + 57, partial.checkedFiles + partial.checkedFolders);
        assertEquals(25912, partial.files + partial.folders);
        assertFalse(counting.follows(partial));
        assertTrue(done.follows(partial));
        assertFalse(partial.follows(done));
        assertFalse(BridgeProgress.parse("check 25800 25801 112 112").follows(partial));
        for (String value : new String[]{null, "", "scan 3 0", "check 5 4 2 3", "check 3 8 5 4", "check 0 0 0 0",
                "scan 999999999999 1", "check 0 1 -1 1", "check 1 2 3", "other 1 2", "scan 100001 1"}) {
            assertNull(BridgeProgress.parse(value));
        }
    }
}
