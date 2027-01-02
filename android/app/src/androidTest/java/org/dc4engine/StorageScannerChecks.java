package org.dc4engine;

import android.content.Intent;
import android.net.Uri;
import android.os.Environment;
import android.os.Looper;
import android.provider.DocumentsContract;
import java.io.File;
import java.lang.reflect.Method;
import java.nio.file.Files;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.HashSet;
import java.util.List;

public final class StorageScannerChecks {
    private int checks;

    private static final class OfflineActivity extends Arisa32Activity {
        final List<String> calls = new ArrayList<>();
        final Intent launch = new Intent();
        File external;
        File internal;
        File[] externalDirs;
        String language = "en";

        @Override public Intent getIntent() { calls.add("intent"); return launch; }
        @Override public File getExternalFilesDir(String type) { calls.add("external"); return external; }
        @Override public File getFilesDir() { calls.add("internal"); return internal; }
        @Override public File[] getExternalFilesDirs(String type) { return externalDirs; }
        @Override public Object getSystemService(String name) { return null; }
        @Override String tr(String en, String id, String jp) {
            return language.equals("id") ? id : language.equals("jp") ? jp : en;
        }
    }

    private static OfflineActivity activity(File root) throws Exception {
        OfflineActivity activity = new OfflineActivity();
        activity.external = new File(root, "external");
        activity.internal = new File(root, "internal");
        File appFiles = new File(root, "Volume/Android/data/org.dc4engine/files");
        for (File dir : new File[]{activity.external, activity.internal, appFiles}) {
            Files.createDirectories(dir.toPath());
        }
        activity.externalDirs = new File[]{null, appFiles, appFiles};
        return activity;
    }

    private static File game(File root) throws Exception {
        File mes = new File(root, "MES/start.mes");
        Files.createDirectories(mes.getParentFile().toPath());
        Files.write(mes.toPath(), new byte[]{1});
        return root;
    }

    private void check(boolean value, String message) {
        checks++;
        if (!value) throw new AssertionError(message);
    }

    private static Object invoke(Arisa32Activity activity, String method, Class<?>[] types, Object... args) throws Exception {
        Method target = Arisa32Activity.class.getDeclaredMethod(method, types);
        target.setAccessible(true);
        return target.invoke(activity, args);
    }

    private static File resolve(OfflineActivity activity, Uri uri) throws Exception {
        return (File) invoke(activity, "resolveUriToDirectPath", new Class<?>[]{Uri.class}, uri);
    }

