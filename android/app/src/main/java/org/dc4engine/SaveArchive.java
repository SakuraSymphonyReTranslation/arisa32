package org.dc4engine;

import android.content.ContentResolver;
import android.database.Cursor;
import android.net.Uri;
import android.provider.DocumentsContract;
import java.io.*;
import java.util.*;
import java.util.zip.*;
import org.dc4engine.profile.DalSegnoProfile;
import org.dc4engine.profile.GameProfile;
import org.dc4engine.profile.GameProfileRegistry;
import org.dc4engine.profile.GenericCircusProfile;

/** A Bridge game ID already identifies the account, profile and base game. */
final class SaveArchive {
    interface Validator { void check(File save) throws IOException; }
    interface Progress { void update(String name, int completed, int total); }
    private static final long MAX_FILE = 64L * 1024 * 1024; // 64 MiB per save file
    private static final String FORMAT = "arisa32-saves-1";

    static final class RemoteBackupMismatch extends IOException {
        final boolean localTarget;
        RemoteBackupMismatch(boolean localTarget) {
            super(localTarget ? "Restore this backup from the Remote Play card for this game."
                    : "Choose a complete Remote Play backup for this account and game.");
            this.localTarget = localTarget;
        }
    }

    static boolean hasRemoteSaves(File folder, GameProfile profile) {
        File[] files = folder.listFiles();
        if (files == null) return false;
        for (File file : files) if (remoteSaveFile(file, profile)) return true;
        return false;
    }

    static boolean remoteSaveFile(File file, GameProfile profile) {
        return exportable(file, profile, true, true);
    }

    static String primaryName(String name, GameProfile profile) {
        if (name.endsWith(".arisa.dat")) return name.substring(0, name.length() - 10) + ".dat";
        for (String suffix : new String[]{".preview.bmp", ".preview.txt", ".png", ".txt", ".icon", ".arisa"}) {
            if (!name.endsWith(suffix)) continue;
            String stem = name.substring(0, name.length() - suffix.length());
            if (stem.endsWith(".dat") || stem.endsWith(".dc4sav")) return stem;
            if (profile.isNativeSaveFile(stem + ".dat")) return stem + ".dat";
            if (profile.isNativeSaveFile(stem + ".dc4sav")) return stem + ".dc4sav";
        }
        return name;
    }

    private static boolean exportable(File file, GameProfile profile, boolean remote, boolean companions) {
        String name = file.getName();
        if (!file.isFile() || !isSaveFile(name) || (remote && file.length() == 0)) return false;
        if (profile != null && DalSegnoProfile.isFamily(profile.getId()) && !isDalSegnoSave(name, profile)) return false;
        if (companions) return true;
        String lower = name.toLowerCase(Locale.ROOT);
        return !lower.endsWith(".dat.arisa") && !lower.endsWith(".arisa.dat");
    }

    static boolean isSaveFile(String name) {
        if (name == null || name.isEmpty() || name.contains("..") || name.indexOf('/') >= 0 || name.indexOf('\\') >= 0 || name.indexOf('\0') >= 0) return false;
        String lower = name.toLowerCase(Locale.ROOT);
        if (lower.endsWith(".dc4sav") || lower.endsWith(".dc4sav.png") || lower.endsWith(".dc4sav.txt")) return true;
        if (lower.endsWith(".preview.bmp") || lower.endsWith(".preview.txt") || lower.endsWith(".icon")) return true;
        if (lower.equals("system-profile.dat") || lower.equals("read-lines.txt")
                || lower.equals("system.dat") || lower.equals("system01.dat")) return true;
        if (lower.endsWith(".dat") || lower.endsWith(".png") || lower.endsWith(".txt")) {
            if (lower.startsWith("license") || lower.equals("readme.txt") || lower.startsWith("uinst")) return false;
            return true;
        }
        return GameProfileRegistry.nativeSaveProfileId(name) != null;
    }

    static void write(OutputStream output, File saves, String game, String content) throws IOException {
        write(output, saves, game, content, true, null);
    }

    static void write(OutputStream output, File saves, String game, String content,
                      boolean includeCompanions, Progress progress) throws IOException {
        write(output, saves, game, content, includeCompanions, progress, null);
    }

