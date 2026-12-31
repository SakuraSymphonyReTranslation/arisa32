package org.dc4engine;

import android.content.SharedPreferences;
import java.io.File;
import java.io.IOException;
import java.nio.file.Files;
import java.util.*;
import org.dc4engine.profile.GameProfileRegistry;
import org.junit.Before;
import org.junit.Rule;
import org.junit.Test;
import org.junit.rules.TemporaryFolder;

import static org.junit.Assert.*;

public final class CloudSyncManagerTest {
    @Rule public final TemporaryFolder files = new TemporaryFolder();
    private final MemoryPreferences prefs = new MemoryPreferences();
    private final FakeStorage storage = new FakeStorage();
    private CloudSyncManager manager;
    private File appFiles;
    private boolean online = true;

    @Before public void prepare() throws Exception {
        appFiles = files.newFolder("app");
        manager = new CloudSyncManager(appFiles, prefs, storage, () -> online);
        manager.setEnabled(true);
    }

    private CloudSaveTarget target(boolean remote) throws IOException {
        return new CloudSaveTarget((remote ? "bridge-" : "") + UUID.randomUUID(),
                files.newFolder(), "dcas", GameProfileRegistry.getProfileById("dcas"), "jp");
    }

    private File slot(CloudSaveTarget target) { return target.profile.saveTarget(target.savesDir, 0); }
    private void write(CloudSaveTarget target, int value) throws IOException {
        Files.write(slot(target).toPath(), new byte[]{(byte) value});
    }
    private int read(CloudSaveTarget target) throws IOException { return Files.readAllBytes(slot(target).toPath())[0]; }
    private CloudSyncManager.PendingTarget queued(CloudSaveTarget target) {
        return new CloudSyncManager.PendingTarget(target.gameId, target.titleId, target.profileId(),
                target.language, target.savesDir.getAbsolutePath());
    }
    private CloudSyncManager.OriginConfirmationRequired request(CloudSaveTarget target) {
        return assertThrows(CloudSyncManager.OriginConfirmationRequired.class,
                () -> manager.downloadForce(target, null, false, null));
    }

    @Test public void remoteUploadRecordsOriginInMetadataAndEncryptedManifest() throws Exception {
        CloudSaveTarget remote = target(true);
        write(remote, 7);
        assertEquals(CloudSyncManager.Outcome.UPLOADED, manager.uploadForce(remote, null).outcome);
        assertEquals(CloudSaveTarget.REMOTE_PLAY, storage.remote.prop("origin"));
        CloudSavePackager.UnpackedArchive archive = CloudSavePackager.unpackEncrypted(storage.bytes, null);
        assertEquals(CloudSaveTarget.REMOTE_PLAY, archive.snapshot.origin);
        assertEquals(1, archive.payloads.size());
        assertTrue(manager.lastSyncTime(remote) > 0);
    }

    @Test public void bothCollectionDirectionsRequireApprovalAndPreserveOtherSlots() throws Exception {
        for (boolean fromRemote : new boolean[]{true, false}) {
            CloudSaveTarget source = target(fromRemote), destination = target(!fromRemote);
            write(source, 7);
            write(destination, 3);
            File otherSlot = destination.profile.saveTarget(destination.savesDir, 4);
            Files.write(otherSlot.toPath(), new byte[]{9});
            manager.uploadForce(source, null);
            int before = storage.downloads;
            CloudSyncManager.OriginConfirmationRequired confirmation = request(destination);
            assertEquals(before, storage.downloads);
            assertEquals(3, read(destination));
            assertEquals(source.origin, confirmation.backup.origin);
            assertEquals(CloudSyncManager.Outcome.DOWNLOADED, manager.downloadForce(
                    destination, null, false, confirmation.approval).outcome);
            assertEquals(7, read(destination));
            assertArrayEquals(new byte[]{9}, Files.readAllBytes(otherSlot.toPath()));
            File backup = new File(appFiles, "cloud_backups/" + CloudSyncManager.backupKey(destination) + "-pre-sync-backup.zip");
            assertTrue(backup.isFile());
        }
    }

