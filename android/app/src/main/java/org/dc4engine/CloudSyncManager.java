package org.dc4engine;

import android.app.job.JobInfo;
import android.app.job.JobScheduler;
import android.content.ComponentName;
import android.content.Context;
import android.content.SharedPreferences;
import android.net.ConnectivityManager;
import android.net.Network;
import android.net.NetworkCapabilities;
import android.net.NetworkInfo;
import android.os.Build;
import java.io.EOFException;
import java.io.File;
import java.io.IOException;
import java.net.ConnectException;
import java.net.NoRouteToHostException;
import java.net.SocketException;
import java.net.SocketTimeoutException;
import java.net.UnknownHostException;
import java.util.*;
import javax.net.ssl.SSLException;
import org.dc4engine.profile.DalSegnoProfile;
import org.dc4engine.profile.GameProfile;
import org.dc4engine.profile.GameProfileRegistry;
import org.dc4engine.profile.GameTitle;

/**
 * Coordinates two-way cloud save sync, offline pending queue, JobScheduler retry,
 * and per-account state isolation so users can safely switch Google accounts.
 */
final class CloudSyncManager {
    static final int SCHEDULE_MANUAL = 0;
    static final int SCHEDULE_ON_EXIT = 1;
    static final int SCHEDULE_ON_START_AND_EXIT = 2;

    private static final String PREFS = "arisa32_cloud_sync";
    private static final int JOB_ID = 32083;
    private static final Object QUEUE_LOCK = new Object();

    enum Outcome {
        UP_TO_DATE,
        UPLOADED,
        DOWNLOADED,
        QUEUED_OFFLINE,
        CONFLICT,
        SKIPPED
    }

    enum ErrorKind {
        OFFLINE_NO_INTERNET,
        OFFLINE_WIFI_ONLY,
        NETWORK_ERROR,
        SERVER_BUSY,
        QUOTA_FULL,
        SAVE_BUSY,
        OTHER
    }

    static final class OfflineException extends IOException {
        final boolean wifiOnlyBlocked;

        OfflineException(boolean wifiOnlyBlocked) {
            super(wifiOnlyBlocked
                    ? "Waiting for Wi-Fi connection (Wi-Fi only is enabled)."
                    : "No internet connection.");
            this.wifiOnlyBlocked = wifiOnlyBlocked;
        }
    }

    static ErrorKind classifyError(Throwable error) {
        if (error == null) return ErrorKind.OTHER;
        if (error instanceof SaveFileAccess.BusyException) return ErrorKind.SAVE_BUSY;
        if (error instanceof OfflineException) {
            return ((OfflineException) error).wifiOnlyBlocked
                    ? ErrorKind.OFFLINE_WIFI_ONLY : ErrorKind.OFFLINE_NO_INTERNET;
        }
        if (error instanceof GoogleDriveCloudClient.CloudHttpException) {
            GoogleDriveCloudClient.CloudHttpException http = (GoogleDriveCloudClient.CloudHttpException) error;
            if (http.isStorageQuotaExceeded()) return ErrorKind.QUOTA_FULL;
            if (http.isBusyOrRateLimited()) return ErrorKind.SERVER_BUSY;
            return ErrorKind.OTHER;
        }
        if (error instanceof UnknownHostException || error instanceof SocketTimeoutException
                || error instanceof ConnectException || error instanceof NoRouteToHostException
                || error instanceof SocketException || error instanceof SSLException
                || error instanceof EOFException) {
            return ErrorKind.NETWORK_ERROR;
        }
        Throwable cause = error.getCause();
        return (cause != null && cause != error) ? classifyError(cause) : ErrorKind.OTHER;
    }

    static boolean isRetryableError(ErrorKind kind) {
        return kind == ErrorKind.OFFLINE_NO_INTERNET || kind == ErrorKind.OFFLINE_WIFI_ONLY
                || kind == ErrorKind.NETWORK_ERROR || kind == ErrorKind.SERVER_BUSY || kind == ErrorKind.SAVE_BUSY;
    }

    static final class SyncResult {
        final Outcome outcome;
        final String message;
        final int fileCount;
        final long localUpdatedAt;
        final long remoteUpdatedAt;
        final int localFileCount;
        final int remoteFileCount;
        final int remoteEncMode;

        SyncResult(Outcome outcome, String message, int fileCount,
                   long localUpdatedAt, long remoteUpdatedAt,
                   int localFileCount, int remoteFileCount, int remoteEncMode) {
            this.outcome = outcome;
            this.message = message;
            this.fileCount = fileCount;
            this.localUpdatedAt = localUpdatedAt;
            this.remoteUpdatedAt = remoteUpdatedAt;
            this.localFileCount = localFileCount;
            this.remoteFileCount = remoteFileCount;
            this.remoteEncMode = remoteEncMode;
        }

        static SyncResult simple(Outcome outcome, String message, int fileCount) {
            return new SyncResult(outcome, message, fileCount, 0L, 0L, 0, 0, CloudSaveCrypto.MODE_AUTO);
        }
    }