    static void write(OutputStream output, File saves, String game, String content,
                      boolean includeCompanions, Progress progress, GameProfile profile) throws IOException {
        boolean remote = GameLibrary.isRemoteId(game);
        recover(saves);
        File[] available = saves != null ? saves.listFiles() : null;
        List<File> files = new ArrayList<>();
        if (available != null) {
            for (File file : available) {
                if (exportable(file, profile, remote, includeCompanions)) files.add(file);
            }
        }
        if (files.isEmpty()) throw new IOException("There are no saves in " + (saves != null ? saves.getName() : "") + " to export.");
        files.sort(Comparator.comparing(File::getName));

        try (ZipOutputStream zip = new ZipOutputStream(new BufferedOutputStream(output))) {
            Properties manifest = createManifest(game, content, profile, includeCompanions, files.size());
            zip.putNextEntry(new ZipEntry("manifest.properties"));
            manifest.store(zip, "Arisa32 / ADV32 Save Archive");
            zip.closeEntry();

            byte[] buffer = new byte[65536];
            int completed = 0;
            for (File file : files) {
                if (progress != null) progress.update(file.getName(), completed, files.size());
                zip.putNextEntry(new ZipEntry(file.getName()));
                try (InputStream in = new FileInputStream(file)) {
                    int n;
                    while ((n = in.read(buffer)) > 0) {
                        zip.write(buffer, 0, n);
                    }
                }
                zip.closeEntry();
                completed++;
            }
        }
        if (progress != null) progress.update(null, files.size(), files.size());
    }

    private static Properties createManifest(String game, String content, GameProfile profile,
                                             boolean includeCompanions, int count) {
        Properties manifest = new Properties();
        manifest.setProperty("format", FORMAT);
        if (game != null) manifest.setProperty("game", game);
        if (content != null) manifest.setProperty("content", content);
        manifest.setProperty("file_count", Integer.toString(count));
        if (profile != null && !GenericCircusProfile.ID.equals(profile.getId())) {
            manifest.setProperty("profile", profile.getId());
        }
        if (profile != null && DalSegnoProfile.isFamily(profile.getId())) {
            manifest.setProperty("edition", profile.getId());
        }
        manifest.setProperty("arisa_companions", String.valueOf(includeCompanions));
        manifest.setProperty("export_time", String.valueOf(System.currentTimeMillis()));
        return manifest;
    }

    static int read(InputStream input, File saves, String game, String content) throws IOException {
        return read(input, saves, game, content, file -> {});
    }

    static int read(InputStream input, File saves, String game, String content, Validator validator) throws IOException {
        recover(saves);
        if (!saves.isDirectory() && !saves.mkdirs()) throw new IOException("Cannot create save folder: " + saves.getAbsolutePath());

        int count = 0;
        try (ZipInputStream zip = new ZipInputStream(new BufferedInputStream(input))) {
            ZipEntry entry;
            while ((entry = zip.getNextEntry()) != null) {
                String name = new File(entry.getName()).getName();
                if (!entry.isDirectory() && !name.equals("manifest.properties") && isSaveFile(name) &&
                        replaceSave(zip, new File(saves, name), Long.MAX_VALUE)) {
                    count++;
                }
                zip.closeEntry();
            }
        }
        if (count == 0) throw new IOException("The archive contains no valid save files.");
        return count;
    }

    static int readForProfile(InputStream input, File saves, String game, String content,
                              GameProfile profile) throws IOException {
        try (SaveImport imported = new SaveImport(saves, profile)) {
            Set<String> seen = new HashSet<>();
            Properties manifest = readArchive(input, imported, seen);
            if (manifest == null && imported.identifiesProfile()) {
                manifest = createManifest(game, content, profile, true, imported.count);
            }
            checkRemoteBackup(manifest, game, content, profile.getId(), imported.count);
            boolean identified = matchesProfile(manifest, game, profile.getId());
            return imported.result("The archive contains no valid save files.", identified,
                    GameLibrary.isRemoteId(game) ? seen : Collections.emptySet());
        }
    }

