package org.dc4engine;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertNotNull;
import static org.junit.Assert.assertTrue;
import static org.junit.Assert.fail;

import android.app.AlertDialog;
import java.io.BufferedReader;
import java.io.IOException;
import java.io.InputStreamReader;
import java.io.OutputStream;
import java.lang.reflect.Field;
import java.lang.reflect.Method;
import java.lang.reflect.Modifier;
import java.net.InetAddress;
import java.net.ServerSocket;
import java.net.Socket;
import java.nio.charset.StandardCharsets;
import org.junit.Test;

public final class AppUpdateControllerTest {
    private static final class HttpFixture implements AutoCloseable {
        private final ServerSocket server;
        private final Thread worker;
        private volatile Throwable failure;
        volatile String accept;
        volatile String agent;
        volatile String method;

        HttpFixture(int status, String body) throws IOException {
            server = new ServerSocket(0, 1, InetAddress.getByName("127.0.0.1"));
            server.setSoTimeout(5000);
            worker = new Thread(() -> {
                try (Socket socket = server.accept()) {
                    socket.setSoTimeout(5000);
                    BufferedReader reader = new BufferedReader(new InputStreamReader(
                            socket.getInputStream(), StandardCharsets.US_ASCII));
                    method = reader.readLine().split(" ")[0];
                    String line;
                    while ((line = reader.readLine()) != null && !line.isEmpty()) {
                        int separator = line.indexOf(':');
                        if (separator < 0) continue;
                        String name = line.substring(0, separator);
                        String value = line.substring(separator + 1).trim();
                        if (name.equalsIgnoreCase("Accept")) accept = value;
                        if (name.equalsIgnoreCase("User-Agent")) agent = value;
                    }
                    byte[] bytes = body.getBytes(StandardCharsets.UTF_8);
                    String headers = "HTTP/1.1 " + status + " Test\r\nContent-Length: " + bytes.length
                            + "\r\nConnection: close\r\n\r\n";
                    OutputStream out = socket.getOutputStream();
                    out.write(headers.getBytes(StandardCharsets.US_ASCII));
                    out.write(bytes);
                    out.flush();
                } catch (Throwable error) {
                    failure = error;
                }
            }, "AppUpdateControllerTest-HTTP");
            worker.setDaemon(true);
            worker.start();
        }

        String address() { return "http://127.0.0.1:" + server.getLocalPort() + "/notes"; }

        @Override public void close() throws Exception {
            try {
                worker.join(6000);
            } finally {
                server.close();
            }
            assertFalse("Loopback HTTP worker finished", worker.isAlive());
            if (failure != null) throw new AssertionError("Loopback HTTP fixture failed", failure);
        }
    }

    @Test
    public void constructionAndEmptyDisposalDoNotAccessAndroidOrHost() {
        AppUpdateController controller = new AppUpdateController(null, null, null);
        assertNotNull(controller);
        controller.dispose();
        controller.dispose();
    }

    @Test
    public void nullVersionsDoNotOfferAnUpdate() {
        assertFalse(AppUpdateController.isVersionNewer(null, "0.9.0"));
        assertFalse(AppUpdateController.isVersionNewer("0.9.1", null));
        assertFalse(AppUpdateController.isVersionNewer(null, null));
    }

    @Test
    public void comparesNumericComponentsInOrder() {
        assertTrue(AppUpdateController.isVersionNewer("1.0.0", "0.99.99"));
        assertTrue(AppUpdateController.isVersionNewer("0.10.0", "0.9.99"));
        assertTrue(AppUpdateController.isVersionNewer("0.9.10", "0.9.9"));
        assertFalse(AppUpdateController.isVersionNewer("0.9.9", "0.9.10"));
        assertFalse(AppUpdateController.isVersionNewer("0.8.99", "0.9.0"));
    }

    @Test
    public void trimsPrefixesAndIgnoresReleaseSuffixes() {
        assertTrue(AppUpdateController.isVersionNewer(" V0.9.1-preview ", " v0.9.0 "));
        assertFalse(AppUpdateController.isVersionNewer("v0.9.0", "V0.9.0-preview"));
        assertFalse(AppUpdateController.isVersionNewer("v0.9.0-beta", "0.9.0-alpha"));
    }