    static final class RemoteBackupInfo {
        final String fileId;
        final String fileName;
        final String titleId;
        final String profileId;
        final String language;
        final int fileCount;
        final long sizeBytes;
        final long updatedAt;
        final int encryptionMode;
        final String origin;
        final String treeHash;

        RemoteBackupInfo(String fileId, String fileName, String titleId, String profileId, String language,
                         int fileCount, long sizeBytes, long updatedAt, int encryptionMode) {
            this(fileId, fileName, titleId, profileId, language, fileCount, sizeBytes, updatedAt,
                    encryptionMode, CloudSaveTarget.UNKNOWN, "");
        }

        RemoteBackupInfo(String fileId, String fileName, String titleId, String profileId, String language,
                         int fileCount, long sizeBytes, long updatedAt, int encryptionMode, String origin, String treeHash) {
            this.fileId = fileId;
            this.fileName = fileName;
            this.titleId = titleId != null ? titleId : "";
            this.profileId = profileId != null ? profileId : "";
            this.language = language != null ? language : "";
            this.fileCount = fileCount;
            this.sizeBytes = sizeBytes;
            this.updatedAt = updatedAt;
            this.encryptionMode = encryptionMode;
            this.origin = CloudSaveTarget.normalizeOrigin(origin);
            this.treeHash = treeHash != null ? treeHash : "";
        }

        String displayTitle(String appLanguage) {
            GameTitle known = resolveGameTitle();
            if (known != null) return known.localizedTitle(appLanguage);
            if (!titleId.isEmpty()) return titleId;
            if (!profileId.isEmpty()) return profileId;
            return fileName;
        }

        private GameTitle resolveGameTitle() {
            if (DalSegnoProfile.isBaseEdition(profileId)) return GameTitle.byId(profileId);
            if (DalSegnoProfile.isBaseEdition(titleId)) return GameTitle.byId(titleId);
            GameTitle byTitle = GameTitle.byId(titleId);
            if (byTitle != null) return byTitle;
            return GameTitle.byId(profileId);
        }

        String languageBadge() {
            if ("id".equalsIgnoreCase(language)) return "ID";
            if ("en".equalsIgnoreCase(language)) return "EN";
            if ("jp".equalsIgnoreCase(language) || "ja".equalsIgnoreCase(language)) return "JP";
            return language.toUpperCase(Locale.ROOT);
        }
    }

    static final class RestoreApproval {
        final String accountKey, targetScope, fileId, treeHash, origin;

        RestoreApproval(String accountKey, CloudSaveTarget target, RemoteBackupInfo backup) {
            this.accountKey = accountKey;
            targetScope = target.stateScope();
            fileId = backup.fileId;
            treeHash = backup.treeHash;
            origin = backup.origin;
        }

        boolean matches(String account, CloudSaveTarget target, RemoteBackupInfo backup) {
            return accountKey.equals(account) && targetScope.equals(target.stateScope())
                    && fileId.equals(backup.fileId) && treeHash.equals(backup.treeHash)
                    && origin.equals(backup.origin);
        }
    }

    static final class OriginConfirmationRequired extends IOException {
        final RemoteBackupInfo backup;
        final RestoreApproval approval;

        OriginConfirmationRequired(String account, CloudSaveTarget target, RemoteBackupInfo backup) {
            super("Confirm the save origin before restoring to this collection.");
            this.backup = backup;
            approval = new RestoreApproval(account, target, backup);
        }
    }

    static final class PendingTarget {
        final String gameId;
        final String titleId;
        final String profileId;
        final String language;
        final String savesDirPath;

        PendingTarget(String gameId, String titleId, String profileId, String language, String savesDirPath) {
            this.gameId = gameId;
            this.titleId = titleId;
            this.profileId = profileId;
            this.language = language;
            this.savesDirPath = savesDirPath;
        }

        String encode() {
            return safe(gameId) + "\t" + safe(titleId) + "\t" + safe(profileId)
                    + "\t" + safe(language) + "\t" + safe(savesDirPath);
        }

        static PendingTarget decode(String raw) {
            if (raw == null) return null;
            String[] parts = raw.split("\t", -1);
            if (parts.length < 5 || parts[4].isEmpty()) return null;
            return new PendingTarget(parts[0], parts[1], parts[2], parts[3], parts[4]);
        }

        CloudSaveTarget target() {
            return new CloudSaveTarget(gameId, new File(savesDirPath), titleId,
                    GameProfileRegistry.getProfileById(profileId), language);
        }

        private static String safe(String s) {
            return s == null ? "" : s.replace('\t', ' ').replace('\n', ' ');
        }
    }

    private final Context appContext;
    private final SharedPreferences prefs;
    private final GoogleDriveCloudClient drive;
    private final CloudSaveStorage storage;
    private final File filesDir;
    private final NetworkCheck networkCheck;

    interface NetworkCheck { boolean eligible(); }

    CloudSyncManager(Context context) {
        this.appContext = context.getApplicationContext();
        this.prefs = appContext.getSharedPreferences(PREFS, Context.MODE_PRIVATE);
        this.drive = new GoogleDriveCloudClient(appContext);
        storage = drive;
        filesDir = appContext.getFilesDir();
        networkCheck = this::checkNetworkEligible;
        migratePendingQueue();
    }

