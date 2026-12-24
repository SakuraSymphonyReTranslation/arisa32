package org.dc4engine.profile;

import java.io.File;
import java.util.List;

public final class DcsvProfile extends Dc1BaseProfile {
    public static final String ID = "dcsv";
    private static final int[] VERSIONS = {0x636C};

    @Override public String getId() { return ID; }
    @Override public String getSaveFilePrefix() { return "DCSV"; }
    @Override protected int[] classicMesVersions() { return VERSIONS; }

    @Override public List<File> getMovieSearchDirs(File dataRoot, String language) {
        List<File> dirs = MovieFiles.searchDirs(dataRoot, language);
        if (dataRoot == null) return dirs;
        // D.C. Summer Vacation ships dcsvop.mpg / ekaki2.mpg directly in AdvData/.
        File advData = GameDataFiles.child(GameDataFiles.gameRoot(dataRoot), "AdvData");
        if (dataRoot.isDirectory() && !dirs.contains(dataRoot)) dirs.add(dataRoot);
        if (advData != null && advData.isDirectory() && !dirs.contains(advData)) dirs.add(advData);
        return dirs;
    }
}
