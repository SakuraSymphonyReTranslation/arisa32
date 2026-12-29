package org.dc4engine.profile;

import java.io.File;
import java.io.IOException;
import java.io.RandomAccessFile;
import java.util.Locale;

public final class GameDataFiles {
    private GameDataFiles() {}

    public static File gameRoot(File dataDir) {
        String name = dataDir.getName();
        File parent = dataDir.getParentFile();
        if (parent != null && (name.equalsIgnoreCase("AdvData") ||
                name.equalsIgnoreCase("id_data") || name.equalsIgnoreCase("eng_data"))) {
            return parent;
        }
        return dataDir;
    }

    public static File child(File root, String name) {
        if (root == null) return null;
        File exact = new File(root, name);
        if (exact.exists()) return exact;
        File[] files = root.listFiles();
        if (files != null) for (File file : files) if (file.getName().equalsIgnoreCase(name)) return file;
        return exact;
    }

    static File mesDir(File dataRoot) {
        File mes = new File(dataRoot, "MES");
        if (mes.isDirectory()) return mes;
        File adv = new File(dataRoot, "AdvData");
        if (!adv.isDirectory()) adv = new File(dataRoot, "Advdata");
        return adv.isDirectory() ? new File(adv, "MES") : mes;
    }

    static boolean hasClassicMesVersion(File script, int version) {
        if (script == null || !script.isFile()) return false;
        try (RandomAccessFile in = new RandomAccessFile(script, "r")) {
            long labelCount = Integer.reverseBytes(in.readInt()) & 0xffff_ffffL;
            long versionOffset = 4 + labelCount * 4;
            if (labelCount > 0x100000 || versionOffset + 2 > in.length()) return false;
            in.seek(versionOffset);
            return (in.readUnsignedByte() | (in.readUnsignedByte() << 8)) == version;
        } catch (IOException ignored) {
            return false;
        }
    }

    static boolean hasAnyFile(File dir, String... names) {
        if (dir == null) return false;
        for (String name : names) {
            if (new File(dir, name).isFile()) return true;
        }
        return false;
    }

    static boolean hasEntryWithPrefix(File dir, String... prefixes) {
        if (dir == null || !dir.isDirectory()) return false;
        File[] files = dir.listFiles();
        if (files == null) return false;
        for (File file : files) {
            String lower = file.getName().toLowerCase(Locale.ROOT);
            for (String prefix : prefixes) {
                if (lower.startsWith(prefix)) return true;
            }
        }
        return false;
    }

    static String pathHint(File dataRoot, String pathLower) {
        String base = pathLower == null ? "" : pathLower.toLowerCase(Locale.ROOT);
        if (dataRoot == null) return base;
        String abs = dataRoot.getAbsolutePath().toLowerCase(Locale.ROOT);
        File parent = dataRoot.getParentFile();
        if (parent != null) abs += " " + parent.getName().toLowerCase(Locale.ROOT);
        return base.isEmpty() ? abs : base + " " + abs;
    }
}
