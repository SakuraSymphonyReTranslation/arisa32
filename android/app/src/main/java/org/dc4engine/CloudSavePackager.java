package org.dc4engine;

import java.io.*;
import java.nio.charset.StandardCharsets;
import java.security.MessageDigest;
import java.util.*;
import java.util.zip.*;
import org.dc4engine.profile.DalSegnoProfile;
import org.dc4engine.profile.GameProfile;
import org.dc4engine.profile.GenericCircusProfile;

/**
 * Packages, hashes, encrypts, and safely restores Arisa32 save folders
 * (including native *.dat, *.dat.arisa, *.preview.bmp, system.dat, and read-lines.txt)
 * for two-way cloud synchronization.
 */
final class CloudSavePackager {
    private static final String MANIFEST_ENTRY = "cloud-manifest.properties";
    private static final String FORMAT = "arisa32-cloud-1";
    private static final long MAX_FILE = 64L * 1024 * 1024;

    static final class FileMeta {
        final String name;
        final String sha256;
        final long size;
        final long modified;

        FileMeta(String name, String sha256, long size, long modified) {
            this.name = name;
            this.sha256 = sha256;
            this.size = size;
            this.modified = modified;
        }
    }

    static final class Snapshot {
        final String titleId;
        final String profileId;
        final String language;
        final String origin;
        final long updatedAt;
        final String treeHash;
        final Map<String, FileMeta> files;

        Snapshot(String titleId, String profileId, String language, long updatedAt,
                 String treeHash, Map<String, FileMeta> files) {
            this(titleId, profileId, language, updatedAt, treeHash, files, CloudSaveTarget.UNKNOWN);
        }

        Snapshot(String titleId, String profileId, String language, long updatedAt,
                 String treeHash, Map<String, FileMeta> files, String origin) {
            this.titleId = titleId;
            this.profileId = profileId;
            this.language = language;
            this.origin = CloudSaveTarget.normalizeOrigin(origin);
            this.updatedAt = updatedAt;
            this.treeHash = treeHash;
            this.files = files;
        }

        boolean isEmpty() { return files.isEmpty(); }
    }

    static final class PackedArchive {
        final Snapshot snapshot;
        final byte[] encryptedBytes;
        final int encryptionMode;

        PackedArchive(Snapshot snapshot, byte[] encryptedBytes, int encryptionMode) {
            this.snapshot = snapshot;
            this.encryptedBytes = encryptedBytes;
            this.encryptionMode = encryptionMode;
        }
    }

    static final class UnpackedArchive {
        final Snapshot snapshot;
        final Map<String, byte[]> payloads;

        UnpackedArchive(Snapshot snapshot, Map<String, byte[]> payloads) {
            this.snapshot = snapshot;
            this.payloads = payloads;
        }
    }

    static boolean isCloudSaveFile(String name, GameProfile profile) {
        if (!SaveArchive.isSaveFile(name)) return false;
        String lower = name.toLowerCase(Locale.ROOT);
        if (lower.startsWith(".")) return false;
        if (profile != null && DalSegnoProfile.isFamily(profile.getId())) {
            String edition = DalSegnoProfile.nativeSaveEdition(name);
            if (edition != null) return profile.getId().equals(edition);
        }
        return true;
    }

    static List<File> listSaveFiles(File savesDir, GameProfile profile) {
        SaveArchive.recover(savesDir);
        File[] raw = savesDir != null ? savesDir.listFiles() : null;
        List<File> out = new ArrayList<>();
        if (raw == null) return out;
        for (File f : raw) {
            if (f.isFile() && f.length() <= MAX_FILE && isCloudSaveFile(f.getName(), profile)) {
                out.add(f);
            }
        }
        out.sort(Comparator.comparing(File::getName));
        return out;
    }

    /**
     * Cleanly deletes local save files inside a save directory while respecting Dal Segno
     * edition boundaries and refusing to touch game asset roots (AdvData/MES/GRP).
     */
    static int deleteLocalSaveFiles(File savesDir, GameProfile profile) {
        if (savesDir == null || !savesDir.isDirectory() || looksLikeGameDataDir(savesDir)) return 0;
        SaveArchive.recover(savesDir);
        File[] raw = savesDir.listFiles();
        if (raw == null) return 0;
        int deleted = 0;
        for (File f : raw) {
            if (f.isDirectory() && f.getName().startsWith(".save-import-")) {
                SaveArchive.removeTree(f);
                continue;
            }
            if (!f.isFile()) continue;
            String name = f.getName();
            if (isCloudSaveFile(name, profile) || isSaveHousekeepingFile(name)) {
                if (f.delete()) deleted++;
            }
        }
        return deleted;
    }

