package org.dc4engine.profile;

import java.io.File;
import java.io.IOException;
import java.util.*;

public final class GameProfileRegistry {
    private static final DalSegnoInFutureProfile DAL_SEGNO_IF_PROFILE = new DalSegnoInFutureProfile();
    private static final DalSegnoProfile DAL_SEGNO_PROFILE = new DalSegnoProfile(DalSegnoProfile.Edition.UNCENSORED);
    private static final DalSegnoProfile DAL_SEGNO_STEAM_ADULT_PROFILE = new DalSegnoProfile(DalSegnoProfile.Edition.STEAM_ADULT);
    private static final DalSegnoProfile DAL_SEGNO_ALL_AGE_PROFILE = new DalSegnoProfile(DalSegnoProfile.Edition.ALL_AGE);
    private static final Dc3Profile DC3PP_PROFILE = new Dc3Profile(Dc3Profile.Edition.PLATINUM_PARTNER);
    private static final Dc3Profile DC3WY_PROFILE = new Dc3Profile(Dc3Profile.Edition.WITH_YOU);
    private static final Dc3Profile DC3DD_PROFILE = new Dc3Profile(Dc3Profile.Edition.DREAM_DAYS);
    private static final Dc4Profile DC4_PROFILE = new Dc4Profile();
    private static final DcPlusCommunicationProfile DCPC_PROFILE = new DcPlusCommunicationProfile();
    private static final DcwsProfile DCWS_PROFILE = new DcwsProfile();
    private static final DcsvProfile DCSV_PROFILE = new DcsvProfile();
    private static final DcasProfile DCAS_PROFILE = new DcasProfile();
    private static final Dc2PlusCommunicationProfile DC2PC_PROFILE = new Dc2PlusCommunicationProfile();
    private static final Dc2SpringCelebrationProfile DC2SC_PROFILE = new Dc2SpringCelebrationProfile();
    private static final Dc2ToYouProfile DC2TY_PROFILE = new Dc2ToYouProfile();
    private static final Dc2FallInLoveProfile DC2FL_PROFILE = new Dc2FallInLoveProfile();
    private static final Dc2DearestMarriageProfile DC2DM_PROFILE = new Dc2DearestMarriageProfile();
    private static final Dc4PlusHarmonyProfile DC4PH_PROFILE = new Dc4PlusHarmonyProfile();
    private static final GenericCircusProfile GENERIC_PROFILE = new GenericCircusProfile();

    private static final List<GameProfile> PROFILES = Collections.unmodifiableList(Arrays.asList(
        DAL_SEGNO_STEAM_ADULT_PROFILE,
        DAL_SEGNO_ALL_AGE_PROFILE,
        DAL_SEGNO_IF_PROFILE,
        DAL_SEGNO_PROFILE,
        DC3PP_PROFILE,
        DC3WY_PROFILE,
        DC3DD_PROFILE,
        DCPC_PROFILE,
        DCWS_PROFILE,
        DCSV_PROFILE,
        DCAS_PROFILE,
        DC2SC_PROFILE,
        DC2PC_PROFILE,
        DC2TY_PROFILE,
        DC2FL_PROFILE,
        DC2DM_PROFILE,
        DC4PH_PROFILE,
        DC4_PROFILE,
        GENERIC_PROFILE
    ));

    private static final Map<String, GameProfile> PROFILES_BY_ID;
    static {
        Map<String, GameProfile> profiles = new LinkedHashMap<>();
        for (GameProfile profile : PROFILES) profiles.put(profile.getId().toLowerCase(Locale.ROOT), profile);
        PROFILES_BY_ID = Collections.unmodifiableMap(profiles);
    }

    private GameProfileRegistry() {}

    public static List<GameProfile> getAllProfiles() {
        return PROFILES;
    }

    public static GameProfile getProfileById(String id) {
        if (id == null) return GENERIC_PROFILE;
        GameProfile profile = PROFILES_BY_ID.get(id.toLowerCase(Locale.ROOT));
        return profile != null ? profile : GENERIC_PROFILE;
    }