    private void run(File root) throws Exception {
        OfflineActivity explicit = activity(new File(root, "explicit"));
        File expected = game(new File(root, "explicit/chosen"));
        game(new File(explicit.external, "AdvData"));
        game(new File(explicit.internal, "AdvData"));
        explicit.launch.putExtra("data_dir", expected.getAbsolutePath());
        check(expected.equals(invoke(explicit, "resolveDataDir", new Class<?>[0])), "explicit path wins");
        check(explicit.calls.equals(Arrays.asList("intent")), "explicit path stays lazy");

        OfflineActivity external = activity(new File(root, "external-fallback"));
        external.launch.putExtra("data_dir", new File(root, "missing").getAbsolutePath());
        expected = game(new File(external.external, "AdvData"));
        game(new File(external.internal, "AdvData"));
        check(expected.equals(invoke(external, "resolveDataDir", new Class<?>[0])), "external precedes internal");
        check(external.calls.equals(Arrays.asList("intent", "external")), "external path stays lazy");

        OfflineActivity internal = activity(new File(root, "internal-fallback"));
        internal.external = null;
        expected = game(new File(internal.internal, "AdvData"));
        check(expected.equals(invoke(internal, "resolveDataDir", new Class<?>[0])), "internal fallback");
        check(internal.calls.equals(Arrays.asList("intent", "external", "internal")), "fallback call order");

        OfflineActivity uriActivity = activity(new File(root, "uris"));
        check(resolve(uriActivity, null) == null, "null URI");
        check(resolve(uriActivity, Uri.parse("https://example.invalid/game")) == null, "unsupported scheme");
        check(resolve(uriActivity, Uri.parse("content://other.documents/tree/primary%3Agame")) == null, "other provider");
        check(new File(root, "file path").equals(resolve(uriActivity, Uri.fromFile(new File(root, "file path")))), "file URI");
        String authority = "com.android.externalstorage.documents";
        for (String relative : new String[]{"", "Games/Folder With Spaces/AdvData"}) {
            File primary = new File(Environment.getExternalStorageDirectory(), relative);
            check(primary.equals(resolve(uriActivity, DocumentsContract.buildTreeDocumentUri(authority, "primary:" + relative))), "primary tree");
            check(primary.equals(resolve(uriActivity, DocumentsContract.buildDocumentUri(authority, "primary:" + relative))), "primary document");
            File volume = new File(root, "uris/Volume");
            check(new File(volume, relative).equals(resolve(uriActivity, DocumentsContract.buildTreeDocumentUri(authority, "Volume:" + relative))), "external tree");
            check(new File(volume, relative).equals(resolve(uriActivity, DocumentsContract.buildDocumentUri(authority, "Volume:" + relative))), "external document");
        }
        check(new File("/storage/arisa32-missing-volume/AdvData").equals(resolve(uriActivity,
                DocumentsContract.buildTreeDocumentUri(authority, "arisa32-missing-volume:AdvData"))), "missing volume fallback");

        for (String language : new String[]{"en", "id", "jp", "en"}) {
            uriActivity.language = language;
            @SuppressWarnings("unchecked")
            List<Arisa32Activity.StorageLocation> locations = (List<Arisa32Activity.StorageLocation>)
                    invoke(uriActivity, "getStorageLocations", new Class<?>[0]);
            HashSet<String> paths = new HashSet<>();
            int matches = 0;
            for (Arisa32Activity.StorageLocation location : locations) {
                check(paths.add(location.root.getCanonicalPath()), "unique volume path");
                if (!location.root.equals(new File(root, "uris/Volume"))) continue;
                matches++;
                String label = language.equals("id") ? "Penyimpanan Eksternal (Volume)"
                        : language.equals("jp") ? "外部ストレージ (Volume)" : "External Storage (Volume)";
                check(label.equals(location.label), "language remains dynamic");
                check(location.id.equals("Volume") && location.isRemovable && !location.isPrimary, "volume metadata");
            }
            check(matches == 1, "duplicate and null external directories");
        }

        File storage = new File(root, "scan");
        File first = game(new File(storage, "Visible/AdvData"));
        File second = game(new File(storage, "Games/Visible/MESParent"));
        game(new File(storage, "AndroidHidden/AdvData"));
        game(new File(storage, ".hidden/AdvData"));
        ArrayList<File> candidates = new ArrayList<>();
        invoke(null, "collectStorageCandidates", new Class<?>[]{File.class, ArrayList.class}, storage, candidates);
        check(candidates.equals(Arrays.asList(first)), "scan depth and exclusions");
        check(second.isDirectory(), "excluded fixture stays intact");
        invoke(null, "collectStorageCandidates", new Class<?>[]{File.class, ArrayList.class}, storage, candidates);
        check(candidates.equals(Arrays.asList(first)), "scan preserves deduplication");
        System.out.println("PASS " + checks + " storage checks without installing an APK or launching a game");
    }

    public static void main(String[] args) {
        try {
            File root = new File(args[0]).getCanonicalFile();
            if (!root.getPath().startsWith("/data/local/tmp/arisa32-stage10-")) throw new IllegalArgumentException("fixture path");
            Looper.prepareMainLooper();
            new StorageScannerChecks().run(root);
        } catch (Throwable error) {
            error.printStackTrace(System.out);
            System.exit(1);
        }
    }
}