    private static Properties readArchive(InputStream input, SaveImport imported, Set<String> seen) throws IOException {
        File archive = File.createTempFile(".save-archive-", ".zip", imported.saves);
        try (InputStream source = input) {
            try (OutputStream output = new BufferedOutputStream(new FileOutputStream(archive))) {
                copy(source, output, Long.MAX_VALUE);
            }
            // The central directory detects truncation even after the last complete save entry.
            try (ZipFile complete = new ZipFile(archive);
                 ZipInputStream zip = new ZipInputStream(new BufferedInputStream(new FileInputStream(archive)))) {
                return readEntries(zip, imported, seen, complete.size());
            }
        } finally {
            if (!archive.delete() && archive.exists()) throw new IOException("Cannot remove the staged save archive.");
        }
    }

    private static Properties readEntries(ZipInputStream zip, SaveImport imported, Set<String> seen,
                                          int expectedEntries) throws IOException {
        Properties manifest = null;
        int entries = 0;
        ZipEntry entry;
        while ((entry = zip.getNextEntry()) != null) {
            entries++;
            if (entry.isDirectory()) continue;
            String name = new File(entry.getName().replace('\\', '/')).getName();
            if (name.equalsIgnoreCase("manifest.properties")) {
                if (manifest != null) throw new IOException("Duplicate save archive manifest.");
                manifest = readManifest(zip);
            } else if (imported.accepts(name)) {
                if (!seen.add(name.toLowerCase(Locale.ROOT))) throw new IOException("Duplicate save: " + name);
                imported.storeFile(name, zip);
            }
            zip.closeEntry();
        }
        if (entries != expectedEntries) throw new IOException("Incomplete save archive.");
        return manifest;
    }

    private static void checkRemoteBackup(Properties manifest, String game, String content, String profile,
                                          int count) throws RemoteBackupMismatch {
        if (!GameLibrary.isRemoteId(game)) {
            if (manifest != null && GameLibrary.isRemoteId(manifest.getProperty("game"))) throw new RemoteBackupMismatch(true);
            return;
        }
        if (manifest == null || !FORMAT.equals(manifest.getProperty("format")) || count == 0
                || !game.equals(manifest.getProperty("game")) || !profile.equals(manifest.getProperty("profile"))
                || !game.equals(content) || !matchesRemoteContent(game, manifest.getProperty("content"))) {
            throw new RemoteBackupMismatch(false);
        }
    }

    private static boolean matchesRemoteContent(String game, String content) {
        // v0.8.9 recorded the active language in the ZIP manifest.
        return game.equals(content) || (game + "/id").equals(content)
                || (game + "/en").equals(content) || (game + "/jp").equals(content);
    }

    private static Properties readManifest(InputStream input) throws IOException {
        ByteArrayOutputStream bytes = new ByteArrayOutputStream();
        copy(input, bytes, 64 * 1024);
        Properties manifest = new Properties();
        try {
            manifest.load(new ByteArrayInputStream(bytes.toByteArray()));
        } catch (IllegalArgumentException error) {
            throw new IOException("Invalid save archive manifest.", error);
        }
        return manifest;
    }

    private static boolean matchesProfile(Properties manifest, String game, String profileId) throws IOException {
        if (manifest == null || !FORMAT.equals(manifest.getProperty("format"))) return false;
        String edition = manifest.getProperty("edition");
        if (edition != null && DalSegnoProfile.isFamily(profileId) && !profileId.equals(edition)) {
            throw new IOException("The saves belong to a different Dal Segno edition.");
        }
        String declared = manifest.getProperty("profile");
        if ((edition != null && !DalSegnoProfile.isFamily(profileId)) || (declared != null && !profileId.equals(declared))) {
            throw new IOException("The archive belongs to a different game.");
        }
        return edition != null || (declared != null && !GenericCircusProfile.ID.equals(profileId))
                || (game != null && game.equals(manifest.getProperty("game")));
    }

    private static boolean isDalSegnoSave(String name, GameProfile profile) {
        String edition = DalSegnoProfile.nativeSaveEdition(name);
        if (edition != null) return DalSegnoProfile.matchesNativeSaveEdition(profile.getId(), edition);
        return !DalSegnoProfile.isBaseEdition(profile.getId()) || profile.isNativeSaveFile(name);
    }