    @Test public void sameCollectionRestoresWithoutAnOriginPrompt() throws Exception {
        CloudSaveTarget source = target(true), destination = target(true);
        write(source, 7);
        manager.uploadForce(source, null);
        assertEquals(CloudSyncManager.Outcome.DOWNLOADED, manager.downloadForce(destination, null, false, null).outcome);
        assertEquals(7, read(destination));
    }

    @Test public void removedExternalSaveFolderIsNotRecreatedByRestoreOrRetry() throws Exception {
        CloudSaveTarget source = target(false), destination = target(false);
        write(source, 7);
        manager.uploadForce(source, null);
        assertTrue(destination.savesDir.delete());
        assertThrows(IOException.class, () -> manager.downloadForce(destination, null, false, null));
        assertFalse(destination.savesDir.exists());
        manager.enqueuePending(queued(destination));
        assertEquals(0, manager.drainPendingQueue());
        assertEquals(1, manager.reviewTargets().size());
        assertFalse(destination.savesDir.exists());
    }

    @Test public void smartSyncCannotBypassOriginApprovalForAnEmptyDestination() throws Exception {
        CloudSaveTarget source = target(true), destination = target(false);
        write(source, 7);
        manager.uploadForce(source, null);
        assertThrows(CloudSyncManager.OriginConfirmationRequired.class, () -> manager.syncTwoWay(destination, null));
        assertFalse(slot(destination).exists());
        assertEquals(0, storage.downloads);
    }

    @Test public void changedCloudContentInvalidatesPreviousApproval() throws Exception {
        CloudSaveTarget source = target(true), destination = target(false);
        write(source, 7);
        write(destination, 3);
        manager.uploadForce(source, null);
        CloudSyncManager.RestoreApproval old = request(destination).approval;
        write(source, 8);
        manager.uploadForce(source, null);
        CloudSyncManager.OriginConfirmationRequired changed = assertThrows(CloudSyncManager.OriginConfirmationRequired.class,
                () -> manager.downloadForce(destination, null, false, old));
        assertEquals(3, read(destination));
        assertNotEquals(old.treeHash, changed.approval.treeHash);
        manager.downloadForce(destination, null, false, changed.approval);
        assertEquals(8, read(destination));
    }

    @Test public void approvalIsBoundToAccountDestinationAndBackup() throws Exception {
        CloudSaveTarget source = target(true), destination = target(false), other = target(false);
        write(source, 7);
        manager.uploadForce(source, null);
        CloudSyncManager.RestoreApproval approval = request(destination).approval;
        assertThrows(CloudSyncManager.OriginConfirmationRequired.class,
                () -> manager.downloadForce(other, null, false, approval));
        storage.account = new GoogleDriveCloudClient.AccountInfo("account-b", "b@example.test", "B");
        assertThrows(CloudSyncManager.OriginConfirmationRequired.class,
                () -> manager.downloadForce(destination, null, false, approval));
        assertFalse(slot(destination).exists());
        assertFalse(slot(other).exists());
    }

    @Test public void manifestOriginIsCheckedWhenMetadataClaimsSameCollection() throws Exception {
        CloudSaveTarget source = target(true), destination = target(false);
        write(source, 7);
        write(destination, 3);
        manager.uploadForce(source, null);
        storage.remote.appProperties.put("origin", CloudSaveTarget.LOCAL);
        CloudSyncManager.OriginConfirmationRequired confirmation = request(destination);
        assertEquals(CloudSaveTarget.REMOTE_PLAY, confirmation.backup.origin);
        assertEquals(3, read(destination));
        manager.downloadForce(destination, null, false, confirmation.approval);
        assertEquals(7, read(destination));
    }