    private static boolean isSaveHousekeepingFile(String name) {
        String lower = name.toLowerCase(Locale.ROOT);
        return (lower.startsWith(".arisa32-pause-") && lower.endsWith(".dc4save"))
                || (lower.startsWith("pause-") && lower.endsWith(".dc4save"))
                || (lower.startsWith(".cloud-restore-") && lower.endsWith(".tmp"))
                || (lower.startsWith(".save-import-") && lower.endsWith(".tmp"));
    }

    private static boolean looksLikeGameDataDir(File dir) {
        String name = dir.getName().toLowerCase(Locale.ROOT);
        if ("advdata".equals(name)) return true;
        return hasChildDirIgnoreCase(dir, "mes") || hasChildDirIgnoreCase(dir, "grp");
    }

    private static boolean hasChildDirIgnoreCase(File dir, String target) {
        File[] children = dir.listFiles();
        if (children == null) return false;
        for (File c : children) {
            if (c.isDirectory() && target.equalsIgnoreCase(c.getName())) return true;
        }
        return false;
    }

    static Snapshot scanLocal(File savesDir, String titleId, GameProfile profile, String language) throws IOException {
        List<File> files = listSaveFiles(savesDir, profile);
        Map<String, FileMeta> metas = new LinkedHashMap<>();
        long latestMod = 0L;
        for (File f : files) {
            String hash = sha256File(f);
            long mod = f.lastModified();
            if (mod > latestMod) latestMod = mod;
            metas.put(f.getName(), new FileMeta(f.getName(), hash, f.length(), mod));
        }
        String profileId = profile != null ? profile.getId() : GenericCircusProfile.ID;
        String treeHash = computeTreeHash(metas);
        return new Snapshot(
                titleId != null ? titleId : "",
                profileId,
                language != null ? language : "jp",
                latestMod > 0 ? latestMod : System.currentTimeMillis(),
                treeHash,
                metas);
    }

    static PackedArchive packEncrypted(File savesDir, String titleId, GameProfile profile,
                                       String language, int encryptionMode, char[] passphrase) throws IOException {
        return packEncrypted(savesDir, titleId, profile, language, encryptionMode, passphrase, CloudSaveTarget.UNKNOWN);
    }

    static PackedArchive packEncrypted(File savesDir, String titleId, GameProfile profile,
                                       String language, int encryptionMode, char[] passphrase, String origin) throws IOException {
        List<File> files = listSaveFiles(savesDir, profile);
        if (files.isEmpty()) {
            throw new IOException("No save files found in this game folder to upload.");
        }
        Snapshot scanned = scanLocal(savesDir, titleId, profile, language);
        Snapshot snapshot = new Snapshot(scanned.titleId, scanned.profileId, scanned.language,
                scanned.updatedAt, scanned.treeHash, scanned.files, origin);
        ByteArrayOutputStream zipBytes = new ByteArrayOutputStream(65536);
        try (ZipOutputStream zip = new ZipOutputStream(new BufferedOutputStream(zipBytes))) {
            zip.setLevel(Deflater.DEFAULT_COMPRESSION);
            Properties props = new Properties();
            props.setProperty("format", FORMAT);
            props.setProperty("titleId", snapshot.titleId);
            props.setProperty("profileId", snapshot.profileId);
            props.setProperty("language", snapshot.language);
            props.setProperty("origin", snapshot.origin);
            props.setProperty("updatedAt", Long.toString(snapshot.updatedAt));
            props.setProperty("treeHash", snapshot.treeHash);
            props.setProperty("fileCount", Integer.toString(snapshot.files.size()));
            for (FileMeta meta : snapshot.files.values()) {
                props.setProperty("sha." + meta.name, meta.sha256);
                props.setProperty("mod." + meta.name, Long.toString(meta.modified));
            }
            zip.putNextEntry(new ZipEntry(MANIFEST_ENTRY));
            props.store(zip, "Arisa32 Cloud Save Manifest");
            zip.closeEntry();

            byte[] buf = new byte[65536];
            for (File f : files) {
                ZipEntry entry = new ZipEntry(f.getName());
                entry.setTime(f.lastModified());
                zip.putNextEntry(entry);
                try (InputStream in = new FileInputStream(f)) {
                    int n;
                    while ((n = in.read(buf)) > 0) zip.write(buf, 0, n);
                }
                zip.closeEntry();
            }
        }
        byte[] encrypted = CloudSaveCrypto.encrypt(zipBytes.toByteArray(), encryptionMode, passphrase);
        return new PackedArchive(snapshot, encrypted, encryptionMode);
    }