    CloudSyncManager(File filesDir, SharedPreferences prefs, CloudSaveStorage storage, NetworkCheck networkCheck) {
        appContext = null;
        drive = null;
        this.filesDir = filesDir;
        this.prefs = prefs;
        this.storage = storage;
        this.networkCheck = networkCheck;
    }

    GoogleDriveCloudClient drive() { return drive; }
    GoogleDriveCloudClient.AccountInfo currentAccount() { return storage.currentAccount(); }
    boolean isSignedIn() { return storage.isSignedIn(); }
    boolean isCurrentAccount(GoogleDriveCloudClient.AccountInfo account) {
        GoogleDriveCloudClient.AccountInfo current = currentAccount();
        return account != null && current != null && account.key().equals(current.key());
    }

    boolean isEnabled() { return prefs.getBoolean("enabled", false); }
    void setEnabled(boolean enabled) {
        prefs.edit().putBoolean("enabled", enabled).apply();
        if (!enabled) cancelScheduledJob();
    }

    int schedule() { return prefs.getInt("schedule", SCHEDULE_ON_EXIT); }
    void setSchedule(int schedule) {
        prefs.edit().putInt("schedule", Math.max(SCHEDULE_MANUAL, Math.min(SCHEDULE_ON_START_AND_EXIT, schedule))).apply();
    }

    boolean isWifiOnly() { return prefs.getBoolean("wifiOnly", false); }
    void setWifiOnly(boolean wifiOnly) {
        prefs.edit().putBoolean("wifiOnly", wifiOnly).apply();
        if (!pendingTargets().isEmpty()) scheduleRetryJob();
    }

    int encryptionMode() { return prefs.getInt("encMode", CloudSaveCrypto.MODE_AUTO); }
    void setEncryptionMode(int mode, String passphrase) {
        SharedPreferences.Editor edit = prefs.edit().putInt("encMode", mode);
        if (mode == CloudSaveCrypto.MODE_PASSPHRASE && passphrase != null) {
            edit.putString("passphrase", passphrase);
        } else if (mode == CloudSaveCrypto.MODE_AUTO) {
            edit.remove("passphrase");
        }
        edit.apply();
    }

    char[] savedPassphrase() {
        String p = prefs.getString("passphrase", "");
        return p.isEmpty() ? null : p.toCharArray();
    }

    boolean hasSavedPassphrase() { return !prefs.getString("passphrase", "").isEmpty(); }

    boolean isGameAutoSyncEnabled(String gameId) {
        if (gameId == null || gameId.isEmpty()) return true;
        Set<String> disabled = prefs.getStringSet("disabledGames", Collections.emptySet());
        return !disabled.contains(gameId);
    }

    void setGameAutoSyncEnabled(String gameId, boolean enabled) {
        if (gameId == null || gameId.isEmpty()) return;
        Set<String> next = new HashSet<>(prefs.getStringSet("disabledGames", Collections.emptySet()));
        if (enabled) next.remove(gameId); else next.add(gameId);
        prefs.edit().putStringSet("disabledGames", next).apply();
    }

    boolean isNetworkEligible() {
        return networkCheck.eligible();
    }