    public static final class RemoteProfileException extends IOException {
        public final String profileId;

        private RemoteProfileException(String id) {
            super(ProfileCatalog.remoteRejection(id));
            profileId = id;
        }
    }

    public static GameProfile remoteProfile(String id) throws RemoteProfileException {
        if (!ProfileCatalog.allowsRemotePlay(id)) throw new RemoteProfileException(id);
        GameProfile profile = getProfileById(id);
        if (!profile.getId().equals(id) || profile == GENERIC_PROFILE) {
            throw new RemoteProfileException(id);
        }
        return profile;
    }

    public static String nativeSaveProfileId(String filename) {
        if (filename == null) return null;
        String edition = DalSegnoProfile.nativeSaveEdition(filename);
        if (edition != null) return edition;
        String dc3Edition = Dc3Profile.nativeSaveEdition(filename);
        if (dc3Edition != null) return dc3Edition;
        for (GameProfile profile : PROFILES) {
            String prefix = profile.getSaveFilePrefix();
            if (!prefix.isEmpty() && filename.regionMatches(true, 0, prefix, 0, prefix.length())
                    && profile.isNativeSaveFile(filename)) return profile.getId();
        }
        return null;
    }

    /** Shared native formats can match several profiles. The selected game supplies the target identity. */
    public static Set<String> nativeSystemProfileIds(File file) throws IOException {
        return NativeSystemData.compatibleProfiles(file);
    }

    public static GameProfile resolveProfile(File dataRoot, String titleOrPath) {
        String edition = DalSegnoProfile.detectedEditionId(dataRoot);
        if (edition != null) return getProfileById(edition);
        String dc3Edition = Dc3Profile.detectedEditionId(dataRoot);
        if (dc3Edition != null) return getProfileById(dc3Edition);
        String query = "";
        if (titleOrPath != null) query += titleOrPath.toLowerCase(Locale.ROOT) + " ";
        if (dataRoot != null) {
            query += dataRoot.getAbsolutePath().toLowerCase(Locale.ROOT);
            File parent = dataRoot.getParentFile();
            if (parent != null) query += " " + parent.getName().toLowerCase(Locale.ROOT);
        }

        for (GameProfile profile : PROFILES)
            if (profile != GENERIC_PROFILE && profile.matches(dataRoot, query)) return profile;
        return GENERIC_PROFILE;
    }

    public static List<String> getAllStandardScanPaths() {
        LinkedHashSet<String> set = new LinkedHashSet<>();
        set.addAll(DAL_SEGNO_IF_PROFILE.getStandardScanPaths());
        set.addAll(DAL_SEGNO_PROFILE.getStandardScanPaths());
        set.addAll(DAL_SEGNO_STEAM_ADULT_PROFILE.getStandardScanPaths());
        set.addAll(DAL_SEGNO_ALL_AGE_PROFILE.getStandardScanPaths());
        set.addAll(DC3PP_PROFILE.getStandardScanPaths());
        set.addAll(DC3WY_PROFILE.getStandardScanPaths());
        set.addAll(DC3DD_PROFILE.getStandardScanPaths());
        set.addAll(DC4PH_PROFILE.getStandardScanPaths());
        set.addAll(DC4_PROFILE.getStandardScanPaths());
        set.addAll(DCPC_PROFILE.getStandardScanPaths());
        set.addAll(DCWS_PROFILE.getStandardScanPaths());
        set.addAll(DCSV_PROFILE.getStandardScanPaths());
        set.addAll(DCAS_PROFILE.getStandardScanPaths());
        set.addAll(DC2PC_PROFILE.getStandardScanPaths());
        set.addAll(DC2SC_PROFILE.getStandardScanPaths());
        set.addAll(DC2TY_PROFILE.getStandardScanPaths());
        set.addAll(DC2FL_PROFILE.getStandardScanPaths());
        set.addAll(DC2DM_PROFILE.getStandardScanPaths());
        set.addAll(GENERIC_PROFILE.getStandardScanPaths());
        return new ArrayList<>(set);
    }
}
