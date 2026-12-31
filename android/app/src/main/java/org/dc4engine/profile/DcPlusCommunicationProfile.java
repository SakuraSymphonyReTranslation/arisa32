package org.dc4engine.profile;

public final class DcPlusCommunicationProfile extends Dc1BaseProfile {
    public static final String ID = "dcpc";
    private static final int[] VERSIONS = {0x2163};

    public static boolean isFamily(String profileId) {
        return ID.equals(profileId) || DcwsProfile.ID.equals(profileId)
                || DcsvProfile.ID.equals(profileId) || DcasProfile.ID.equals(profileId);
    }

    @Override public String getId() { return ID; }
    @Override public String getSaveFilePrefix() { return ID; }
    @Override protected int[] classicMesVersions() { return VERSIONS; }
}