    private boolean checkNetworkEligible() {
        ConnectivityManager cm = (ConnectivityManager) appContext.getSystemService(Context.CONNECTIVITY_SERVICE);
        if (cm == null) return false;
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.M) {
            Network active = cm.getActiveNetwork();
            if (active == null) return false;
            NetworkCapabilities caps = cm.getNetworkCapabilities(active);
            if (caps == null || !caps.hasCapability(NetworkCapabilities.NET_CAPABILITY_INTERNET)) return false;
            if (isWifiOnly()) return caps.hasTransport(NetworkCapabilities.TRANSPORT_WIFI)
                    || caps.hasTransport(NetworkCapabilities.TRANSPORT_ETHERNET);
            return true;
        }
        @SuppressWarnings("deprecation")
        NetworkInfo info = cm.getActiveNetworkInfo();
        if (info == null || !info.isConnected()) return false;
        if (isWifiOnly()) {
            @SuppressWarnings("deprecation")
            int type = info.getType();
            return type == ConnectivityManager.TYPE_WIFI || type == ConnectivityManager.TYPE_ETHERNET;
        }
        return true;
    }

    static String cloudFileName(String titleId, String profileId, String language) {
        String id = (titleId != null && !titleId.isEmpty()) ? titleId : profileId;
        String lang = (language != null && !language.isEmpty()) ? language : "jp";
        return "arisa32_" + CloudSavePackager.sanitizeKey(id + "_" + profileId + "_" + lang) + ".arisa.enc";
    }

    private String stateKey(CloudSaveTarget target) {
        return accountStatePrefix() + cloudFileName(target.titleId, target.profileId(), target.language)
                + ".target." + target.stateScope();
    }

    long lastSyncTime(CloudSaveTarget target) {
        return prefs.getLong(stateKey(target) + ".time", 0L);
    }

    private String lastSyncedTreeHash(CloudSaveTarget target) {
        return prefs.getString(stateKey(target) + ".hash", "");
    }

    private void recordSyncState(CloudSaveTarget target, String treeHash, String remoteFileId) {
        String k = stateKey(target);
        prefs.edit()
                .putString(k + ".hash", treeHash != null ? treeHash : "")
                .putString(k + ".fileId", remoteFileId != null ? remoteFileId : "")
                .putLong(k + ".time", System.currentTimeMillis())
                .apply();
    }

    private String accountStatePrefix() {
        GoogleDriveCloudClient.AccountInfo acc = storage.currentAccount();
        String accountScope = acc != null ? CloudSavePackager.sanitizeKey(acc.key()) : "none";
        return "sync." + accountScope + ".";
    }

    void clearSyncStateFor(String titleId, String profileId, String language) {
        clearSyncStateByFileName(cloudFileName(titleId, profileId, language));
    }

    void clearSyncStateFor(CloudSaveTarget target) {
        String key = stateKey(target);
        prefs.edit().remove(key + ".hash").remove(key + ".fileId").remove(key + ".time").apply();
        removePending(target.gameId, target.language);
    }

    void clearSyncStateByFileName(String fileName) {
        if (fileName == null || fileName.isEmpty()) return;
        String k = accountStatePrefix() + fileName;
        SharedPreferences.Editor edit = prefs.edit();
        for (String key : prefs.getAll().keySet()) {
            if (key.startsWith(k + ".")) edit.remove(key);
        }
        edit.apply();
    }

    void clearAllSyncStateForCurrentAccount() {
        String prefix = accountStatePrefix();
        SharedPreferences.Editor edit = prefs.edit();
        for (String key : prefs.getAll().keySet()) {
            if (key.startsWith(prefix)) edit.remove(key);
        }
        edit.apply();
    }

    /** Lists all Arisa32 cloud save backups stored in the active Google account's Drive appDataFolder. */
    List<RemoteBackupInfo> listCloudBackups() throws IOException {
        requireReadyForNetwork();
        List<GoogleDriveCloudClient.RemoteFile> files = storage.listAppDataFiles();
        List<RemoteBackupInfo> out = new ArrayList<>();
        for (GoogleDriveCloudClient.RemoteFile rf : files) {
            if (!isArisaBackupFile(rf)) continue;
            out.add(toBackupInfo(rf));
        }
        out.sort((a, b) -> Long.compare(b.updatedAt, a.updatedAt));
        return out;
    }

    /** Deletes the selected cloud save backups from Google Drive while leaving local saves untouched. */
    int deleteCloudBackups(List<RemoteBackupInfo> targets) throws IOException {
        requireReadyForNetwork();
        if (targets == null || targets.isEmpty()) return 0;
        int deleted = 0;
        for (RemoteBackupInfo item : targets) {
            if (item == null || item.fileId == null || item.fileId.isEmpty()) continue;
            storage.deleteAppDataFile(item.fileId);
            clearSyncStateByFileName(item.fileName);
            deleted++;
        }
        return deleted;
    }

    private static boolean isArisaBackupFile(GoogleDriveCloudClient.RemoteFile rf) {
        if (rf == null || rf.name == null) return false;
        if (rf.name.startsWith("arisa32_") && rf.name.endsWith(".arisa.enc")) return true;
        return !rf.prop("titleId").isEmpty() || !rf.prop("profileId").isEmpty();
    }

    private static RemoteBackupInfo toBackupInfo(GoogleDriveCloudClient.RemoteFile rf) {
        String titleId = rf.prop("titleId");
        String profileId = rf.prop("profileId");
        String language = rf.prop("language");
        if (titleId.isEmpty() && profileId.isEmpty() && rf.name != null) {
            String[] parsed = parseBackupFileName(rf.name);
            titleId = parsed[0];
            profileId = parsed[1];
            if (language.isEmpty()) language = parsed[2];
        }
        int fileCount = (int) rf.propLong("fileCount", 0L);
        long updatedAt = rf.propLong("updatedAt", 0L);
        int encMode = (int) rf.propLong("encMode", CloudSaveCrypto.MODE_AUTO);
        return new RemoteBackupInfo(rf.id, rf.name, titleId, profileId, language, fileCount, rf.size, updatedAt, encMode,
                rf.prop("origin"), rf.prop("treeHash"));
    }

    static String[] parseBackupFileName(String fileName) {
        String body = fileName;
        if (body.startsWith("arisa32_")) body = body.substring("arisa32_".length());
        if (body.endsWith(".arisa.enc")) body = body.substring(0, body.length() - ".arisa.enc".length());
        String lang = "";
        int lastUnderscore = body.lastIndexOf('_');
        if (lastUnderscore > 0) {
            String candidate = body.substring(lastUnderscore + 1);
            if ("jp".equals(candidate) || "en".equals(candidate) || "id".equals(candidate)) {
                lang = candidate;
                body = body.substring(0, lastUnderscore);
            }
        }
        for (GameTitle gt : GameTitle.all()) {
            if (body.equals(gt.id + "_" + gt.id) || body.startsWith(gt.id + "_")) {
                String rest = body.length() > gt.id.length() ? body.substring(gt.id.length() + 1) : gt.id;
                return new String[]{gt.id, rest, lang};
            }
        }
        return new String[]{body, body, lang};
    }

    /** Signs out of Google Drive while preserving all local save files on disk. */
    void signOutKeepLocalSaves() {
        clearPendingQueue();
        storage.signOut();
        cancelScheduledJob();
    }

    private String accountKey() {
        GoogleDriveCloudClient.AccountInfo account = storage.currentAccount();
        return account != null ? account.key() : "";
    }

    private String queueKey(boolean review) {
        return accountStatePrefix() + (review ? "reviewQueue" : "pendingQueue");
    }

    private void migratePendingQueue() {
        synchronized (QUEUE_LOCK) { migratePendingQueueLocked(); }
    }

    private void migratePendingQueueLocked() {
        if (accountKey().isEmpty() || !prefs.contains("pendingQueue")) return;
        Set<String> review = new HashSet<>(prefs.getStringSet(queueKey(true), Collections.emptySet()));
        review.addAll(prefs.getStringSet("pendingQueue", Collections.emptySet()));
        prefs.edit().putStringSet(queueKey(true), review).remove("pendingQueue").apply();
    }

    void enqueuePending(PendingTarget target) {
        putQueued(target, false);
        scheduleRetryJob();
    }

    void enqueueReview(PendingTarget target) { putQueued(target, true); }

    private void putQueued(PendingTarget target, boolean review) {
        synchronized (QUEUE_LOCK) { putQueuedLocked(target, review); }
    }

    private void putQueuedLocked(PendingTarget target, boolean review) {
        if (target == null || accountKey().isEmpty()) return;
        removePending(target.gameId, target.language);
        Set<String> set = new HashSet<>(prefs.getStringSet(queueKey(review), Collections.emptySet()));
        set.add(target.encode());
        prefs.edit().putStringSet(queueKey(review), set).apply();
    }

    void removePending(String gameId, String language) {
        synchronized (QUEUE_LOCK) { removePendingLocked(gameId, language); }
    }

    private void removePendingLocked(String gameId, String language) {
        for (boolean review : new boolean[]{false, true}) {
            String key = queueKey(review);
            Set<String> set = new HashSet<>(prefs.getStringSet(key, Collections.emptySet()));
            boolean changed = set.removeIf(raw -> {
                PendingTarget existing = PendingTarget.decode(raw);
                return existing != null && Objects.equals(existing.gameId, gameId)
                        && Objects.equals(existing.language, language);
            });
            if (changed) prefs.edit().putStringSet(key, set).apply();
        }
    }

    void clearPendingQueue() {
        synchronized (QUEUE_LOCK) {
            prefs.edit().remove(queueKey(false)).remove(queueKey(true)).remove("pendingQueue").apply();
        }
    }

    private List<PendingTarget> queuedTargets(boolean review) {
        migratePendingQueue();
        Set<String> raw = prefs.getStringSet(queueKey(review), Collections.emptySet());
        List<PendingTarget> out = new ArrayList<>();
        for (String item : raw) {
            PendingTarget target = PendingTarget.decode(item);
            if (target != null) out.add(target);
        }
        return out;
    }

    List<PendingTarget> pendingTargets() { return queuedTargets(false); }
    List<PendingTarget> reviewTargets() { return queuedTargets(true); }
    int pendingCount() { return pendingTargets().size() + reviewTargets().size(); }
    int retryCount() { return pendingTargets().size(); }

    void scheduleRetryJob() {
        if (appContext == null || !isEnabled() || !storage.isSignedIn()) return;
        JobScheduler scheduler = (JobScheduler) appContext.getSystemService(Context.JOB_SCHEDULER_SERVICE);
        if (scheduler == null) return;
        int netType = isWifiOnly() ? JobInfo.NETWORK_TYPE_UNMETERED : JobInfo.NETWORK_TYPE_ANY;
        JobInfo job = new JobInfo.Builder(JOB_ID, new ComponentName(appContext, CloudSyncJobService.class))
                .setRequiredNetworkType(netType)
                .setBackoffCriteria(30_000L, JobInfo.BACKOFF_POLICY_EXPONENTIAL)
                .build();
        scheduler.schedule(job);
    }

    void cancelScheduledJob() {
        if (appContext == null) return;
        JobScheduler scheduler = (JobScheduler) appContext.getSystemService(Context.JOB_SCHEDULER_SERVICE);
        if (scheduler != null) scheduler.cancel(JOB_ID);
    }

    private PendingTarget pending(CloudSaveTarget target) {
        return new PendingTarget(target.gameId, target.titleId, target.profileId(), target.language,
                target.savesDir.getAbsolutePath());
    }

    SyncResult syncOnGameExit(CloudSaveTarget target) throws OriginConfirmationRequired {
        if (!isEnabled() || !storage.isSignedIn() || schedule() == SCHEDULE_MANUAL
                || !isGameAutoSyncEnabled(target.gameId)) {
            return SyncResult.simple(Outcome.SKIPPED, "Auto-sync disabled", 0);
        }
        if (!isNetworkEligible()) {
            enqueuePending(pending(target));
            return SyncResult.simple(Outcome.QUEUED_OFFLINE, isWifiOnly() ? "wifi_only" : "offline", 0);
        }
        try {
            SyncResult result = syncTwoWay(target, savedPassphrase());
            if (result.outcome == Outcome.CONFLICT) enqueueReview(pending(target));
            else removePending(target.gameId, target.language);
            return result;
        } catch (OriginConfirmationRequired error) {
            enqueueReview(pending(target));
            throw error;
        } catch (IOException error) {
            ErrorKind kind = classifyError(error);
            if (!isRetryableError(kind)) {
                enqueueReview(pending(target));
                return SyncResult.simple(Outcome.SKIPPED, error.getMessage(), 0);
            }
            enqueuePending(pending(target));
            String code = kind == ErrorKind.SAVE_BUSY ? "save_busy" : kind == ErrorKind.SERVER_BUSY ? "busy"
                    : kind == ErrorKind.OFFLINE_WIFI_ONLY ? "wifi_only" : "network";
            return SyncResult.simple(Outcome.QUEUED_OFFLINE, code, 0);
        }
    }

    SyncResult checkRemoteNewerBeforeLaunch(CloudSaveTarget target) throws IOException {
        try (SaveFileAccess.Lease ignored = SaveFileAccess.acquire(target.savesDir)) {
            return checkRemoteNewerBeforeLaunchLocked(target);
        }
    }

    private SyncResult checkRemoteNewerBeforeLaunchLocked(CloudSaveTarget target) throws IOException {
        if (!isEnabled() || !storage.isSignedIn() || schedule() != SCHEDULE_ON_START_AND_EXIT
                || !isGameAutoSyncEnabled(target.gameId) || !isNetworkEligible()) {
            return SyncResult.simple(Outcome.SKIPPED, "", 0);
        }
        GoogleDriveCloudClient.RemoteFile remote = storage.findAppDataFile(
                cloudFileName(target.titleId, target.profileId(), target.language));
        if (remote == null) return SyncResult.simple(Outcome.UP_TO_DATE, "", 0);
        CloudSavePackager.Snapshot local = scan(target);
        String remoteHash = remote.prop("treeHash");
        if (!remoteHash.isEmpty() && (remoteHash.equals(local.treeHash)
                || remoteHash.equals(lastSyncedTreeHash(target)))) {
            return SyncResult.simple(Outcome.UP_TO_DATE, "", local.files.size());
        }
        return conflict(local, remote);
    }

    private CloudSavePackager.Snapshot scan(CloudSaveTarget target) throws IOException {
        return CloudSavePackager.scanLocal(target.savesDir, target.titleId, target.profile, target.language);
    }

    private static SyncResult conflict(CloudSavePackager.Snapshot local, GoogleDriveCloudClient.RemoteFile remote) {
        return new SyncResult(Outcome.CONFLICT, "Device and cloud saves need review.", local.files.size(),
                local.updatedAt, remote.propLong("updatedAt", 0L), local.files.size(),
                (int) remote.propLong("fileCount", 0L), (int) remote.propLong("encMode", CloudSaveCrypto.MODE_AUTO));
    }

    SyncResult syncTwoWay(CloudSaveTarget target, char[] passphraseOverride) throws IOException {
        try (SaveFileAccess.Lease ignored = SaveFileAccess.acquire(target.savesDir)) {
            return syncTwoWayLocked(target, passphraseOverride);
        }
    }

    private SyncResult syncTwoWayLocked(CloudSaveTarget target, char[] passphraseOverride) throws IOException {
        requireReadyForNetwork();
        String account = accountKey();
        CloudSavePackager.Snapshot local = scan(target);
        GoogleDriveCloudClient.RemoteFile remote = storage.findAppDataFile(
                cloudFileName(target.titleId, target.profileId(), target.language));
        String baseHash = lastSyncedTreeHash(target);
        requireSameAccount(account);
        if (remote == null) {
            if (local.isEmpty()) return SyncResult.simple(Outcome.UP_TO_DATE, "No saves yet.", 0);
            return uploadForce(target, passphraseOverride);
        }
        String remoteHash = remote.prop("treeHash");
        if (!local.isEmpty() && !remoteHash.isEmpty() && local.treeHash.equals(remoteHash)) {
            recordSyncState(target, local.treeHash, remote.id);
            return SyncResult.simple(Outcome.UP_TO_DATE, "Already up to date.", local.files.size());
        }
        if (local.isEmpty()) return restoreRemoteFile(toBackupInfo(remote), target, passphraseOverride, false, false, null);
        boolean localChanged = baseHash.isEmpty() || !local.treeHash.equals(baseHash);
        boolean remoteChanged = baseHash.isEmpty() || remoteHash.isEmpty() || !remoteHash.equals(baseHash);
        if (localChanged && !remoteChanged) return uploadForce(target, passphraseOverride);
        if (!localChanged && remoteChanged) {
            return restoreRemoteFile(toBackupInfo(remote), target, passphraseOverride, true, false, null);
        }
        return conflict(local, remote);
    }

    SyncResult uploadForce(CloudSaveTarget target, char[] passphraseOverride) throws IOException {
        try (SaveFileAccess.Lease ignored = SaveFileAccess.acquire(target.savesDir)) {
            return uploadForceLocked(target, passphraseOverride);
        }
    }

    private SyncResult uploadForceLocked(CloudSaveTarget target, char[] passphraseOverride) throws IOException {
        requireReadyForNetwork();
        String account = accountKey();
        String fileName = cloudFileName(target.titleId, target.profileId(), target.language);
        char[] pass = passphraseOverride != null ? passphraseOverride : savedPassphrase();
        CloudSavePackager.PackedArchive packed = CloudSavePackager.packEncrypted(target.savesDir,
                target.titleId, target.profile, target.language, encryptionMode(), pass, target.origin);
        GoogleDriveCloudClient.RemoteFile existing = storage.findAppDataFile(fileName);
        requireSameAccount(account);
        String existingId = existing != null ? existing.id : null;
        Map<String, String> props = new HashMap<>();
        props.put("titleId", packed.snapshot.titleId);
        props.put("profileId", packed.snapshot.profileId);
        props.put("language", packed.snapshot.language);
        props.put("origin", target.origin);
        props.put("treeHash", packed.snapshot.treeHash);
        props.put("updatedAt", Long.toString(packed.snapshot.updatedAt));
        props.put("fileCount", Integer.toString(packed.snapshot.files.size()));
        props.put("encMode", Integer.toString(packed.encryptionMode));
        GoogleDriveCloudClient.RemoteFile uploaded = storage.uploadAppDataFile(
                existingId, fileName, packed.encryptedBytes, props);
        requireSameAccount(account);
        recordSyncState(target, packed.snapshot.treeHash, uploaded != null ? uploaded.id : existingId);
        return SyncResult.simple(Outcome.UPLOADED, "Uploaded saves to Google Drive.", packed.snapshot.files.size());
    }

    static final class NoExactBackupException extends IOException {
        final List<RemoteBackupInfo> alternateLanguages;

        NoExactBackupException(List<RemoteBackupInfo> alternateLanguages) {
            super("No cloud save backup found for this game and language.");
            this.alternateLanguages = alternateLanguages != null ? alternateLanguages : Collections.emptyList();
        }
    }

    static boolean matchesGameIdentity(RemoteBackupInfo backup, String titleId, GameProfile profile) {
        if (backup == null) return false;
        String profileId = profile != null ? profile.getId() : "";
        if (!profileId.isEmpty() && !backup.profileId.isEmpty() && !profileId.equals(backup.profileId)
                && !org.dc4engine.profile.GenericCircusProfile.ID.equals(profileId)
                && !org.dc4engine.profile.GenericCircusProfile.ID.equals(backup.profileId)) return false;
        if (DalSegnoProfile.isFamily(profileId) || DalSegnoProfile.isFamily(backup.profileId)) {
            return profileId.equals(backup.profileId);
        }
        if (titleId != null && !titleId.isEmpty() && !backup.titleId.isEmpty()) {
            return titleId.equals(backup.titleId);
        }
        return !profileId.isEmpty() && profileId.equals(backup.profileId);
    }

    /** Finds all cloud backups for the exact same title and edition across any language. */
    List<RemoteBackupInfo> findMatchingBackupsAnyLanguage(String titleId, GameProfile profile) throws IOException {
        List<RemoteBackupInfo> all = listCloudBackups();
        List<RemoteBackupInfo> out = new ArrayList<>();
        for (RemoteBackupInfo item : all) {
            if (matchesGameIdentity(item, titleId, profile)) out.add(item);
        }
        return out;
    }

    SyncResult downloadForce(CloudSaveTarget target, char[] passphraseOverride, boolean mergeReadLines,
                             RestoreApproval approval) throws IOException {
        try (SaveFileAccess.Lease ignored = SaveFileAccess.acquire(target.savesDir)) {
            return downloadForceLocked(target, passphraseOverride, mergeReadLines, approval);
        }
    }

    private SyncResult downloadForceLocked(CloudSaveTarget target, char[] passphraseOverride, boolean mergeReadLines,
                                          RestoreApproval approval) throws IOException {
        requireReadyForNetwork();
        GoogleDriveCloudClient.RemoteFile remote = storage.findAppDataFile(
                cloudFileName(target.titleId, target.profileId(), target.language));
        if (remote == null) throw new NoExactBackupException(findMatchingBackupsAnyLanguage(target.titleId, target.profile));
        return restoreRemoteFile(toBackupInfo(remote), target, passphraseOverride, mergeReadLines, false, approval);
    }

    SyncResult downloadSpecificBackup(RemoteBackupInfo backup, CloudSaveTarget target,
                                      char[] passphraseOverride, boolean mergeReadLines,
                                      RestoreApproval approval) throws IOException {
        try (SaveFileAccess.Lease ignored = SaveFileAccess.acquire(target.savesDir)) {
            return downloadSpecificBackupLocked(backup, target, passphraseOverride, mergeReadLines, approval);
        }
    }

    private SyncResult downloadSpecificBackupLocked(RemoteBackupInfo backup, CloudSaveTarget target,
                                                    char[] passphraseOverride, boolean mergeReadLines,
                                                    RestoreApproval approval) throws IOException {
        requireReadyForNetwork();
        if (backup == null || backup.fileId == null || backup.fileId.isEmpty()) {
            throw new IOException("Selected cloud backup is unavailable.");
        }
        RemoteBackupInfo current = null;
        for (GoogleDriveCloudClient.RemoteFile file : storage.listAppDataFiles()) {
            if (backup.fileId.equals(file.id)) { current = toBackupInfo(file); break; }
        }
        if (current == null) throw new IOException("Selected cloud backup is no longer available.");
        if (!matchesGameIdentity(current, target.titleId, target.profile)) {
            throw new IOException("Selected cloud backup belongs to a different game.");
        }
        boolean crossLanguage = target.language != null && !target.language.isEmpty()
                && !current.language.isEmpty() && !target.language.equalsIgnoreCase(current.language);
        return restoreRemoteFile(current, target, passphraseOverride, mergeReadLines, crossLanguage, approval);
    }

    private void requireOriginApproval(CloudSaveTarget target, RemoteBackupInfo backup,
                                       RestoreApproval approval, boolean actualSnapshot) throws IOException {
        boolean approved = approval != null && approval.matches(accountKey(), target, backup);
        if (!actualSnapshot && approval != null) {
            approved = approval.accountKey.equals(accountKey()) && approval.targetScope.equals(target.stateScope())
                    && approval.fileId.equals(backup.fileId);
        }
        if (!approved && (approval != null || target.needsOriginConfirmation(backup.origin))) {
            throw new OriginConfirmationRequired(accountKey(), target, backup);
        }
    }

    private SyncResult restoreRemoteFile(RemoteBackupInfo backup, CloudSaveTarget target,
                                         char[] passphraseOverride, boolean mergeReadLines,
                                         boolean allowDifferentLanguage, RestoreApproval approval) throws IOException {
        String account = accountKey();
        requireOriginApproval(target, backup, approval, false);
        byte[] encrypted = storage.downloadFile(backup.fileId);
        char[] pass = passphraseOverride != null ? passphraseOverride : savedPassphrase();
        CloudSavePackager.UnpackedArchive unpacked = CloudSavePackager.unpackEncrypted(encrypted, pass);
        CloudSavePackager.Snapshot snapshot = unpacked.snapshot;
        CloudSavePackager.validateTarget(snapshot, target.titleId, target.profile, target.language, allowDifferentLanguage);
        RemoteBackupInfo actual = new RemoteBackupInfo(backup.fileId, backup.fileName, snapshot.titleId,
                snapshot.profileId, snapshot.language, snapshot.files.size(), encrypted.length,
                snapshot.updatedAt, backup.encryptionMode, snapshot.origin, snapshot.treeHash);
        requireOriginApproval(target, actual, approval, true);
        if (!account.equals(accountKey())) throw new IOException("Google account changed during restore. Try again.");
        requireRestoreDestination(target);
        CloudSavePackager.backupLocalBeforeRestore(target.savesDir, new File(filesDir, "cloud_backups"),
                backupKey(target), target.profile);
        requireRestoreDestination(target);
        int count = CloudSavePackager.applyUnpacked(unpacked, target.savesDir, target.profile, mergeReadLines);
        CloudSavePackager.Snapshot after = scan(target);
        if (!allowDifferentLanguage) recordSyncState(target, after.treeHash, backup.fileId);
        return SyncResult.simple(Outcome.DOWNLOADED, "Downloaded saves from Google Drive.", count);
    }

    private void requireRestoreDestination(CloudSaveTarget target) throws IOException {
        String privateRoot = filesDir.getCanonicalPath() + File.separator;
        if (target.savesDir.getCanonicalPath().startsWith(privateRoot) || target.savesDir.isDirectory()) return;
        throw new IOException("The save folder is no longer available. Reopen Cloud Save to select its current location.");
    }

    static String backupKey(CloudSaveTarget target) {
        return target.titleId + "_" + target.language + "_" + target.stateScope();
    }

    int drainPendingQueue() {
        if (!isEnabled() || !storage.isSignedIn() || !isNetworkEligible()) return 0;
        int synced = 0;
        String account = accountKey();
        for (PendingTarget target : pendingTargets()) {
            if (!account.equals(accountKey())) break;
            if (!isGameAutoSyncEnabled(target.gameId)) {
                removePending(target.gameId, target.language);
                continue;
            }
            try {
                SyncResult result = syncTwoWay(target.target(), savedPassphrase());
                if (result.outcome == Outcome.CONFLICT) {
                    enqueueReview(target);
                    continue;
                }
                removePending(target.gameId, target.language);
                synced++;
            } catch (IOException error) {
                if (!isRetryableError(classifyError(error))) enqueueReview(target);
            }
        }
        return synced;
    }

    private void requireReadyForNetwork() throws IOException {
        if (!storage.isSignedIn()) throw new IOException("Not signed in to Google Drive.");
        if (!isNetworkEligible()) throw new OfflineException(isWifiOnly());
    }

    private void requireSameAccount(String expected) throws IOException {
        if (!expected.equals(accountKey())) throw new IOException("Google account changed during sync. Try again.");
    }
}