    static UnpackedArchive unpackEncrypted(byte[] encryptedBytes, char[] passphrase) throws IOException {
        byte[] plainZip = CloudSaveCrypto.decrypt(encryptedBytes, passphrase);
        Properties manifest = null;
        Map<String, byte[]> payloads = new LinkedHashMap<>();
        Map<String, Long> times = new HashMap<>();
        try (ZipInputStream zip = new ZipInputStream(new BufferedInputStream(new ByteArrayInputStream(plainZip)))) {
            ZipEntry entry;
            while ((entry = zip.getNextEntry()) != null) {
                if (entry.isDirectory()) { zip.closeEntry(); continue; }
                String name = new File(entry.getName().replace('\\', '/')).getName();
                if (MANIFEST_ENTRY.equals(name)) {
                    manifest = new Properties();
                    manifest.load(new InputStreamReader(zip, StandardCharsets.UTF_8));
                } else if (SaveArchive.isSaveFile(name)) {
                    payloads.put(name, readEntryBounded(zip, MAX_FILE));
                    times.put(name, entry.getTime());
                }
                zip.closeEntry();
            }
        }
        if (manifest == null || !FORMAT.equals(manifest.getProperty("format"))) {
            throw new IOException("Cloud save archive is missing a valid manifest.");
        }
        Map<String, FileMeta> metas = new LinkedHashMap<>();
        for (Map.Entry<String, byte[]> e : payloads.entrySet()) {
            String name = e.getKey();
            byte[] data = e.getValue();
            String sha = CloudSaveCrypto.sha256Hex(data);
            long mod = parseLong(manifest.getProperty("mod." + name), times.getOrDefault(name, 0L));
            metas.put(name, new FileMeta(name, sha, data.length, mod));
        }
        String treeHash = computeTreeHash(metas);
        Snapshot snapshot = new Snapshot(
                manifest.getProperty("titleId", ""),
                manifest.getProperty("profileId", GenericCircusProfile.ID),
                manifest.getProperty("language", "jp"),
                parseLong(manifest.getProperty("updatedAt"), System.currentTimeMillis()),
                treeHash,
                metas, manifest.getProperty("origin", CloudSaveTarget.UNKNOWN));
        return new UnpackedArchive(snapshot, payloads);
    }

    static void validateTarget(Snapshot remote, String expectedTitleId, GameProfile expectedProfile,
                               String expectedLanguage) throws IOException {
        validateTarget(remote, expectedTitleId, expectedProfile, expectedLanguage, false);
    }

    static void validateTarget(Snapshot remote, String expectedTitleId, GameProfile expectedProfile,
                               String expectedLanguage, boolean allowDifferentLanguage) throws IOException {
        if (remote == null) throw new IOException("Missing cloud save snapshot.");
        String expProfileId = expectedProfile != null ? expectedProfile.getId() : GenericCircusProfile.ID;
        if (!expProfileId.equals(remote.profileId) && !GenericCircusProfile.ID.equals(expProfileId)
                && !GenericCircusProfile.ID.equals(remote.profileId) && !remote.profileId.isEmpty()) {
            throw new IOException("Cloud backup belongs to a different game profile (" + remote.profileId + ").");
        }
        if (DalSegnoProfile.isFamily(expProfileId) || DalSegnoProfile.isFamily(remote.profileId)) {
            if (!expProfileId.equals(remote.profileId)) {
                throw new IOException("Cloud backup belongs to a different Dal Segno edition.");
            }
        }
        if (expectedTitleId != null && !expectedTitleId.isEmpty()
                && !remote.titleId.isEmpty() && !expectedTitleId.equals(remote.titleId)) {
            throw new IOException("Cloud backup belongs to a different title (" + remote.titleId + ").");
        }
        if (!allowDifferentLanguage && expectedLanguage != null && !expectedLanguage.isEmpty()
                && !remote.language.isEmpty() && !expectedLanguage.equals(remote.language)) {
            throw new IOException("Cloud backup belongs to a different language (" + remote.language + ").");
        }
    }

    /** Creates a local ZIP safety backup before overwriting saves during a cloud download. */
    static File backupLocalBeforeRestore(File savesDir, File backupRoot, String gameKey,
                                         GameProfile profile) throws IOException {
        List<File> files = listSaveFiles(savesDir, profile);
        if (files.isEmpty()) return null;
        if (!backupRoot.isDirectory() && !backupRoot.mkdirs()) {
            throw new IOException("Cannot create pre-restore backup folder.");
        }
        File dest = new File(backupRoot, sanitizeKey(gameKey) + "-pre-sync-backup.zip");
        File tmp = new File(backupRoot, sanitizeKey(gameKey) + "-pre-sync-backup.tmp");
        try (OutputStream out = new FileOutputStream(tmp)) {
            SaveArchive.write(out, savesDir, gameKey, null, true, null, profile);
        } catch (IOException e) {
            tmp.delete();
            throw e;
        }
        if (dest.exists()) dest.delete();
        if (!tmp.renameTo(dest)) {
            tmp.delete();
            throw new IOException("Cannot finalize local safety backup.");
        }
        return dest;
    }

