package org.dc4engine.profile;

import java.io.File;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;

/** Shared movie directory and file lookup for standard Circus ADV32 profiles. */
final class MovieFiles {
    private static final String[] MOVIE_SUBDIRS = {"MOVIE", "Movie", "movie", "MOVIES", "Movies", "movies"};
    private static final String[] ID_PREFIXES = {"id_Data", "id_data", "ID_DATA", "Id_Data", "id", "ID"};
    private static final String[] EN_PREFIXES = {"eng_Data", "eng_data", "ENG_DATA", "Eng_Data", "en_Data", "en_data", "en", "EN"};
    private static final String[] BASE_PREFIXES = {"AdvData", "Advdata", "advdata", "ADVDATA", ""};
    private static final String[] EXTENSIONS = {".mpg", ".MPG", ".mpeg", ".MPEG", ".mp4", ".MP4", ".ogv", ".mkv", ".avi"};

    private MovieFiles() {}

    static List<File> searchDirs(File dataRoot, String language) {
        List<File> dirs = new ArrayList<>();
        if (dataRoot == null) return dirs;
        File root = GameDataFiles.gameRoot(dataRoot);
        String lang = language != null ? language.toLowerCase(Locale.ROOT) : "jp";

        if ("id".equals(lang)) {
            collectDirs(dirs, root, dataRoot, ID_PREFIXES);
        } else if ("en".equals(lang)) {
            collectDirs(dirs, root, dataRoot, EN_PREFIXES);
        }
        collectDirs(dirs, root, dataRoot, BASE_PREFIXES);
        return dirs;
    }

    static File resolve(GameProfile profile, File dataRoot, String language, String assetName) {
        if (assetName == null || assetName.isEmpty()) return null;
        String clean = stripMoviePrefix(assetName.replace('\\', '/'));
        int dot = clean.lastIndexOf('.');
        String stem = dot > 0 ? clean.substring(0, dot) : clean;

        for (File dir : profile.getMovieSearchDirs(dataRoot, language)) {
            File matched = findInDir(dir, stem, clean, dot > 0);
            if (matched != null) return matched;
        }
        return null;
    }

    private static void collectDirs(List<File> dirs, File root, File dataRoot, String[] prefixes) {
        for (String prefix : prefixes) {
            for (String sub : MOVIE_SUBDIRS) {
                addIfDir(dirs, resolveSubdir(root, prefix, sub));
                addIfDir(dirs, resolveSubdir(dataRoot, prefix, sub));
            }
        }
    }

    private static File resolveSubdir(File base, String prefix, String sub) {
        return prefix.isEmpty() ? new File(base, sub) : new File(new File(base, prefix), sub);
    }

    private static void addIfDir(List<File> dirs, File dir) {
        if (dir.isDirectory() && !dirs.contains(dir)) dirs.add(dir);
    }

    private static String stripMoviePrefix(String path) {
        if (path.startsWith("MOVIE/") || path.startsWith("movie/") || path.startsWith("Movie/")) {
            return path.substring(6);
        }
        return path;
    }

    private static File findInDir(File dir, String stem, String exactName, boolean hasExtension) {
        for (String ext : EXTENSIONS) {
            File candidate = new File(dir, stem + ext);
            if (candidate.isFile() && candidate.length() > 0) return candidate;
        }
        if (!hasExtension) return null;
        File exact = new File(dir, exactName);
        return exact.isFile() && exact.length() > 0 ? exact : null;
    }
}