    @Test public void oldUnknownOriginCanBeConfirmedUsingTheActualSnapshot() throws Exception {
        CloudSaveTarget source = target(false), destination = target(true);
        write(source, 7);
        manager.uploadForce(source, null);
        storage.bytes = CloudSavePackager.packEncrypted(source.savesDir, source.titleId, source.profile,
                source.language, CloudSaveCrypto.MODE_AUTO, null).encryptedBytes;
        storage.remote.appProperties.remove("origin");
        storage.remote.appProperties.remove("treeHash");
        CloudSyncManager.OriginConfirmationRequired first = request(destination);
        assertEquals(CloudSaveTarget.UNKNOWN, first.backup.origin);
        CloudSyncManager.OriginConfirmationRequired exact = assertThrows(CloudSyncManager.OriginConfirmationRequired.class,
                () -> manager.downloadForce(destination, null, false, first.approval));
        manager.downloadForce(destination, null, false, exact.approval);
        assertEquals(7, read(destination));
    }

    @Test public void localAndRemoteBaselinesAreIndependentForTheSameTitleAndLanguage() throws Exception {
        CloudSaveTarget local = target(false), remote = target(true);
        write(local, 1);
        write(remote, 2);
        manager.uploadForce(local, null);
        assertEquals(0, manager.lastSyncTime(remote));
        assertEquals(CloudSyncManager.Outcome.CONFLICT, manager.syncTwoWay(remote, null).outcome);
        assertEquals(1, read(local));
        assertEquals(2, read(remote));
    }

    @Test public void syncUpdatesOnlyTheChangedSideAfterAnApprovedBaseline() throws Exception {
        CloudSaveTarget local = target(false), remote = target(true);
        write(local, 1);
        manager.uploadForce(local, null);
        manager.downloadForce(remote, null, false, request(remote).approval);
        write(remote, 2);
        assertEquals(CloudSyncManager.Outcome.UPLOADED, manager.syncTwoWay(remote, null).outcome);
        assertThrows(CloudSyncManager.OriginConfirmationRequired.class, () -> manager.syncTwoWay(local, null));
        assertEquals(1, read(local));
        manager.downloadForce(local, null, false, request(local).approval);
        assertEquals(2, read(local));
        assertEquals(CloudSyncManager.Outcome.UP_TO_DATE, manager.syncTwoWay(local, null).outcome);
    }

    @Test public void failedDownloadOrInvalidPayloadLeavesDestinationUntouched() throws Exception {
        CloudSaveTarget source = target(false), destination = target(false);
        write(source, 7);
        write(destination, 3);
        manager.uploadForce(source, null);
        storage.failDownload = true;
        assertThrows(IOException.class, () -> manager.downloadForce(destination, null, false, null));
        assertEquals(3, read(destination));
        storage.failDownload = false;
        storage.bytes = new byte[]{1, 2, 3};
        assertThrows(IOException.class, () -> manager.downloadForce(destination, null, false, null));
        assertEquals(3, read(destination));
    }

    @Test public void wrongGameManifestCannotBeRestored() throws Exception {
        CloudSaveTarget source = target(false), destination = target(false);
        write(source, 7);
        write(destination, 3);
        manager.uploadForce(source, null);
        storage.bytes = CloudSavePackager.packEncrypted(source.savesDir, "dc2pc", source.profile,
                source.language, CloudSaveCrypto.MODE_AUTO, null, CloudSaveTarget.LOCAL).encryptedBytes;
        assertThrows(IOException.class, () -> manager.downloadForce(destination, null, false, null));
        assertEquals(3, read(destination));
    }

    @Test public void queuedCrossCollectionRestoresMoveToReviewWithoutRetryLoop() throws Exception {
        CloudSaveTarget source = target(true), destination = target(false);
        write(source, 7);
        manager.uploadForce(source, null);
        manager.enqueuePending(queued(destination));
        assertEquals(1, manager.retryCount());
        assertEquals(0, manager.drainPendingQueue());
        assertEquals(0, manager.retryCount());
        assertEquals(1, manager.reviewTargets().size());
        assertEquals(1, manager.pendingCount());
        assertEquals(0, storage.downloads);
        assertEquals(0, manager.drainPendingQueue());
    }

    @Test public void queuedConflictMovesToReview() throws Exception {
        CloudSaveTarget source = target(false), destination = target(false);
        write(source, 7);
        write(destination, 3);
        manager.uploadForce(source, null);
        manager.enqueuePending(queued(destination));
        assertEquals(0, manager.drainPendingQueue());
        assertEquals(1, manager.reviewTargets().size());
        assertEquals(0, manager.retryCount());
        assertEquals(3, read(destination));
    }