    static int deleteSafetyBackup(File filesDir, CloudSaveTarget target) {
        File root = new File(filesDir, "cloud_backups");
        String key = sanitizeKey(CloudSyncManager.backupKey(target));
        int deleted = 0;
        for (String suffix : new String[]{"-pre-sync-backup.zip", "-pre-sync-backup.tmp"}) {
            File backup = new File(root, key + suffix);
            if (backup.isFile() && backup.delete()) deleted++;
        }
        return deleted;
    }

    static int applyUnpacked(UnpackedArchive archive, File savesDir, GameProfile profile,
                             boolean mergeReadLines) throws IOException {
        SaveArchive.recover(savesDir);
        Map<String, byte[]> payloads = new LinkedHashMap<>();
        Map<String, Long> times = new HashMap<>();
        for (Map.Entry<String, byte[]> entry : archive.payloads.entrySet()) {
            String name = entry.getKey();
            if (!isCloudSaveFile(name, profile)) continue;
            byte[] data = entry.getValue();
            File target = new File(savesDir, name);
            if (mergeReadLines && "read-lines.txt".equalsIgnoreCase(name) && target.isFile()) {
                data = mergeReadLinesBytes(readAllBytes(target), data);
            }
            payloads.put(name, data);
            FileMeta meta = archive.snapshot.files.get(name);
            if (meta != null && meta.modified > 0) times.put(name, meta.modified);
        }
        return SaveArchive.restorePayloads(payloads, times, savesDir, profile);
    }

    static byte[] mergeReadLinesBytes(byte[] localBytes, byte[] remoteBytes) {
        LinkedHashSet<String> lines = new LinkedHashSet<>();
        addLines(lines, localBytes);
        addLines(lines, remoteBytes);
        StringBuilder sb = new StringBuilder();
        for (String line : lines) sb.append(line).append('\n');
        return sb.toString().getBytes(StandardCharsets.UTF_8);
    }

    private static void addLines(Set<String> out, byte[] data) {
        if (data == null || data.length == 0) return;
        String text = new String(data, StandardCharsets.UTF_8);
        for (String raw : text.split("\n")) {
            String trimmed = raw.endsWith("\r") ? raw.substring(0, raw.length() - 1) : raw;
            if (!trimmed.isEmpty()) out.add(trimmed);
        }
    }

    static String computeTreeHash(Map<String, FileMeta> files) throws IOException {
        List<String> keys = new ArrayList<>(files.keySet());
        Collections.sort(keys);
        StringBuilder sb = new StringBuilder();
        for (String k : keys) {
            FileMeta m = files.get(k);
            sb.append(k).append(':').append(m.sha256).append('\n');
        }
        return CloudSaveCrypto.sha256Hex(CloudSaveCrypto.utf8(sb.toString()));
    }

    static String sanitizeKey(String raw) {
        return raw.replaceAll("[^a-zA-Z0-9._-]", "_");
    }

    private static byte[] readAllBytes(File file) throws IOException {
        try (InputStream in = new FileInputStream(file)) {
            return readEntryBounded(in, MAX_FILE);
        }
    }

    private static byte[] readEntryBounded(InputStream in, long limit) throws IOException {
        ByteArrayOutputStream out = new ByteArrayOutputStream();
        byte[] buf = new byte[65536];
        long total = 0;
        int n;
        while ((n = in.read(buf)) >= 0) {
            total += n;
            if (total > limit) throw new IOException("Cloud save file exceeds 64 MiB limit.");
            out.write(buf, 0, n);
        }
        return out.toByteArray();
    }

    private static String sha256File(File file) throws IOException {
        try {
            MessageDigest md = MessageDigest.getInstance("SHA-256");
            byte[] buf = new byte[65536];
            try (InputStream in = new FileInputStream(file)) {
                int n;
                while ((n = in.read(buf)) > 0) md.update(buf, 0, n);
            }
            byte[] hash = md.digest();
            StringBuilder sb = new StringBuilder(hash.length * 2);
            for (byte b : hash) {
                sb.append(Character.forDigit((b >>> 4) & 0xF, 16));
                sb.append(Character.forDigit(b & 0xF, 16));
            }
            return sb.toString();
        } catch (Exception e) {
            throw new IOException("Cannot hash save file: " + file.getName(), e);
        }
    }

    private static long parseLong(String text, long fallback) {
        if (text == null || text.isEmpty()) return fallback;
        try { return Long.parseLong(text.trim()); } catch (NumberFormatException ignored) { return fallback; }
    }
}