    static int importDirectory(File sourceDir, File saves) throws IOException {
        return importDirectory(sourceDir, saves, null);
    }

    static int importDirectory(File sourceDir, File saves, GameProfile profile) throws IOException {
        try (SaveImport imported = new SaveImport(saves, profile)) {
            boolean baseEdition = profile != null && DalSegnoProfile.isBaseEdition(profile.getId());
            File selected = saveSubfolder(sourceDir);
            if (baseEdition && selected.equals(sourceDir)) {
                File[] dataDirs = sourceDir.listFiles(file -> file.isDirectory() && file.getName().equalsIgnoreCase("AdvData"));
                if (dataDirs != null && dataDirs.length > 0) {
                    File nested = saveSubfolder(dataDirs[0]);
                    if (!nested.equals(dataDirs[0])) selected = nested;
                }
            }
            importFiles(selected, imported, true);
            if (!selected.equals(sourceDir) && !baseEdition) importFiles(sourceDir, imported, false);
            return imported.result("No save files found in " + sourceDir.getName(), !baseEdition);
        }
    }

    private static File saveSubfolder(File base) {
        for (String sub : new String[]{"savedata", "Savedata", "SAVEDATA", "SaveData",
                "savegame", "Savegame", "SAVEGAME", "SaveGame"}) {
            File candidate = new File(base, sub);
            String[] files = candidate.list();
            if (files != null && files.length != 0) return candidate;
        }
        return base;
    }

    private static void importFiles(File source, SaveImport imported, boolean replaceExisting) {
        File[] files = source.listFiles();
        if (files == null) return;
        for (File file : files) {
            if (!file.isFile() || file.length() == 0) continue;
            String name = file.getName();
            if (replaceExisting || !imported.hasExisting(name)) {
                imported.copyFile(name, () -> new FileInputStream(file));
            }
        }
    }

    static int importTree(ContentResolver resolver, Uri treeUri, File directPath, File saves) throws IOException {
        return importTree(resolver, treeUri, directPath, saves, null);
    }

    static int importTree(ContentResolver resolver, Uri treeUri, File directPath, File saves,
                          GameProfile profile) throws IOException {
        if (directPath != null && directPath.isDirectory()) {
            try {
                return importDirectory(directPath, saves, profile);
            } catch (SaveGameMismatch error) {
                throw error;
            } catch (IOException | SecurityException ignored) {
            }
        }
        boolean baseEdition = profile != null && DalSegnoProfile.isBaseEdition(profile.getId());
        try (SaveImport imported = new SaveImport(saves, profile)) {
            List<SaveDocument> root = listDocuments(resolver, treeUri, DocumentsContract.getTreeDocumentId(treeUri));
            if (baseEdition) {
                List<SaveDocument> documents = dalSegnoSaveDocuments(resolver, treeUri, root);
                for (SaveDocument document : documents) {
                    if (!document.directory) importDocument(resolver, treeUri, document, imported);
                }
            } else {
                for (SaveDocument document : root) {
                    if (!document.directory) importDocument(resolver, treeUri, document, imported);
                }
                for (SaveDocument directory : root) {
                    if (!directory.directory) continue;
                    String name = directory.name.toLowerCase(Locale.ROOT);
                    if (isSaveFolder(name) || name.equals("advdata") || name.contains("dc4")) {
                        importSubfolder(resolver, treeUri, directory.id, imported, true);
                    }
                }
            }
            return imported.result("No save files found in the selected folder.", !baseEdition);
        }
    }

    private static List<SaveDocument> dalSegnoSaveDocuments(ContentResolver resolver, Uri tree,
                                                           List<SaveDocument> documents) {
        List<SaveDocument> savedata = savedataDocuments(resolver, tree, documents);
        if (!savedata.isEmpty()) return savedata;
        for (SaveDocument document : documents) {
            if (!document.directory || !document.name.equalsIgnoreCase("AdvData")) continue;
            savedata = savedataDocuments(resolver, tree, listDocuments(resolver, tree, document.id));
            if (!savedata.isEmpty()) return savedata;
        }
        return documents;
    }