    @Test public void offlineRemoteExitQueuesThenUploadsWhenConnectionReturns() throws Exception {
        CloudSaveTarget remote = target(true);
        write(remote, 7);
        online = false;
        assertEquals(CloudSyncManager.Outcome.QUEUED_OFFLINE, manager.syncOnGameExit(remote).outcome);
        assertEquals(1, manager.retryCount());
        online = true;
        assertEquals(1, manager.drainPendingQueue());
        assertEquals(CloudSaveTarget.REMOTE_PLAY, storage.remote.prop("origin"));
        assertEquals(0, manager.pendingCount());
    }

    @Test public void pendingAndReviewQueuesAreAccountScoped() throws Exception {
        CloudSaveTarget a = target(true), b = target(false);
        manager.enqueuePending(queued(a));
        manager.enqueueReview(queued(b));
        GoogleDriveCloudClient.AccountInfo original = storage.account;
        storage.account = new GoogleDriveCloudClient.AccountInfo("account-b", "b@example.test", "B");
        assertEquals(0, manager.pendingCount());
        manager.enqueuePending(queued(b));
        manager.signOutKeepLocalSaves();
        storage.account = original;
        assertEquals(2, manager.pendingCount());
        assertEquals(1, manager.retryCount());
    }

    @Test public void legacyPendingQueueRequiresReviewAfterMigration() throws Exception {
        CloudSaveTarget local = target(false);
        prefs.edit().putStringSet("pendingQueue", Collections.singleton(queued(local).encode())).apply();
        assertEquals(1, manager.pendingCount());
        assertEquals(0, manager.retryCount());
        assertEquals(1, manager.reviewTargets().size());
        assertFalse(prefs.contains("pendingQueue"));
    }

    @Test public void deletingTargetStateKeepsTheOtherCollectionBaselineAndQueue() throws Exception {
        CloudSaveTarget local = target(false), remote = target(true);
        write(local, 7);
        write(remote, 7);
        manager.uploadForce(local, null);
        manager.syncTwoWay(remote, null);
        manager.enqueuePending(queued(local));
        manager.enqueueReview(queued(remote));
        manager.clearSyncStateFor(local);
        assertEquals(0, manager.lastSyncTime(local));
        assertTrue(manager.lastSyncTime(remote) > 0);
        assertEquals(1, manager.pendingCount());
        assertEquals(remote.gameId, manager.reviewTargets().get(0).gameId);
    }

    @Test public void activeGameQueuesAutomaticSyncUntilItsSavesAreReleased() throws Exception {
        CloudSaveTarget remote = target(true);
        Object owner = new Object();
        write(remote, 7);
        assertTrue(SaveFileAccess.beginGame(owner, remote.savesDir));
        try {
            assertThrows(SaveFileAccess.BusyException.class, () -> manager.uploadForce(remote, null));
            assertEquals(CloudSyncManager.ErrorKind.SAVE_BUSY,
                    CloudSyncManager.classifyError(new SaveFileAccess.BusyException()));
            assertEquals(CloudSyncManager.Outcome.QUEUED_OFFLINE, manager.syncOnGameExit(remote).outcome);
            assertEquals(1, manager.retryCount());
            assertNull(storage.remote);
        } finally { SaveFileAccess.endGame(owner); }
        assertEquals(1, manager.drainPendingQueue());
        assertEquals(0, manager.pendingCount());
    }

    @Test public void matchingTitleWithDifferentProfileIsRejected() throws Exception {
        CloudSaveTarget source = target(false), destination = target(false);
        write(source, 7);
        write(destination, 3);
        manager.uploadForce(source, null);
        storage.bytes = CloudSavePackager.packEncrypted(source.savesDir, source.titleId,
                GameProfileRegistry.getProfileById("dcsv"), source.language,
                CloudSaveCrypto.MODE_AUTO, null, CloudSaveTarget.LOCAL).encryptedBytes;
        assertThrows(IOException.class, () -> manager.downloadForce(destination, null, false, null));
        assertEquals(3, read(destination));
        storage.remote.appProperties.put("profileId", "dcsv");
        CloudSyncManager.RemoteBackupInfo info = manager.listCloudBackups().get(0);
        assertFalse(CloudSyncManager.matchesGameIdentity(info, destination.titleId, destination.profile));
    }

