package org.dc4engine;

import android.app.Activity;
import android.net.Uri;
import android.os.Build;
import android.os.Environment;
import android.os.storage.StorageManager;
import android.os.storage.StorageVolume;
import android.provider.DocumentsContract;
import java.io.File;
import java.io.IOException;
import java.util.ArrayList;
import java.util.HashSet;
import java.util.List;
import java.util.Locale;
import org.dc4engine.Arisa32Activity.StorageLocation;

import static android.content.Context.STORAGE_SERVICE;
import static org.dc4engine.GameLibrary.probeDir;

final class StorageScannerController {
    interface Translations {
        String tr(String en, String id, String jp);
    }

    private final Activity activity;
    private final Translations translations;

    StorageScannerController(Activity activity, Translations translations) {
        this.activity = activity;
        this.translations = translations;
    }

    List<StorageLocation> getStorageLocations() {
        ArrayList<StorageLocation> list = new ArrayList<>();
        HashSet<String> seenPaths = new HashSet<>();

        // 1. Primary external storage (/storage/emulated/0)
        File primary = Environment.getExternalStorageDirectory();
        if (primary != null && primary.isDirectory()) {
            try {
                String cPath = primary.getCanonicalPath();
                seenPaths.add(cPath);
                list.add(new StorageLocation("primary", translations.tr("Internal Storage", "Penyimpanan Internal", "内部ストレージ"), primary, false, true));
            } catch (IOException ignored) {}
        }

        // 2. StorageManager (API 24+)
        try {
            StorageManager sm = (StorageManager) activity.getSystemService(STORAGE_SERVICE);
            if (sm != null && Build.VERSION.SDK_INT >= Build.VERSION_CODES.N) {
                List<StorageVolume> volumes = sm.getStorageVolumes();
                for (StorageVolume sv : volumes) {
                    File dir = null;
                    if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
                        dir = sv.getDirectory();
                    } else {
                        try {
                            java.lang.reflect.Method m = sv.getClass().getMethod("getPathFile");
                            dir = (File) m.invoke(sv);
                        } catch (Throwable ignored) {
                            try {
                                java.lang.reflect.Method m = sv.getClass().getMethod("getPath");
                                String p = (String) m.invoke(sv);
                                if (p != null) dir = new File(p);
                            } catch (Throwable ignored2) {}
                        }
                    }
                    if (dir != null && dir.isDirectory()) {
                        String cPath = dir.getCanonicalPath();
                        if (!seenPaths.contains(cPath)) {
                            seenPaths.add(cPath);
                            boolean removable = sv.isRemovable();
                            String desc = sv.getDescription(activity);
                            String label = (desc != null && !desc.isEmpty()) ? desc : (removable ? translations.tr("External Storage", "Penyimpanan Eksternal", "外部ストレージ") : translations.tr("Internal Storage", "Penyimpanan Internal", "内部ストレージ"));
                            list.add(new StorageLocation(dir.getName(), label, dir, removable, sv.isPrimary()));
                        }
                    }
                }
            }
        } catch (Throwable ignored) {}

        // 3. getExternalFilesDirs(null)
        try {
            File[] extDirs = activity.getExternalFilesDirs(null);
            if (extDirs != null) {
                for (File f : extDirs) {
                    if (f == null) continue;
                    String abs = f.getAbsolutePath();
                    int idx = abs.indexOf("/Android/data");
                    if (idx > 0) {
                        File volRoot = new File(abs.substring(0, idx));
                        if (volRoot.isDirectory()) {
                            String cPath = volRoot.getCanonicalPath();
                            if (!seenPaths.contains(cPath)) {
                                seenPaths.add(cPath);
                                String name = volRoot.getName();
                                String label = translations.tr("External Storage (" + name + ")", "Penyimpanan Eksternal (" + name + ")", "外部ストレージ (" + name + ")");
                                list.add(new StorageLocation(name, label, volRoot, true, false));
                            }
                        }
                    }
                }
            }
        } catch (Throwable ignored) {}

        // 4. Scan /storage directly
        try {
            File storageDir = new File("/storage");
            File[] dirs = storageDir.listFiles();
            if (dirs != null) {
                for (File d : dirs) {
                    if (!d.isDirectory()) continue;
                    String name = d.getName();
                    if (name.equalsIgnoreCase("self") || name.equalsIgnoreCase("emulated") || name.equalsIgnoreCase("knox")) continue;
                    String cPath = d.getCanonicalPath();
                    if (!seenPaths.contains(cPath)) {
                        seenPaths.add(cPath);
                        String label = translations.tr("External Storage (" + name + ")", "Penyimpanan Eksternal (" + name + ")", "外部ストレージ (" + name + ")");
                        list.add(new StorageLocation(name, label, d, true, false));
                    }
                }
            }
        } catch (Throwable ignored) {}