    private static List<SaveDocument> savedataDocuments(ContentResolver resolver, Uri tree,
                                                        List<SaveDocument> documents) {
        for (SaveDocument document : documents) {
            if (!document.directory || !isSaveFolder(document.name.toLowerCase(Locale.ROOT))) continue;
            List<SaveDocument> found = listDocuments(resolver, tree, document.id);
            if (!found.isEmpty()) return found;
        }
        return Collections.emptyList();
    }

    private static void importSubfolder(ContentResolver resolver, Uri treeUri, String id,
                                        SaveImport imported, boolean includeNestedSaves) {
        List<SaveDocument> documents = listDocuments(resolver, treeUri, id);
        for (SaveDocument document : documents) {
            if (!document.directory) importDocument(resolver, treeUri, document, imported);
        }
        if (!includeNestedSaves) return;
        for (SaveDocument directory : documents) {
            if (!directory.directory) continue;
            if (isSaveFolder(directory.name.toLowerCase(Locale.ROOT))) {
                importSubfolder(resolver, treeUri, directory.id, imported, false);
            }
        }
    }

    private static boolean isSaveFolder(String name) {
        return name.equals("savedata") || name.equals("savegame");
    }

    private static List<SaveDocument> listDocuments(ContentResolver resolver, Uri tree, String parentId) {
        String[] projection = {DocumentsContract.Document.COLUMN_DOCUMENT_ID,
                DocumentsContract.Document.COLUMN_DISPLAY_NAME, DocumentsContract.Document.COLUMN_MIME_TYPE};
        Uri children = DocumentsContract.buildChildDocumentsUriUsingTree(tree, parentId);
        List<SaveDocument> documents = new ArrayList<>();
        try (Cursor cursor = resolver.query(children, projection, null, null, null)) {
            if (cursor == null) return documents;
            while (cursor.moveToNext()) {
                String id = cursor.getString(0);
                String name = cursor.getString(1);
                if (id == null || id.isEmpty() || name == null || name.isEmpty()) continue;
                boolean directory = DocumentsContract.Document.MIME_TYPE_DIR.equals(cursor.getString(2));
                documents.add(new SaveDocument(id, name, directory));
            }
        }
        return documents;
    }

    private static void importDocument(ContentResolver resolver, Uri tree, SaveDocument document,
                                       SaveImport imported) {
        imported.copyFile(document.name, () ->
                resolver.openInputStream(DocumentsContract.buildDocumentUriUsingTree(tree, document.id)));
    }

    private static final class SaveDocument {
        final String id;
        final String name;
        final boolean directory;

        SaveDocument(String id, String name, boolean directory) {
            this.id = id;
            this.name = name;
            this.directory = directory;
        }
    }

    private static final class SaveGameMismatch extends IOException {
        SaveGameMismatch(String filename, boolean differentDalSegnoEdition) {
            super("The save belongs to " + (differentDalSegnoEdition ? "a different Dal Segno edition" : "a different game")
                    + " (" + filename + ").");
        }
    }

    private interface SaveSource {
        InputStream open() throws IOException;
    }

    static void installMissing(List<File> files, File destination, GameProfile profile) throws IOException {
        try (SaveImport imported = new SaveImport(destination, profile)) {
            Map<File, File> pending = new LinkedHashMap<>();
            for (File file : files) {
                File target = new File(destination, file.getName());
                File staged = new File(imported.saves, file.getName());
                try (InputStream input = new FileInputStream(file)) {
                    imported.storeFile(file.getName(), input);
                }
                if (staged.length() != file.length()) throw new IOException("Incomplete save: " + file.getName());
                // Some removable storage providers do not allow setting timestamps.
                staged.setLastModified(file.lastModified());
                pending.put(staged, target);
            }
            for (File file : pending.values()) if (file.exists()) throw new IOException("Save already exists: " + file.getName());
            imported.install(pending, Collections.emptyList());
        }
    }

