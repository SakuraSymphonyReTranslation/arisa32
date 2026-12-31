package org.dc4engine;

import java.io.File;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import org.junit.Rule;
import org.junit.Test;
import org.junit.rules.TemporaryFolder;

import static org.junit.Assert.*;

public final class SaveFileAccessTest {
    @Rule public final TemporaryFolder files = new TemporaryFolder();

    @Test public void activeGameProtectsItsExternalAndPrivateSaveDirectories() throws Exception {
        Object owner = new Object();
        File external = files.newFolder("external"), internal = files.newFolder("internal");
        assertTrue(SaveFileAccess.beginGame(owner, external, internal));
        try {
            for (File directory : new File[]{external, internal, new File(external, "shared"), files.getRoot()}) {
                assertThrows(SaveFileAccess.BusyException.class, () -> SaveFileAccess.acquire(directory));
            }
            try (SaveFileAccess.Lease ignored = SaveFileAccess.acquire(new File(files.getRoot(), "external-other"))) { }
        } finally { SaveFileAccess.endGame(owner); }
        try (SaveFileAccess.Lease ignored = SaveFileAccess.acquire(external)) { }
    }

    @Test public void pausedOwnerCanTransferItsSavesWithoutUnregisteringTheGame() throws Exception {
        Object owner = new Object();
        File directory = files.newFolder();
        assertTrue(SaveFileAccess.beginGame(owner, directory));
        try {
            try (SaveFileAccess.Lease ignored = SaveFileAccess.acquireForPausedGame(directory, owner)) {
                assertTrue(SaveFileAccess.beginGame(owner, directory));
            }
            assertThrows(SaveFileAccess.BusyException.class, () -> SaveFileAccess.acquire(directory));
            assertThrows(SaveFileAccess.BusyException.class,
                    () -> SaveFileAccess.acquireForPausedGame(directory, new Object()));
        } finally { SaveFileAccess.endGame(owner); }
    }

    @Test public void nestedLeaseKeepsOtherTransfersAndLaunchesBlockedUntilOuterClose() throws Exception {
        ExecutorService worker = Executors.newSingleThreadExecutor();
        Object owner = new Object();
        File directory = files.newFolder();
        try {
            try (SaveFileAccess.Lease outer = SaveFileAccess.acquire(directory)) {
                SaveFileAccess.Lease inner = SaveFileAccess.acquire(new File(directory, "child"));
                inner.close();
                inner.close();
                worker.submit(() -> {
                    assertThrows(SaveFileAccess.BusyException.class, () -> SaveFileAccess.acquire(directory));
                    try { assertFalse(SaveFileAccess.beginGame(owner, directory)); }
                    catch (Exception error) { throw new AssertionError(error); }
                }).get();
            }
            assertTrue(SaveFileAccess.beginGame(owner, directory));
        } finally {
            SaveFileAccess.endGame(owner);
            worker.shutdownNow();
        }
    }

    @Test public void pausedOwnerCannotBypassAnotherActiveGame() throws Exception {
        Object first = new Object(), second = new Object();
        File directory = files.newFolder();
        assertTrue(SaveFileAccess.beginGame(first, directory));
        assertTrue(SaveFileAccess.beginGame(second, directory));
        try {
            assertThrows(SaveFileAccess.BusyException.class,
                    () -> SaveFileAccess.acquireForPausedGame(directory, first));
        } finally {
            SaveFileAccess.endGame(first);
            SaveFileAccess.endGame(second);
        }
    }
}
