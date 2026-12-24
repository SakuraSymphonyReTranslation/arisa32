package org.dc4engine.profile;

public final class DcwsProfile extends Dc1BaseProfile {
    public static final String ID = "dcws";
    private static final int[] VERSIONS = {0x656C, 0x005C};

    @Override public String getId() { return ID; }
    @Override public String getSaveFilePrefix() { return "DCWS"; }
    @Override protected int[] classicMesVersions() { return VERSIONS; }
}
