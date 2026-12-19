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
                || kind == ErrorKind.NETWORK_ERROR || kind == ErrorKind.SERVER_BUSY;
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

        RemoteBackupInfo(String fileId, String fileName, String titleId, String profileId, String language,
                         int fileCount, long sizeBytes, long updatedAt, int encryptionMode) {
            this.fileId = fileId;
            this.fileName = fileName;
            this.titleId = titleId != null ? titleId : "";
            this.profileId = profileId != null ? profileId : "";
            this.language = language != null ? language : "";
            this.fileCount = fileCount;
            this.sizeBytes = sizeBytes;
            this.updatedAt = updatedAt;
            this.encryptionMode = encryptionMode;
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

        private static String safe(String s) {
            return s == null ? "" : s.replace('\t', ' ').replace('\n', ' ');
        }
    }

    private final Context appContext;
    private final SharedPreferences prefs;
    private final GoogleDriveCloudClient drive;

    CloudSyncManager(Context context) {
        this.appContext = context.getApplicationContext();
        this.prefs = appContext.getSharedPreferences(PREFS, Context.MODE_PRIVATE);
        this.drive = new GoogleDriveCloudClient(appContext);
    }

    GoogleDriveCloudClient drive() { return drive; }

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

    private String stateKey(String titleId, String profileId, String language) {
        GoogleDriveCloudClient.AccountInfo acc = drive.currentAccount();
        String accountScope = acc != null ? CloudSavePackager.sanitizeKey(acc.key()) : "none";
        return "sync." + accountScope + "." + cloudFileName(titleId, profileId, language);
    }

    long lastSyncTime(String titleId, String profileId, String language) {
        return prefs.getLong(stateKey(titleId, profileId, language) + ".time", 0L);
    }

    private String lastSyncedTreeHash(String titleId, String profileId, String language) {
        return prefs.getString(stateKey(titleId, profileId, language) + ".hash", "");
    }

    private String cachedRemoteFileId(String titleId, String profileId, String language) {
        return prefs.getString(stateKey(titleId, profileId, language) + ".fileId", "");
    }

    private void recordSyncState(String titleId, String profileId, String language,
                                 String treeHash, String remoteFileId) {
        String k = stateKey(titleId, profileId, language);
        prefs.edit()
                .putString(k + ".hash", treeHash != null ? treeHash : "")
                .putString(k + ".fileId", remoteFileId != null ? remoteFileId : "")
                .putLong(k + ".time", System.currentTimeMillis())
                .apply();
    }

    private String accountStatePrefix() {
        GoogleDriveCloudClient.AccountInfo acc = drive.currentAccount();
        String accountScope = acc != null ? CloudSavePackager.sanitizeKey(acc.key()) : "none";
        return "sync." + accountScope + ".";
    }

    void clearSyncStateFor(String titleId, String profileId, String language) {
        clearSyncStateByFileName(cloudFileName(titleId, profileId, language));
    }

    void clearSyncStateByFileName(String fileName) {
        if (fileName == null || fileName.isEmpty()) return;
        String k = accountStatePrefix() + fileName;
        prefs.edit()
                .remove(k + ".hash")
                .remove(k + ".fileId")
                .remove(k + ".time")
                .apply();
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
        List<GoogleDriveCloudClient.RemoteFile> files = drive.listAppDataFiles();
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
            drive.deleteAppDataFile(item.fileId);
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
        return new RemoteBackupInfo(rf.id, rf.name, titleId, profileId, language, fileCount, rf.size, updatedAt, encMode);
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
        drive.signOut();
        clearPendingQueue();
        cancelScheduledJob();
    }

    void enqueuePending(PendingTarget target) {
        if (target == null) return;
        Set<String> set = new HashSet<>(prefs.getStringSet("pendingQueue", Collections.emptySet()));
        set.removeIf(raw -> {
            PendingTarget existing = PendingTarget.decode(raw);
            return existing != null && existing.gameId.equals(target.gameId) && existing.language.equals(target.language);
        });
        set.add(target.encode());
        prefs.edit().putStringSet("pendingQueue", set).apply();
        scheduleRetryJob();
    }

    void removePending(String gameId, String language) {
        Set<String> set = new HashSet<>(prefs.getStringSet("pendingQueue", Collections.emptySet()));
        boolean changed = set.removeIf(raw -> {
            PendingTarget existing = PendingTarget.decode(raw);
            return existing != null && existing.gameId.equals(gameId) && existing.language.equals(language);
        });
        if (changed) prefs.edit().putStringSet("pendingQueue", set).apply();
    }

    void clearPendingQueue() {
        prefs.edit().remove("pendingQueue").apply();
    }

    List<PendingTarget> pendingTargets() {
        Set<String> raw = prefs.getStringSet("pendingQueue", Collections.emptySet());
        List<PendingTarget> out = new ArrayList<>();
        for (String item : raw) {
            PendingTarget t = PendingTarget.decode(item);
            if (t != null) out.add(t);
        }
        return out;
    }

    int pendingCount() { return pendingTargets().size(); }

    void scheduleRetryJob() {
        if (!isEnabled() || !drive.isSignedIn()) return;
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
        JobScheduler scheduler = (JobScheduler) appContext.getSystemService(Context.JOB_SCHEDULER_SERVICE);
        if (scheduler != null) scheduler.cancel(JOB_ID);
    }

    /** Called after leaving a game (once native engine has flushed all saves). */
    SyncResult syncOnGameExit(String gameId, File savesDir, String titleId, GameProfile profile, String language) {
        if (!isEnabled() || !drive.isSignedIn() || schedule() == SCHEDULE_MANUAL) {
            return SyncResult.simple(Outcome.SKIPPED, "Auto-sync disabled", 0);
        }
        if (!isGameAutoSyncEnabled(gameId)) {
            return SyncResult.simple(Outcome.SKIPPED, "Game excluded from auto-sync", 0);
        }
        String profileId = profile != null ? profile.getId() : "";
        PendingTarget target = new PendingTarget(gameId, titleId, profileId, language, savesDir.getAbsolutePath());
        if (!isNetworkEligible()) {
            enqueuePending(target);
            return SyncResult.simple(Outcome.QUEUED_OFFLINE,
                    isWifiOnly() ? "wifi_only" : "offline", 0);
        }
        try {
            SyncResult res = syncTwoWay(savesDir, titleId, profile, language, savedPassphrase());
            if (res.outcome == Outcome.UPLOADED || res.outcome == Outcome.DOWNLOADED || res.outcome == Outcome.UP_TO_DATE) {
                removePending(gameId, language);
            }
            return res;
        } catch (IOException e) {
            ErrorKind kind = classifyError(e);
            if (isRetryableError(kind)) {
                enqueuePending(target);
                String code = kind == ErrorKind.SERVER_BUSY ? "busy"
                        : kind == ErrorKind.OFFLINE_WIFI_ONLY ? "wifi_only" : "network";
                return SyncResult.simple(Outcome.QUEUED_OFFLINE, code, 0);
            }
            return SyncResult.simple(Outcome.SKIPPED, e.getMessage(), 0);
        }
    }

    /** Checks if Google Drive has a newer save before launching a game (when schedule == ON_START_AND_EXIT). */
    SyncResult checkRemoteNewerBeforeLaunch(File savesDir, String titleId, GameProfile profile, String language)
            throws IOException {
        if (!isEnabled() || !drive.isSignedIn() || schedule() != SCHEDULE_ON_START_AND_EXIT || !isNetworkEligible()) {
            return SyncResult.simple(Outcome.SKIPPED, "", 0);
        }
        String profileId = profile != null ? profile.getId() : "";
        String fileName = cloudFileName(titleId, profileId, language);
        GoogleDriveCloudClient.RemoteFile remote = drive.findAppDataFile(fileName);
        if (remote == null) return SyncResult.simple(Outcome.UP_TO_DATE, "", 0);
        CloudSavePackager.Snapshot local = CloudSavePackager.scanLocal(savesDir, titleId, profile, language);
        String remoteHash = remote.prop("treeHash");
        String baseHash = lastSyncedTreeHash(titleId, profileId, language);
        boolean remoteChanged = !remoteHash.isEmpty() && !remoteHash.equals(baseHash) && !remoteHash.equals(local.treeHash);
        if (!remoteChanged) return SyncResult.simple(Outcome.UP_TO_DATE, "", local.files.size());
        return new SyncResult(Outcome.CONFLICT, "Newer cloud save available",
                local.files.size(), local.updatedAt, remote.propLong("updatedAt", 0L),
                local.files.size(), (int) remote.propLong("fileCount", 0L),
                (int) remote.propLong("encMode", CloudSaveCrypto.MODE_AUTO));
    }

    /** Two-way sync comparing local treeHash, lastSyncedTreeHash (per account), and remote treeHash. */
    SyncResult syncTwoWay(File savesDir, String titleId, GameProfile profile, String language,
                          char[] passphraseOverride) throws IOException {
        requireReadyForNetwork();
        String profileId = profile != null ? profile.getId() : "";
        String fileName = cloudFileName(titleId, profileId, language);
        CloudSavePackager.Snapshot local = CloudSavePackager.scanLocal(savesDir, titleId, profile, language);
        GoogleDriveCloudClient.RemoteFile remote = drive.findAppDataFile(fileName);
        String baseHash = lastSyncedTreeHash(titleId, profileId, language);

        if (remote == null) {
            if (local.isEmpty()) return SyncResult.simple(Outcome.UP_TO_DATE, "No local or cloud saves yet.", 0);
            return uploadForce(savesDir, titleId, profile, language, passphraseOverride);
        }

        String remoteHash = remote.prop("treeHash");
        if (!local.isEmpty() && !remoteHash.isEmpty() && local.treeHash.equals(remoteHash)) {
            recordSyncState(titleId, profileId, language, local.treeHash, remote.id);
            return SyncResult.simple(Outcome.UP_TO_DATE, "Already up to date.", local.files.size());
        }
        if (local.isEmpty()) {
            return downloadForce(savesDir, titleId, profile, language, passphraseOverride, false);
        }

        boolean localChanged = baseHash.isEmpty() || !local.treeHash.equals(baseHash);
        boolean remoteChanged = baseHash.isEmpty() || remoteHash.isEmpty() || !remoteHash.equals(baseHash);

        if (localChanged && !remoteChanged) {
            return uploadForce(savesDir, titleId, profile, language, passphraseOverride);
        }
        if (!localChanged && remoteChanged) {
            return downloadForce(savesDir, titleId, profile, language, passphraseOverride, true);
        }
        return new SyncResult(
                Outcome.CONFLICT,
                "Both local and cloud saves have changes.",
                local.files.size(),
                local.updatedAt,
                remote.propLong("updatedAt", 0L),
                local.files.size(),
                (int) remote.propLong("fileCount", 0L),
                (int) remote.propLong("encMode", CloudSaveCrypto.MODE_AUTO));
    }

    /** Forces Local -> Cloud upload (packs all saves + *.preview.bmp and encrypts). */
    SyncResult uploadForce(File savesDir, String titleId, GameProfile profile, String language,
                           char[] passphraseOverride) throws IOException {
        requireReadyForNetwork();
        String profileId = profile != null ? profile.getId() : "";
        String fileName = cloudFileName(titleId, profileId, language);
        int mode = encryptionMode();
        char[] pass = passphraseOverride != null ? passphraseOverride : savedPassphrase();
        CloudSavePackager.PackedArchive packed = CloudSavePackager.packEncrypted(
                savesDir, titleId, profile, language, mode, pass);

        GoogleDriveCloudClient.RemoteFile existing = drive.findAppDataFile(fileName);
        String existingId = existing != null ? existing.id : cachedRemoteFileId(titleId, profileId, language);
        if (existing == null) existingId = null;

        Map<String, String> props = new HashMap<>();
        props.put("titleId", packed.snapshot.titleId);
        props.put("profileId", packed.snapshot.profileId);
        props.put("language", packed.snapshot.language);
        props.put("treeHash", packed.snapshot.treeHash);
        props.put("updatedAt", Long.toString(packed.snapshot.updatedAt));
        props.put("fileCount", Integer.toString(packed.snapshot.files.size()));
        props.put("encMode", Integer.toString(packed.encryptionMode));

        GoogleDriveCloudClient.RemoteFile uploaded = drive.uploadAppDataFile(
                existingId, fileName, packed.encryptedBytes, props);
        recordSyncState(titleId, profileId, language, packed.snapshot.treeHash,
                uploaded != null ? uploaded.id : existingId);
        return SyncResult.simple(Outcome.UPLOADED,
                "Uploaded " + packed.snapshot.files.size() + " save files to Google Drive.",
                packed.snapshot.files.size());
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

    /** Forces Cloud -> Local download (always creates a local safety backup first). */
    SyncResult downloadForce(File savesDir, String titleId, GameProfile profile, String language,
                             char[] passphraseOverride, boolean mergeReadLines) throws IOException {
        requireReadyForNetwork();
        String profileId = profile != null ? profile.getId() : "";
        String fileName = cloudFileName(titleId, profileId, language);
        GoogleDriveCloudClient.RemoteFile remote = drive.findAppDataFile(fileName);
        if (remote == null) {
            List<RemoteBackupInfo> alternates = findMatchingBackupsAnyLanguage(titleId, profile);
            throw new NoExactBackupException(alternates);
        }
        return restoreRemoteFile(remote.id, savesDir, titleId, profile, language,
                passphraseOverride, mergeReadLines, false);
    }

    /** Downloads a specific cloud backup (including cross-language restore) into the target game's save folder. */
    SyncResult downloadSpecificBackup(RemoteBackupInfo backup, File savesDir, String titleId,
                                      GameProfile profile, String targetLanguage,
                                      char[] passphraseOverride, boolean mergeReadLines) throws IOException {
        requireReadyForNetwork();
        if (backup == null || backup.fileId == null || backup.fileId.isEmpty()) {
            throw new IOException("Selected cloud backup is unavailable.");
        }
        boolean crossLanguage = targetLanguage != null && !targetLanguage.isEmpty()
                && !backup.language.isEmpty() && !targetLanguage.equalsIgnoreCase(backup.language);
        return restoreRemoteFile(backup.fileId, savesDir, titleId, profile, targetLanguage,
                passphraseOverride, mergeReadLines, crossLanguage);
    }

    private SyncResult restoreRemoteFile(String fileId, File savesDir, String titleId, GameProfile profile,
                                         String targetLanguage, char[] passphraseOverride,
                                         boolean mergeReadLines, boolean allowDifferentLanguage) throws IOException {
        String profileId = profile != null ? profile.getId() : "";
        byte[] encrypted = drive.downloadFile(fileId);
        char[] pass = passphraseOverride != null ? passphraseOverride : savedPassphrase();
        CloudSavePackager.UnpackedArchive unpacked = CloudSavePackager.unpackEncrypted(encrypted, pass);
        CloudSavePackager.validateTarget(unpacked.snapshot, titleId, profile, targetLanguage, allowDifferentLanguage);

        File backupRoot = new File(appContext.getFilesDir(), "cloud_backups");
        CloudSavePackager.backupLocalBeforeRestore(savesDir, backupRoot, titleId + "_" + targetLanguage, profile);
        int count = CloudSavePackager.applyUnpacked(unpacked, savesDir, profile, mergeReadLines);
        CloudSavePackager.Snapshot after = CloudSavePackager.scanLocal(savesDir, titleId, profile, targetLanguage);
        if (!allowDifferentLanguage) {
            recordSyncState(titleId, profileId, targetLanguage, after.treeHash, fileId);
        }
        return SyncResult.simple(Outcome.DOWNLOADED,
                "Downloaded " + count + " save files from Google Drive.", count);
    }

    /** Drains queued offline sync items when network is available. Returns count synced. */
    int drainPendingQueue() {
        if (!isEnabled() || !drive.isSignedIn() || !isNetworkEligible()) return 0;
        List<PendingTarget> items = pendingTargets();
        int synced = 0;
        for (PendingTarget target : items) {
            File dir = new File(target.savesDirPath);
            GameProfile profile = GameProfileRegistry.getProfileById(target.profileId);
            try {
                SyncResult res = syncTwoWay(dir, target.titleId, profile, target.language, savedPassphrase());
                if (res.outcome == Outcome.UPLOADED || res.outcome == Outcome.DOWNLOADED
                        || res.outcome == Outcome.UP_TO_DATE) {
                    removePending(target.gameId, target.language);
                    synced++;
                }
            } catch (IOException ignored) {
                // Keep in queue for next network retry.
            }
        }
        return synced;
    }

    private void requireReadyForNetwork() throws IOException {
        if (!drive.isSignedIn()) throw new IOException("Not signed in to Google Drive.");
        if (!isNetworkEligible()) {
            throw new OfflineException(isWifiOnly());
        }
    }
}
