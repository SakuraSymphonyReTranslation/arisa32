package org.dc4engine.profile;

/** Dedicated profile for D.C. After Seasons (MES 0x4E69, 800x600 classic DC1 layout, SaveData/DCAS*.dat). */
public final class DcasProfile extends Dc1BaseProfile {
    public static final String ID = "dcas";
    private static final int[] VERSIONS = {0x4E69};

    @Override public String getId() { return ID; }
    @Override public String getSaveFilePrefix() { return "DCAS"; }
    @Override protected int[] classicMesVersions() { return VERSIONS; }
}