    static final class FakeStorage implements CloudSaveStorage {
        GoogleDriveCloudClient.AccountInfo account = new GoogleDriveCloudClient.AccountInfo("account-a", "a@example.test", "A");
        GoogleDriveCloudClient.RemoteFile remote;
        byte[] bytes;
        int downloads;
        boolean failDownload;
        public boolean isSignedIn() { return account != null; }
        public GoogleDriveCloudClient.AccountInfo currentAccount() { return account; }
        public void signOut() { account = null; }
        public GoogleDriveCloudClient.RemoteFile findAppDataFile(String name) {
            return remote != null && remote.name.equals(name) ? remote : null;
        }
        public List<GoogleDriveCloudClient.RemoteFile> listAppDataFiles() {
            return remote == null ? Collections.emptyList() : Collections.singletonList(remote);
        }
        public void deleteAppDataFile(String id) { remote = null; bytes = null; }
        public GoogleDriveCloudClient.RemoteFile uploadAppDataFile(String id, String name, byte[] content, Map<String, String> props) {
            bytes = content.clone();
            remote = new GoogleDriveCloudClient.RemoteFile(id != null ? id : "file-a", name, content.length, "", new HashMap<>(props));
            return remote;
        }
        public byte[] downloadFile(String id) throws IOException {
            downloads++;
            if (failDownload) throw new IOException("Fixture download failure");
            return bytes.clone();
        }
    }

    static final class MemoryPreferences implements SharedPreferences {
        private final Map<String, Object> values = new HashMap<>();
        public Map<String, ?> getAll() { return new HashMap<>(values); }
        public String getString(String key, String fallback) { return (String) values.getOrDefault(key, fallback); }
        @SuppressWarnings("unchecked") public Set<String> getStringSet(String key, Set<String> fallback) {
            return new HashSet<>((Set<String>) values.getOrDefault(key, fallback));
        }
        public int getInt(String key, int fallback) { return (Integer) values.getOrDefault(key, fallback); }
        public long getLong(String key, long fallback) { return (Long) values.getOrDefault(key, fallback); }
        public float getFloat(String key, float fallback) { return (Float) values.getOrDefault(key, fallback); }
        public boolean getBoolean(String key, boolean fallback) { return (Boolean) values.getOrDefault(key, fallback); }
        public boolean contains(String key) { return values.containsKey(key); }
        public void registerOnSharedPreferenceChangeListener(OnSharedPreferenceChangeListener listener) {}
        public void unregisterOnSharedPreferenceChangeListener(OnSharedPreferenceChangeListener listener) {}
        public Editor edit() {
            return new Editor() {
                private final Map<String, Object> changed = new HashMap<>();
                private boolean clear;
                public Editor putString(String key, String value) { changed.put(key, value); return this; }
                public Editor putStringSet(String key, Set<String> value) { changed.put(key, new HashSet<>(value)); return this; }
                public Editor putInt(String key, int value) { changed.put(key, value); return this; }
                public Editor putLong(String key, long value) { changed.put(key, value); return this; }
                public Editor putFloat(String key, float value) { changed.put(key, value); return this; }
                public Editor putBoolean(String key, boolean value) { changed.put(key, value); return this; }
                public Editor remove(String key) { changed.put(key, null); return this; }
                public Editor clear() { clear = true; return this; }
                public boolean commit() { apply(); return true; }
                public void apply() {
                    if (clear) values.clear();
                    for (Map.Entry<String, Object> entry : changed.entrySet()) {
                        if (entry.getValue() == null) values.remove(entry.getKey());
                        else values.put(entry.getKey(), entry.getValue());
                    }
                }
            };
        }
    }
}