    @Test
    public void missingComponentsRemainZero() {
        assertFalse(AppUpdateController.isVersionNewer("1", "1.0.0"));
        assertFalse(AppUpdateController.isVersionNewer("1.0.0", "1"));
        assertTrue(AppUpdateController.isVersionNewer("1.0.1", "1"));
        assertFalse(AppUpdateController.isVersionNewer("", "0"));
        assertFalse(AppUpdateController.isVersionNewer("", ""));
    }

    @Test
    public void retainsDigitFilteringAndOverflowFallback() {
        assertTrue(AppUpdateController.isVersionNewer("release1.2x", "1.1"));
        assertFalse(AppUpdateController.isVersionNewer("garbage", "0"));
        assertFalse(AppUpdateController.isVersionNewer("999999999999999999999", "1"));
        assertTrue(AppUpdateController.isVersionNewer("1", "999999999999999999999"));
    }

    @Test
    public void activeCheckReturnsBeforeReadingHostOrStartingWork() throws Exception {
        AppUpdateController controller = new AppUpdateController(null, null, null);
        Field checking = AppUpdateController.class.getDeclaredField("checkingUpdate");
        checking.setAccessible(true);
        checking.setBoolean(controller, true);
        controller.checkForUpdates(true);
        controller.checkForUpdates(false);
        assertTrue(checking.getBoolean(controller));
    }

    @Test
    public void automaticCheckKeepsTheSessionFlagAcrossControllers() throws Exception {
        Field checked = AppUpdateController.class.getDeclaredField("updateCheckedThisSession");
        assertTrue(Modifier.isStatic(checked.getModifiers()));
        checked.setAccessible(true);
        boolean before = checked.getBoolean(null);
        try {
            checked.setBoolean(null, true);
            new AppUpdateController(null, null, null).checkForUpdates(false);
            new AppUpdateController(null, null, null).checkForUpdates(false);
            assertTrue(checked.getBoolean(null));
        } finally {
            checked.setBoolean(null, before);
        }
    }

    @Test
    public void activityFacadesKeepTheirSignaturesWithoutLoadingNativeLibraries() throws Exception {
        Class<?> activity = Class.forName("org.dc4engine.Arisa32Activity", false, getClass().getClassLoader());
        Method version = activity.getDeclaredMethod("isVersionNewer", String.class, String.class);
        assertTrue(Modifier.isStatic(version.getModifiers()));
        assertEquals(boolean.class, version.getReturnType());
        Method read = activity.getDeclaredMethod("readUpdateText", String.class, String.class);
        assertTrue(Modifier.isStatic(read.getModifiers()));
        assertTrue(Modifier.isPrivate(read.getModifiers()));
        assertEquals(String.class, read.getReturnType());
        Method dialog = activity.getDeclaredMethod("showUpdateDialog", String.class, String.class,
                String.class, AppUpdate.Asset.class, String.class);
        assertFalse(Modifier.isStatic(dialog.getModifiers()));
        assertTrue(Modifier.isPrivate(dialog.getModifiers()));
        assertEquals(AlertDialog.class, dialog.getReturnType());
    }

    @Test
    public void notificationActionKeepsItsExistingIdentity() {
        assertEquals("org.dc4engine.CHECK_UPDATE", AppUpdateController.ACTION_UPDATE);
    }

    @Test
    public void readsUtf8AndKeepsRequestHeadersAndLineNormalization() throws Exception {
        try (HttpFixture server = new HttpFixture(200, "Pembaruan 日本語\r\nbaris kedua")) {
            assertEquals("Pembaruan 日本語\nbaris kedua\n", AppUpdateController.readUpdateText(server.address(), "text/plain"));
            assertEquals("text/plain", server.accept);
            assertEquals("Arisa32-App/" + BuildConfig.VERSION_NAME, server.agent);
            assertEquals("GET", server.method);
        }
    }

    @Test
    public void emptyHttpBodyRemainsEmpty() throws Exception {
        try (HttpFixture server = new HttpFixture(200, "")) {
            assertEquals("", AppUpdateController.readUpdateText(server.address(), "application/json"));
        }
    }

    @Test
    public void nonOkResponseKeepsTheHttpException() throws Exception {
        try (HttpFixture server = new HttpFixture(503, "")) {
            try {
                AppUpdateController.readUpdateText(server.address(), "text/plain");
                fail("Expected HTTP 503");
            } catch (IOException expected) {
                assertEquals("HTTP 503", expected.getMessage());
            }
        }
    }
}