        return list;
    }

    File resolveUriToDirectPath(Uri uri) {
        if (uri == null) return null;
        if ("file".equalsIgnoreCase(uri.getScheme())) return new File(uri.getPath());
        if (!"content".equalsIgnoreCase(uri.getScheme())) return null;
        if (!"com.android.externalstorage.documents".equals(uri.getAuthority())) return null;

        String docId = DocumentsContract.isTreeUri(uri)
                ? DocumentsContract.getTreeDocumentId(uri)
                : DocumentsContract.getDocumentId(uri);
        if (docId == null) return null;

        String[] parts = docId.split(":", 2);
        String volume = parts[0];
        String relative = parts.length > 1 ? parts[1] : "";
        if ("primary".equalsIgnoreCase(volume)) {
            return new File(Environment.getExternalStorageDirectory(), relative);
        }
        File candidate = new File("/storage/" + volume, relative);
        if (candidate.exists()) return candidate;
        File candidateMnt = new File("/mnt/media_rw/" + volume, relative);
        if (candidateMnt.exists()) return candidateMnt;
        for (StorageLocation loc : getStorageLocations()) {
            if (loc.root.getName().equalsIgnoreCase(volume)) return new File(loc.root, relative);
        }
        return candidate;
    }

    private File findSharedDataDir() {
        for (StorageLocation loc : getStorageLocations()) {
            File hit = findSharedDataInRoot(loc.root);
            if (hit != null) return hit;
        }
        return null;
    }

    private File findSharedDataInRoot(File root) {
        File[] entries = root == null ? null : root.listFiles();
        if (entries == null) return null;
        for (File entry : entries) {
            File hit = probeSharedEntry(entry);
            if (hit != null) return hit;
        }
        return null;
    }

    private File probeSharedEntry(File entry) {
        if (!entry.isDirectory() || !isSharedContainerName(entry.getName())) return null;
        File hit = probeAdvData(entry);
        if (hit != null) return hit;
        if (GameLibrary.kirikiriGame(entry) != null) return null;
        File[] inner = entry.listFiles();
        if (inner == null) return null;
        for (File child : inner) {
            if (!child.isDirectory() || !isSharedChildName(child.getName())) continue;
            File subHit = probeDir(child);
            if (subHit == null) subHit = probeAdvData(child);
            if (subHit != null) return subHit;
        }
        return null;
    }

    private File probeAdvData(File dir) {
        File hit = probeDir(new File(dir, "AdvData"));
        return hit != null ? hit : probeDir(new File(dir, "Advdata"));
    }

    private static boolean isSharedContainerName(String raw) {
        String name = raw.toLowerCase(Locale.ROOT);
        return name.contains("dc4") || name.contains("plus harmony") || name.contains("dc3")
                || name.contains("dc2") || name.contains("dal segno") || name.equals("circus")
                || name.equals("games") || name.equals("gamehub");
    }

    private static boolean isSharedChildName(String raw) {
        String name = raw.toLowerCase(Locale.ROOT);
        return name.equals("advdata") || name.contains("dc4") || name.contains("plus harmony")
                || name.contains("dc3") || name.contains("dc2") || name.contains("ds");
    }

    File resolveDataDir() {
        String extra = activity.getIntent().getStringExtra("data_dir");
        if (extra != null) {
            File hit = probeDir(new File(extra));
            if (hit != null) return hit;
        }
        File external = activity.getExternalFilesDir(null);
        if (external != null) {
            File hit = probeDir(new File(external, "AdvData"));
            if (hit != null) return hit;
        }
        File hit = probeDir(new File(activity.getFilesDir(), "AdvData"));
        if (hit != null) return hit;

        for (StorageLocation loc : getStorageLocations()) {
            File r = loc.root;
            hit = probeDir(new File(r, "DC4PH/AdvData"));
            if (hit != null) return hit;
            hit = probeDir(new File(r, "DC4/AdvData"));
            if (hit != null) return hit;
            hit = probeDir(new File(r, "AdvData"));
            if (hit != null) return hit;
        }
        return findSharedDataDir();
    }

    static void collectStorageCandidates(File root, ArrayList<File> candidates) {
        File[] list1 = root.listFiles();
        if (list1 != null) {
            for (File d1 : list1) {
                if (!d1.isDirectory()) continue;
                String n1 = d1.getName().toLowerCase(Locale.ROOT);
                if (n1.startsWith("android") || n1.startsWith(".")) continue;
                File hit = probeDir(d1);
                if (hit == null) hit = probeDir(new File(d1, "AdvData"));
                if (hit == null) hit = probeDir(new File(d1, "Advdata"));
                if (hit != null && !candidates.contains(hit)) candidates.add(hit);
                if (GameLibrary.kirikiriGame(d1) != null) continue;
                File[] list2 = d1.listFiles();
                if (list2 != null) {
                    for (File d2 : list2) {
                        if (!d2.isDirectory()) continue;
                        if (d2.getName().startsWith(".")) continue;
                        File hit2 = probeDir(d2);
                        if (hit2 == null) hit2 = probeDir(new File(d2, "AdvData"));
                        if (hit2 == null) hit2 = probeDir(new File(d2, "Advdata"));
                        if (hit2 != null && !candidates.contains(hit2)) candidates.add(hit2);
                    }
                }
            }
        }
    }
}
