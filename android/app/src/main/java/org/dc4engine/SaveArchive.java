package org.dc4engine;

import android.content.ContentResolver;
import android.database.Cursor;
import android.net.Uri;
import android.provider.DocumentsContract;
import java.io.*;
import java.util.*;
import java.util.zip.*;

/**
 * Universal save archiving and directory import/export for Arisa32.
 * Supports both Arisa32 portable saves (.dc4sav) and Circus PC saves (.dat)
 * without proprietary machine/game locks so saves can be freely shared.
 */
final class SaveArchive {
    interface Validator { void check(File save) throws IOException; }
    interface Progress { void update(String name, int completed, int total); }
    private static final long MAX_FILE = 64L * 1024 * 1024; // 64 MiB per save file

    static boolean isSaveFile(String name) {
        if (name == null || name.isEmpty() || name.contains("..") || name.indexOf('/') >= 0 || name.indexOf('\\') >= 0 || name.indexOf('\0') >= 0) return false;
        String lower = name.toLowerCase(Locale.ROOT);
        if (lower.matches("(?:dcpc|dc2pc|dc2sc|dc2ty|dc2fl|dc2dm|dc4|dc4phdl|dsao)[0-9]{2,3}\\.dat\\.(?:arisa|icon)")) return true;
        if (lower.endsWith(".dc4sav") || lower.endsWith(".dc4sav.png") || lower.endsWith(".dc4sav.txt")) return true;
        if (lower.equals("system-profile.dat") || lower.equals("read-lines.txt") || lower.equals("system.dat")) return true;
        if (lower.endsWith(".dat") || lower.endsWith(".png") || lower.endsWith(".txt")) {
            if (lower.startsWith("license") || lower.equals("readme.txt") || lower.startsWith("uinst")) return false;
            return true;
        }
        return false;
    }

    static void write(OutputStream output, File saves, String game, String content) throws IOException {
        write(output, saves, game, content, true, null);
    }

    static void write(OutputStream output, File saves, String game, String content,
                      boolean includeCompanions, Progress progress) throws IOException {
        recover(saves);
        File[] available = saves != null ? saves.listFiles() : null;
        List<File> files = new ArrayList<>();
        if (available != null) {
            for (File file : available) {
                if (!file.isFile() || !isSaveFile(file.getName())) continue;
                String lower = file.getName().toLowerCase(Locale.ROOT);
                if (!includeCompanions && (lower.endsWith(".dat.arisa") || lower.endsWith(".arisa.dat"))) continue;
                files.add(file);
            }
        }
        if (files.isEmpty()) throw new IOException("There are no saves in " + (saves != null ? saves.getName() : "") + " to export.");
        files.sort(Comparator.comparing(File::getName));

        try (ZipOutputStream zip = new ZipOutputStream(new BufferedOutputStream(output))) {
            Properties manifest = new Properties();
            manifest.setProperty("format", "arisa32-saves-1");
            if (game != null) manifest.setProperty("game", game);
            if (content != null) manifest.setProperty("content", content);
            manifest.setProperty("arisa_companions", String.valueOf(includeCompanions));
            manifest.setProperty("export_time", String.valueOf(System.currentTimeMillis()));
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

    static int importDirectory(File sourceDir, File saves) throws IOException {
        SaveImport imported = new SaveImport(saves);
        File selected = sourceDir;
        for (String sub : new String[]{"savedata", "Savedata", "SAVEDATA", "SaveData",
                "savegame", "Savegame", "SAVEGAME", "SaveGame"}) {
            File candidate = new File(sourceDir, sub);
            File[] files = candidate.listFiles();
            if (files == null || files.length == 0) continue;
            selected = candidate;
            break;
        }
        importFiles(selected, imported, true);
        if (selected != sourceDir) importFiles(sourceDir, imported, false);
        return imported.result("No save files found in " + sourceDir.getName());
    }

    private static void importFiles(File source, SaveImport imported, boolean replaceExisting) {
        File[] files = source.listFiles();
        if (files == null) return;
        for (File file : files) {
            if (!file.isFile() || file.length() == 0) continue;
            String name = file.getName();
            if (replaceExisting || !new File(imported.saves, name).exists()) {
                imported.copyFile(name, () -> new FileInputStream(file));
            }
        }
    }

    static int importTree(ContentResolver resolver, Uri treeUri, File directPath, File saves) throws IOException {
        if (directPath != null && directPath.isDirectory()) {
            try {
                return importDirectory(directPath, saves);
            } catch (IOException | SecurityException ignored) {
            }
        }

        SaveImport imported = new SaveImport(saves);
        List<SaveDocument> root = listDocuments(resolver, treeUri, DocumentsContract.getTreeDocumentId(treeUri));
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
        return imported.result("No save files found in the selected folder.");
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

    private interface SaveSource {
        InputStream open() throws IOException;
    }

    private static final class SaveImport {
        final File saves;
        private int count;
        private IOException failure;

        SaveImport(File saves) throws IOException {
            this.saves = saves;
            if (!saves.isDirectory() && !saves.mkdirs() && !saves.isDirectory()) {
                throw new IOException("Cannot access save folder: " + saves.getAbsolutePath());
            }
        }

        void copyFile(String name, SaveSource source) {
            if (!isSaveFile(name)) return;
            try (InputStream in = source.open()) {
                if (in != null && replaceSave(in, new File(saves, name), MAX_FILE)) count++;
            } catch (IOException | SecurityException error) {
                if (failure == null) failure = new IOException("Cannot import save: " + name, error);
            }
        }

        int result(String emptyMessage) throws IOException {
            if (count > 0) return count;
            if (failure != null) throw failure;
            throw new IOException(emptyMessage);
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