    static int restorePayloads(Map<String, byte[]> payloads, Map<String, Long> times, File destination,
                               GameProfile profile) throws IOException {
        Set<String> names = new HashSet<>();
        try (SaveImport imported = new SaveImport(destination, profile)) {
            for (Map.Entry<String, byte[]> entry : payloads.entrySet()) {
                String name = entry.getKey();
                if (!new File(name).getName().equals(name) || name.indexOf('\\') >= 0) {
                    throw new IOException("Invalid cloud save filename.");
                }
                if (!imported.accepts(name)) continue;
                if (!names.add(name.toLowerCase(Locale.ROOT))) throw new IOException("Duplicate cloud save filename.");
                imported.storeFile(name, new ByteArrayInputStream(entry.getValue()));
                Long modified = times.get(name);
                if (modified != null && modified > 0) new File(imported.saves, name).setLastModified(modified);
            }
            return imported.result("No matching saves in the cloud backup.", true, names);
        }
    }

    private static final class SaveImport implements AutoCloseable {
        final File saves;
        private final File destination;
        private final GameProfile profile;
        private int count;
        private IOException failure;
        private boolean matchedFilename;
        private boolean retainStaging;

        SaveImport(File destination, GameProfile profile) throws IOException {
            this.destination = destination;
            this.profile = profile;
            if (profile != null) recover(destination);
            if (!destination.isDirectory() && !destination.mkdirs() && !destination.isDirectory()) {
                throw new IOException("Cannot access save folder: " + destination.getAbsolutePath());
            }
            saves = profile == null ? destination : new File(destination, ".save-import-" + UUID.randomUUID());
            if (profile != null && !saves.mkdir()) throw new IOException("Cannot stage the save import.");
        }

        boolean accepts(String name) throws IOException {
            if (!isSaveFile(name)) return false;
            if (profile == null) return true;
            String detected = GameProfileRegistry.nativeSaveProfileId(name);
            boolean dalSegno = DalSegnoProfile.isFamily(profile.getId());
            if (detected != null && !DalSegnoProfile.matchesNativeSaveEdition(profile.getId(), detected)) {
                throw new SaveGameMismatch(name, dalSegno && DalSegnoProfile.isFamily(detected));
            }
            return !dalSegno || isDalSegnoSave(name, profile);
        }

        boolean hasExisting(String name) {
            return new File(saves, name).exists() || new File(destination, name).exists();
        }

        void storeFile(String name, InputStream in) throws IOException {
            if (!replaceSave(in, new File(saves, name), MAX_FILE)) return;
            count++;
            if (profile != null && name.toLowerCase(Locale.ROOT).endsWith(".dat") &&
                    DalSegnoProfile.matchesNativeSaveEdition(
                            profile.getId(), GameProfileRegistry.nativeSaveProfileId(name))) matchedFilename = true;
        }

        void copyFile(String name, SaveSource source) {
            try {
                if (!accepts(name)) return;
                try (InputStream in = source.open()) {
                    if (in == null) throw new IOException("The document provider returned no data stream.");
                    storeFile(name, in);
                }
            } catch (SaveGameMismatch error) {
                failure = error;
            } catch (IOException | SecurityException error) {
                if (failure == null) failure = new IOException("Cannot import save: " + name, error);
            }
        }

        boolean identifiesProfile() throws IOException {
            if (profile == null) return false;
            if (matchedFilename) return true;
            File[] staged = saves.listFiles();
            if (staged == null) throw new IOException("Cannot read the staged saves.");
            boolean compatible = false;
            for (File file : staged) {
                Set<String> candidates = GameProfileRegistry.nativeSystemProfileIds(file);
                if (candidates.isEmpty()) continue;
                if (!candidates.contains(profile.getId())) throw new SaveGameMismatch(file.getName(), false);
                compatible = true;
            }
            return compatible;
        }

        int result(String emptyMessage, boolean allowUnidentified) throws IOException {
            return result(emptyMessage, allowUnidentified, Collections.emptySet());
        }

