package org.dc4engine;

import org.dc4engine.profile.GameProfile;
import org.dc4engine.profile.SaveMetadata;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.util.ArrayList;
import java.util.HashSet;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Locale;
import java.util.Map;
import java.util.Set;

final class SharedSaves {
    private SharedSaves() {}

    static File directory(File root) { return new File(root, "shared"); }

    static List<File> previous(File root, GameProfile profile) {
        List<File> result = new ArrayList<>();
        for (String language : new String[]{"jp", "en", "id"}) {
            File folder = new File(root, language);
            SaveArchive.recover(folder);
            if (SaveArchive.hasRemoteSaves(folder, profile)) result.add(folder);
        }
        return result;
    }

    // Publish the entire directory at once. An interrupted upgrade leaves the originals available for export.
    static synchronized File prepare(File root, GameProfile profile) throws IOException {
        File shared = directory(root);
        SaveArchive.recover(shared);
        if (shared.isDirectory()) return shared;
        if (!root.isDirectory() && !root.mkdirs()) throw new IOException("Cannot create the save folder.");
        File stage = new File(root, ".merge");
        if (stage.exists()) SaveArchive.removeTree(stage);
        if (!stage.mkdir()) throw new IOException("Cannot prepare the save folder.");
        try {
            Map<String, Group> newest = new LinkedHashMap<>();
            for (File old : previous(root, profile)) collect(old, profile, newest);
            for (Group group : newest.values()) {
                for (File file : group.files) copy(file, new File(stage, file.getName()));
            }
            if (!stage.renameTo(shared)) throw new IOException("Cannot finish preparing saves.");
            return shared;
        } finally {
            if (stage.exists()) SaveArchive.removeTree(stage);
        }
    }

    private static final class Group {
        final List<File> files = new ArrayList<>();
        File primary;
    }

    // An existing native slot takes priority over the private fallback, including all of its previews.
    static synchronized void migrateMissing(File source, File target, GameProfile profile) throws IOException {
        Map<String, Group> groups = new LinkedHashMap<>();
        collect(source, profile, groups);
        if (groups.isEmpty()) return;
        String[] names = target.list();
        if (names == null) throw new IOException("Cannot read the save folder.");
        Set<String> occupied = new HashSet<>();
        for (String name : names) occupied.add(slotKey(name.toLowerCase(Locale.ROOT), profile));
        List<File> missing = new ArrayList<>();
        for (Map.Entry<String, Group> entry : groups.entrySet()) {
            if (occupied.contains(entry.getKey())) continue;
            Group group = entry.getValue();
            for (File file : group.files) {
                if (file != group.primary && !occupied.contains(file.getName().toLowerCase(Locale.ROOT))) missing.add(file);
            }
            missing.add(group.primary);
        }
        if (!missing.isEmpty()) SaveArchive.installMissing(missing, target, profile);
    }

    private static String slotKey(String name, GameProfile profile) {
        int slot = profile.extractSlotNumber(name);
        return slot >= 0 ? "slot/" + slot : name;
    }

    // A slot's preview, icon and Arisa32 state must come from the same save as its native file.
    private static void collect(File folder, GameProfile profile, Map<String, Group> newest) throws IOException {
        File[] files = folder.listFiles();
        if (files == null) throw new IOException("Cannot read previous saves.");
        Map<String, Group> groups = new LinkedHashMap<>();
        for (File file : files) {
            String name = file.getName().toLowerCase(Locale.ROOT);
            if (!SaveArchive.remoteSaveFile(file, profile)) continue;
            String base = SaveArchive.primaryName(name, profile);
            Group group = groups.get(base);
            if (group == null) groups.put(base, group = new Group());
            group.files.add(file);
            if (name.equals(base)) group.primary = file;
        }
        for (Map.Entry<String, Group> entry : groups.entrySet()) {
            Group candidate = entry.getValue();
            if (candidate.primary == null) continue;
            String key = slotKey(entry.getKey(), profile);
            Group current = newest.get(key);
            if (current == null || newer(candidate.primary, current.primary)) newest.put(key, candidate);
        }
    }

    private static boolean newer(File a, File b) {
        long left = SaveMetadata.timestamp(a), right = SaveMetadata.timestamp(b);
        return left == right ? a.lastModified() > b.lastModified() : left > right;
    }

    private static void copy(File source, File target) throws IOException {
        try (FileInputStream input = new FileInputStream(source);
             FileOutputStream output = new FileOutputStream(target)) {
            byte[] buffer = new byte[65536];
            int n;
            while ((n = input.read(buffer)) != -1) output.write(buffer, 0, n);
            output.getFD().sync();
        }
        if (target.length() != source.length() || !target.setLastModified(source.lastModified())) {
            throw new IOException("Cannot preserve the previous save.");
        }
    }
}