        int result(String emptyMessage, boolean allowUnidentified, Set<String> remoteFiles) throws IOException {
            if (failure != null && (profile != null || count == 0)) throw failure;
            if (count == 0) throw new IOException(emptyMessage);
            if (profile == null) return count;
            if (!identifiesProfile() && !allowUnidentified) {
                if (DalSegnoProfile.isBaseEdition(profile.getId())) {
                    throw new IOException("Cannot identify the Dal Segno edition. Include a native save from this edition.");
                }
                throw new IOException("Cannot identify the game for this archive. Include a native save from the selected game.");
            }
            File[] staged = saves.listFiles();
            if (staged == null) throw new IOException("Cannot read the staged saves.");
            File[] existing = destination.listFiles();
            if (existing == null) throw new IOException("Cannot read the save folder.");
            Map<String, File> targets = new HashMap<>();
            for (File file : existing) targets.put(file.getName().toLowerCase(Locale.ROOT), file);
            Map<File, File> pending = new LinkedHashMap<>();
            for (File file : staged) {
                File target = targets.get(file.getName().toLowerCase(Locale.ROOT));
                if (target == null) target = new File(destination, file.getName());
                if (target.isDirectory()) throw new IOException("Cannot replace save: " + file.getName());
                pending.put(file, target);
            }
            List<File> obsolete = new ArrayList<>();
            for (Map.Entry<String, File> current : targets.entrySet()) {
                String name = current.getKey();
                if (remoteFiles.isEmpty() || remoteFiles.contains(name) || !current.getValue().isFile()) continue;
                if (remoteFiles.contains(primaryName(name, profile))) obsolete.add(current.getValue());
            }
            install(pending, obsolete);
            return count;
        }

        private void install(Map<File, File> pending, List<File> obsolete) throws IOException {
            File backups = new File(saves, ".previous");
            if (!backups.mkdir()) throw new IOException("Cannot stage the existing saves.");
            List<File> changed = new ArrayList<>();
            try {
                // A restored slot must not keep a preview or state file from another point in the story.
                for (File file : obsolete) backup(file, backups, changed);
                for (Map.Entry<File, File> replacement : pending.entrySet()) {
                    File target = replacement.getValue();
                    backup(target, backups, changed);
                    if (!replacement.getKey().renameTo(target)) {
                        throw new IOException("Cannot replace save: " + target.getName());
                    }
                }
            } catch (IOException error) {
                Collections.reverse(changed);
                for (File target : changed) {
                    File backup = new File(backups, target.getName());
                    if ((target.exists() && !target.delete()) || (backup.exists() && !backup.renameTo(target))) {
                        retainStaging = true;
                        error.addSuppressed(new IOException("Cannot restore save: " + target.getName()));
                    }
                }
                if (retainStaging) throw new IOException("Could not restore all saves. Backups are in " + backups, error);
                throw error;
            }
        }

        private static void backup(File target, File backups, List<File> changed) throws IOException {
            if (target.exists() && !target.renameTo(new File(backups, target.getName()))) {
                throw new IOException("Cannot back up save: " + target.getName());
            }
            changed.add(target);
        }

        @Override public void close() {
            if (profile != null && !retainStaging) removeTree(saves);
        }
    }

    private static boolean replaceSave(InputStream in, File destination, long limit) throws IOException {
        File temp = File.createTempFile(".save-import-", ".tmp", destination.getParentFile());
        try {
            try (FileOutputStream out = new FileOutputStream(temp)) {
                if (copy(in, out, limit) == 0) return false;
                out.getFD().sync();
            }
            if (!temp.renameTo(destination)) {
                throw new IOException("Cannot replace save: " + destination.getName());
            }
            return true;
        } finally {
            temp.delete();
        }
    }

    static void recover(File saves) {
        if (saves == null) return;
        File backup = new File(saves.getParentFile(), saves.getName() + ".import-backup");
        if (!backup.exists()) return;
        if (!saves.exists()) {
            backup.renameTo(saves);
        } else {
            removeTree(backup);
        }
    }

    private static long copy(InputStream in, OutputStream out, long limit) throws IOException {
        long total = 0; byte[] bytes = new byte[65536]; int n;
        while ((n = in.read(bytes)) >= 0) {
            total += n;
            if (total > limit) throw new IOException("Save file exceeds size limit.");
            out.write(bytes, 0, n);
        }
        return total;
    }

    static void removeTree(File root) {
        if (root == null || !root.exists()) return;
        try { removeOwned(root, root.getCanonicalPath()); } catch (IOException ignored) { }
    }

    private static void removeOwned(File file, String root) throws IOException {
        String path = file.getCanonicalPath();
        if (!path.equals(root) && !path.startsWith(root + File.separator)) return;
        File[] children = file.listFiles(); if (children != null) for (File child : children) removeOwned(child, root);
        file.delete();
    }
}
