package org.dc4engine;

import android.app.Activity;
import android.app.AlertDialog;
import android.app.Instrumentation;
import android.content.ComponentName;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.pm.PackageManager;
import android.net.Uri;
import android.os.Process;
import android.os.SystemClock;
import android.provider.DocumentsContract;
import android.view.KeyEvent;
import android.view.WindowManager;
import android.widget.ListView;

import java.io.File;
import java.io.IOException;
import java.lang.reflect.Field;
import java.lang.reflect.Method;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.Arrays;

final class SaveImportChecks {
    private static final int IMPORT_SAVES_TREE = 26;
    private static final int GRANT_ONLY_REQUEST = 9001;

    private final Instrumentation host;
    private final Arisa32Activity activity;
    private final String testPackage;
    private final String authority;
    private int checks;
    private String stage = "init";

    SaveImportChecks(Instrumentation host, Arisa32Activity activity) {
        this.host = host;
        this.activity = activity;
        this.testPackage = host.getContext().getPackageName();
        this.authority = testPackage + SyntheticSaveDocumentsProvider.AUTHORITY_SUFFIX;
    }

    int run() throws Exception {
        File workRoot = new File(activity.getCacheDir(), "saf-import-checks-" + System.nanoTime());
        Object originalLibrary = get("library");
        GameLibrary.Entry fixtureGame = GameLibrary.remote(activity.getFilesDir(), "c".repeat(64),
                "SAF Import QA Fixture", "dc4", java.util.Collections.emptyList());
        fixtureGame.remote = false;
        fixtureGame.id = "saf-qa-" + System.nanoTime();
        fixtureGame.title = "SAF Import QA Fixture";
        fixtureGame.language = "jp";
        fixtureGame.path = "";
        File activitySaves = null;
        try {
            check(workRoot.mkdirs(), "create isolated work root");
            ui(() -> {
                activity.getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
                set("uiLanguage", "en");
                set("documentGame", fixtureGame);
                set("documentLanguage", fixtureGame.language);
            });
            activitySaves = (File) call("savesDir",
                    new Class<?>[]{GameLibrary.Entry.class, String.class},
                    fixtureGame, fixtureGame.language);

            verifyUngrantedTreeRejected(workRoot);
            verifyTreeStructure(workRoot);
            verifyDuplicatePrecedence(workRoot);
            verifyMixedFailuresAcrossLevels(workRoot);
            verifyAllFailuresAndEmptyOnly(workRoot);
            verifyDirectPathFallbackToSaf(workRoot);
            verifyConfirmImportPickerIntent(fixtureGame);
            verifyActivityResultE2e(fixtureGame, activitySaves);
        } catch (Throwable error) {
            throw new AssertionError("Stage " + stage + " after " + checks + " checks: "
                    + android.util.Log.getStackTraceString(error), error);
        } finally {
            SaveArchive.removeTree(workRoot);
            if (activitySaves != null) {
                SaveArchive.removeTree(activitySaves.getParentFile() != null
                        ? activitySaves.getParentFile().getParentFile() : activitySaves);
            }
            ui(() -> {
                set("library", originalLibrary);
                set("documentGame", null);
                activity.finish();
            });
        }
        return checks;
    }

    private void verifyUngrantedTreeRejected(File workRoot) throws Exception {
        stage = "ungranted-tree";
        File dest = freshDir(workRoot, "ungranted");
        writeText(new File(dest, "DC401.dat"), "existing-untouched");
        Uri ungranted = treeUri("ungranted_tree");
        boolean denied = false;
        try {
            SaveArchive.importTree(activity.getContentResolver(), ungranted, null, dest);
        } catch (SecurityException expected) {
            denied = true;
        }
        check(denied, "ungranted SAF tree URI must be rejected by Android permission enforcement");
        checkBytes(new File(dest, "DC401.dat"), "existing-untouched", "ungranted failure preserves existing save");
        checkNoTempFiles(dest);
    }

    private void verifyTreeStructure(File workRoot) throws Exception {
        stage = "tree-structure";
        Uri tree = grantScenario("tree_structure");
        File dest = freshDir(workRoot, "structure");

        int count = SaveArchive.importTree(activity.getContentResolver(), tree, null, dest);
        check(count == 12, "expected 12 imported saves across root, SaveData/SaveGame, AdvData, DC4 folder, and nested SaveData/SaveGame; got " + count);

        checkBytes(new File(dest, "DC401.dat"), "root-dc401", "root .dat");
        checkBytes(new File(dest, "system.dat"), "root-system", "root system.dat");
        checkBytes(new File(dest, "slot1.dc4sav"), "root-dc4sav", "root .dc4sav");
        checkBytes(new File(dest, "DC402.dat"), "l1-savedata-dc402", "level-1 SaveData .dat");
        checkBytes(new File(dest, "DC402.dat.arisa"), "l1-savedata-arisa", "level-1 SaveData companion");
        checkBytes(new File(dest, "DC403.dat"), "l1-savegame-dc403", "level-1 mixed-case SaveGame");
        checkBytes(new File(dest, "DC404.dat"), "l1-advdata-dc404", "level-1 AdvData");
        checkBytes(new File(dest, "DC405.dat"), "l2-advdata-savedata-dc405", "level-2 AdvData/SaveData");
        checkBytes(new File(dest, "DC406.dat"), "l2-advdata-savegame-dc406", "level-2 AdvData/SaveGame");
        checkBytes(new File(dest, "DC407.dat"), "l1-dc4dir-dc407", "level-1 DC4 folder");
        checkBytes(new File(dest, "DC408.dat"), "l2-dc4dir-savegame-dc408", "level-2 DC4/savegame");
        checkBytes(new File(dest, "DC409.dat"), "l2-dc4dir-savedata-dc409", "level-2 DC4/SAVEDATA");

        check(!new File(dest, "readme.txt").exists(), "readme.txt skipped");
        check(!new File(dest, "notes.bin").exists(), "non-save extension skipped");
        check(!new File(dest, "DC497.dat").exists(), "unrelated level-1 folder skipped");
        check(!new File(dest, "DC498.dat").exists(), "unrelated level-2 folder inside AdvData skipped");
        check(!new File(dest, "DC499.dat").exists(), "level-3 folder beyond SaveData skipped");
        checkNoTempFiles(dest);

        // Verify cross-tree isolation: granting tree_structure must not grant ungranted_tree.
        boolean crossDenied = false;
        try {
            SaveArchive.importTree(activity.getContentResolver(), treeUri("ungranted_tree"), null, dest);
        } catch (SecurityException expected) {
            crossDenied = true;
        }
        check(crossDenied, "grant on one tree URI does not grant sibling tree URI");
    }

    private void verifyDuplicatePrecedence(File workRoot) throws Exception {
        stage = "duplicate-order";
        Uri tree = grantScenario("duplicate_order");
        File dest = freshDir(workRoot, "duplicates");

        int count = SaveArchive.importTree(activity.getContentResolver(), tree, null, dest);
        check(count == 8, "duplicate scenario commits all 8 non-empty copies across levels; got " + count);
        checkBytes(new File(dest, "DC401.dat"), "l1-savedata-wins",
                "level-1 SaveData overrides root duplicate even when SaveData precedes root file in cursor");
        checkBytes(new File(dest, "DC402.dat"), "l2-advdata-savedata-wins",
                "level-2 AdvData/SaveData overrides AdvData and root even when SaveData precedes file in cursor");
        checkBytes(new File(dest, "DC403.dat"), "l2-dc4-savegame-wins",
                "level-2 DC4/SaveGame overrides DC4 folder and root even when SaveGame precedes file in cursor");
        checkNoTempFiles(dest);
    }

    private void verifyMixedFailuresAcrossLevels(File workRoot) throws Exception {
        stage = "failures-mixed";
        Uri tree = grantScenario("failures_mixed");
        File dest = freshDir(workRoot, "mixed");

        writeText(new File(dest, "DC410.dat"), "old-empty-root");
        writeText(new File(dest, "DC411.dat"), "old-openfail-root");
        writeText(new File(dest, "DC412.dat"), "old-eio-root");
        File blockedRoot = blockedDir(dest, "DC413.dat", "blocked-root");

        writeText(new File(dest, "DC420.dat"), "old-empty-l1");
        writeText(new File(dest, "DC421.dat"), "old-secfail-l1");
        writeText(new File(dest, "DC422.dat"), "old-eio-l1");
        File blockedL1 = blockedDir(dest, "DC423.dat", "blocked-l1");

        writeText(new File(dest, "DC430.dat"), "old-empty-l2");
        writeText(new File(dest, "DC431.dat"), "old-openfail-l2");
        writeText(new File(dest, "DC432.dat"), "old-eio-l2");
        File blockedL2 = blockedDir(dest, "DC433.dat", "blocked-l2");

        writeText(new File(dest, "DC401.dat"), "old-replaced-root");
        writeText(new File(dest, "DC402.dat"), "old-replaced-l1");
        writeText(new File(dest, "DC403.dat"), "old-replaced-l2");

        int count = SaveArchive.importTree(activity.getContentResolver(), tree, null, dest);
        check(count == 6, "only the 6 valid saves across all 3 levels should count; got " + count);

        checkBytes(new File(dest, "DC401.dat"), "new-root-replaced", "root valid replacement");
        checkBytes(new File(dest, "DC402.dat"), "new-l1-replaced", "level-1 valid replacement");
        checkBytes(new File(dest, "DC403.dat"), "new-l2-replaced", "level-2 valid replacement");
        checkBytes(new File(dest, "DC404.dat"), "new-root-fresh", "root fresh save");
        checkBytes(new File(dest, "DC405.dat"), "new-l1-fresh", "level-1 fresh save");
        checkBytes(new File(dest, "DC406.dat"), "new-l2-fresh", "level-2 fresh save");

        checkBytes(new File(dest, "DC410.dat"), "old-empty-root", "root 0-byte file retains old save");
        checkBytes(new File(dest, "DC411.dat"), "old-openfail-root", "root open failure retains old save");
        checkBytes(new File(dest, "DC412.dat"), "old-eio-root", "root mid-stream EIO retains old save");
        checkBytes(blockedRoot, "blocked-root", "root blocked destination retains directory sentinel");

        checkBytes(new File(dest, "DC420.dat"), "old-empty-l1", "level-1 0-byte file retains old save");
        checkBytes(new File(dest, "DC421.dat"), "old-secfail-l1", "level-1 SecurityException retains old save");
        checkBytes(new File(dest, "DC422.dat"), "old-eio-l1", "level-1 mid-stream EIO retains old save");
        checkBytes(blockedL1, "blocked-l1", "level-1 blocked destination retains directory sentinel");

        checkBytes(new File(dest, "DC430.dat"), "old-empty-l2", "level-2 0-byte file retains old save");
        checkBytes(new File(dest, "DC431.dat"), "old-openfail-l2", "level-2 open failure retains old save");
        checkBytes(new File(dest, "DC432.dat"), "old-eio-l2", "level-2 mid-stream EIO retains old save");
        checkBytes(blockedL2, "blocked-l2", "level-2 blocked destination retains directory sentinel");

        check(!new File(dest, "DC419.dat").exists(), "root 0-byte file does not create destination");
        check(!new File(dest, "DC429.dat").exists(), "level-1 0-byte file does not create destination");
        check(!new File(dest, "DC439.dat").exists(), "level-2 0-byte file does not create destination");
        checkNoTempFiles(dest);
    }

    private void verifyAllFailuresAndEmptyOnly(File workRoot) throws Exception {
        stage = "failures-all";
        Uri allFailTree = grantScenario("failures_all");
        File allFailDest = freshDir(workRoot, "all-fail");
        writeText(new File(allFailDest, "DC410.dat"), "keep-allfail-10");
        writeText(new File(allFailDest, "DC421.dat"), "keep-allfail-21");
        writeText(new File(allFailDest, "DC432.dat"), "keep-allfail-32");
        File blocked = blockedDir(allFailDest, "DC433.dat", "keep-allfail-33");

        IOException allFailError = null;
        try {
            SaveArchive.importTree(activity.getContentResolver(), allFailTree, null, allFailDest);
        } catch (IOException expected) {
            allFailError = expected;
        }
        check(allFailError != null, "all-failing SAF tree must throw IOException");
        check(allFailError.getMessage() != null && allFailError.getMessage().contains("Cannot import save"),
                "all-failing tree reports import failure rather than empty folder: " + allFailError.getMessage());
        checkBytes(new File(allFailDest, "DC410.dat"), "keep-allfail-10", "all-fail keeps DC410");
        checkBytes(new File(allFailDest, "DC421.dat"), "keep-allfail-21", "all-fail keeps DC421");
        checkBytes(new File(allFailDest, "DC432.dat"), "keep-allfail-32", "all-fail keeps DC432");
        checkBytes(blocked, "keep-allfail-33", "all-fail keeps blocked dir sentinel");
        checkNoTempFiles(allFailDest);

        stage = "empty-only";
        Uri emptyTree = grantScenario("empty_only");
        File emptyDest = freshDir(workRoot, "empty-only");
        writeText(new File(emptyDest, "DC410.dat"), "keep-empty-10");
        IOException emptyError = null;
        try {
            SaveArchive.importTree(activity.getContentResolver(), emptyTree, null, emptyDest);
        } catch (IOException expected) {
            emptyError = expected;
        }
        check(emptyError != null, "empty-only SAF tree must throw IOException");
        check(emptyError.getMessage() != null && emptyError.getMessage().contains("No save files found"),
                "empty-only tree reports no save files found: " + emptyError.getMessage());
        checkBytes(new File(emptyDest, "DC410.dat"), "keep-empty-10", "empty-only keeps existing save");
        check(!new File(emptyDest, "DC420.dat").exists(), "empty-only does not create DC420");
        check(!new File(emptyDest, "DC430.dat").exists(), "empty-only does not create DC430");
        checkNoTempFiles(emptyDest);
    }

    private void verifyDirectPathFallbackToSaf(File workRoot) throws Exception {
        stage = "direct-fallback";
        Uri fallbackTree = grantScenario("direct_fallback");
        File directEmpty = freshDir(workRoot, "direct-no-root-saves");
        File dest = freshDir(workRoot, "direct-fallback-dest");

        int count = SaveArchive.importTree(activity.getContentResolver(), fallbackTree, directEmpty, dest);
        check(count == 1, "importTree falls back to ContentResolver when directPath has no saves; got " + count);
        checkBytes(new File(dest, "DC401.dat"), "fallback-saf-save", "SAF fallback imports nested AdvData/SaveData save");
        checkNoTempFiles(dest);
    }

    private void verifyConfirmImportPickerIntent(GameLibrary.Entry fixtureGame) throws Exception {
        stage = "confirm-import-intent";
        IntentFilter treeFilter = new IntentFilter(Intent.ACTION_OPEN_DOCUMENT_TREE);
        Instrumentation.ActivityMonitor monitor = host.addMonitor(
                treeFilter, new Instrumentation.ActivityResult(Activity.RESULT_CANCELED, null), true);
        try {
            ui(() -> {
                AlertDialog old = (AlertDialog) get("settingsDialog");
                if (old != null) old.dismiss();
                call("confirmImport", new Class<?>[]{GameLibrary.Entry.class}, fixtureGame);
            });
            host.waitForIdleSync();
            SystemClock.sleep(150);
            ui(() -> {
                AlertDialog dialog = (AlertDialog) get("settingsDialog");
                check(dialog != null && dialog.isShowing(), "confirmImport displays picker choice dialog");
                ListView list = dialog.getListView();
                check(list != null && list.getCount() == 2, "confirmImport offers folder picker and ZIP archive");
                list.performItemClick(null, 0, 0);
            });
            host.waitForIdleSync();
            SystemClock.sleep(150);
            check(monitor.getHits() == 1, "choosing Folder Picker dispatches ACTION_OPEN_DOCUMENT_TREE");
            check(get("documentGame") == fixtureGame, "confirmImport binds selected game before launching picker");
            check("jp".equals(get("documentLanguage")), "confirmImport binds game language before launching picker");
        } finally {
            host.removeMonitor(monitor);
        }
    }

    private void verifyActivityResultE2e(GameLibrary.Entry fixtureGame, File activitySaves) throws Exception {
        stage = "activity-e2e-success";
        SaveArchive.removeTree(activitySaves);
        check(activitySaves.mkdirs(), "create QA game saves directory");
        writeText(new File(activitySaves, "DC401.dat"), "pre-e2e-dc401");
        writeText(new File(activitySaves, "DC403.dat"), "pre-e2e-dc403-protected");

        launchPickerForActivity("activity_e2e", true, false);
        awaitIoIdle();
        checkBytes(new File(activitySaves, "DC401.dat"), "e2e-nested-wins",
                "Activity onActivityResult imports via real granted tree URI and applies nested precedence");
        checkBytes(new File(activitySaves, "DC402.dat"), "e2e-dc4-savegame",
                "Activity onActivityResult imports DC4_Sub/SaveGame save");
        checkBytes(new File(activitySaves, "DC403.dat"), "pre-e2e-dc403-protected",
                "Activity onActivityResult keeps saves absent from the import");
        checkNoTempFiles(activitySaves);

        stage = "activity-e2e-rollback";
        launchPickerForActivity("activity_e2e_rollback", true, false);
        awaitIoIdle();
        awaitAndDismissErrorDialog("mid-stream EIO aborts the Activity import");
        checkBytes(new File(activitySaves, "DC401.dat"), "e2e-nested-wins",
                "failed atomic import keeps the existing first slot");
        checkBytes(new File(activitySaves, "DC402.dat"), "e2e-dc4-savegame",
                "failed atomic import keeps the existing second slot");
        checkBytes(new File(activitySaves, "DC403.dat"), "pre-e2e-dc403-protected",
                "failed atomic import keeps the unreadable slot");
        checkNoTempFiles(activitySaves);

        stage = "activity-e2e-cancel";
        launchPickerForActivity("activity_e2e", true, true);
        SystemClock.sleep(300);
        awaitIoIdle();
        checkBytes(new File(activitySaves, "DC401.dat"), "e2e-nested-wins", "cancelled picker leaves saves intact");

        stage = "activity-e2e-ungranted";
        launchPickerForActivity("ungranted_tree", false, false);
        awaitIoIdle();
        awaitAndDismissErrorDialog("ungranted tree URI via Activity shows error dialog");
        checkBytes(new File(activitySaves, "DC401.dat"), "e2e-nested-wins", "ungranted Activity result leaves saves intact");
        checkNoTempFiles(activitySaves);

        stage = "activity-e2e-all-fail";
        File blocked = blockedDir(activitySaves, "DC433.dat", "e2e-blocked-sentinel");
        launchPickerForActivity("failures_all", true, false);
        awaitIoIdle();
        awaitAndDismissErrorDialog("all-failing tree URI via Activity shows error dialog");
        checkBytes(new File(activitySaves, "DC401.dat"), "e2e-nested-wins", "all-failing Activity result keeps DC401");
        checkBytes(blocked, "e2e-blocked-sentinel", "all-failing Activity result keeps blocked dir sentinel");
        checkNoTempFiles(activitySaves);
    }

    private Uri grantScenario(String scenario) throws Exception {
        Uri tree = treeUri(scenario);
        Uri probe = DocumentsContract.buildChildDocumentsUriUsingTree(tree, scenario);
        ui(() -> {
            Intent intent = new Intent();
            intent.setComponent(new ComponentName(testPackage, SyntheticTreePickerActivity.class.getName()));
            intent.putExtra(SyntheticTreePickerActivity.EXTRA_SCENARIO, scenario);
            intent.putExtra(SyntheticTreePickerActivity.EXTRA_GRANT, true);
            activity.startActivityForResult(intent, GRANT_ONLY_REQUEST);
        });
        long deadline = SystemClock.uptimeMillis() + 5000;
        while (SystemClock.uptimeMillis() < deadline) {
            if (activity.checkUriPermission(probe, Process.myPid(), Process.myUid(),
                    Intent.FLAG_GRANT_READ_URI_PERMISSION) == PackageManager.PERMISSION_GRANTED) {
                return tree;
            }
            SystemClock.sleep(30);
        }
        throw new AssertionError("Timed out waiting for URI grant on " + scenario);
    }

    private void launchPickerForActivity(String scenario, boolean grant, boolean cancel) throws Exception {
        ui(() -> {
            check(get("documentGame") != null, "picker retains selected game");
            check(!Boolean.TRUE.equals(get("destroyed")), "picker uses live activity");
            Intent intent = new Intent();
            intent.setComponent(new ComponentName(testPackage, SyntheticTreePickerActivity.class.getName()));
            intent.putExtra(SyntheticTreePickerActivity.EXTRA_SCENARIO, scenario);
            intent.putExtra(SyntheticTreePickerActivity.EXTRA_GRANT, grant);
            intent.putExtra(SyntheticTreePickerActivity.EXTRA_CANCEL, cancel);
            activity.startActivityForResult(intent, IMPORT_SAVES_TREE);
        });
    }

    private void awaitIoIdle() throws Exception {
        SystemClock.sleep(250);
        long deadline = SystemClock.uptimeMillis() + 10000;
        while (SystemClock.uptimeMillis() < deadline) {
            boolean busy = Boolean.TRUE.equals(get("ioBusy")) || get("progressDialog") != null;
            if (!busy) {
                host.waitForIdleSync();
                SystemClock.sleep(150);
                if (!Boolean.TRUE.equals(get("ioBusy")) && get("progressDialog") == null) return;
            }
            SystemClock.sleep(40);
        }
        throw new AssertionError("Timed out waiting for Arisa32Activity file task to finish");
    }

    private void awaitAndDismissErrorDialog(String label) throws Exception {
        long deadline = SystemClock.uptimeMillis() + 3000;
        boolean dialogFocused = false;
        while (SystemClock.uptimeMillis() < deadline) {
            boolean[] focused = {true};
            ui(() -> focused[0] = activity.hasWindowFocus());
            if (!focused[0]) {
                dialogFocused = true;
                break;
            }
            SystemClock.sleep(30);
        }
        check(dialogFocused, label);
        host.sendKeyDownUpSync(KeyEvent.KEYCODE_BACK);
        host.waitForIdleSync();
        long focusDeadline = SystemClock.uptimeMillis() + 3000;
        boolean restored = false;
        while (SystemClock.uptimeMillis() < focusDeadline) {
            boolean[] focused = {false};
            ui(() -> focused[0] = activity.hasWindowFocus());
            if (focused[0]) {
                restored = true;
                break;
            }
            SystemClock.sleep(30);
        }
        check(restored, "Back dismisses error dialog and restores Activity focus");
    }

    private Uri treeUri(String scenario) {
        return SyntheticSaveDocumentsProvider.treeUri(authority, scenario);
    }

    private File freshDir(File root, String name) {
        File dir = new File(root, name);
        SaveArchive.removeTree(dir);
        check(dir.mkdirs(), "create dir " + name);
        return dir;
    }

    private File blockedDir(File parent, String dirName, String sentinelText) throws IOException {
        File dir = new File(parent, dirName);
        check(dir.mkdir(), "create blocking dir " + dirName);
        File sentinel = new File(dir, "keep.bin");
        writeText(sentinel, sentinelText);
        return sentinel;
    }

    private void writeText(File file, String content) throws IOException {
        Files.write(file.toPath(), content.getBytes(StandardCharsets.UTF_8));
    }

    private void checkBytes(File file, String expected, String label) throws IOException {
        check(file.isFile(), label + " (missing file " + file.getName() + ")");
        byte[] actual = Files.readAllBytes(file.toPath());
        byte[] want = expected.getBytes(StandardCharsets.UTF_8);
        check(Arrays.equals(actual, want), label + " (expected '" + expected + "', got '"
                + new String(actual, StandardCharsets.UTF_8) + "')");
    }

    private void checkNoTempFiles(File dir) {
        String[] temps = dir.list((d, name) -> name.endsWith(".tmp") || name.startsWith(".save-import-"));
        check(temps != null && temps.length == 0, "no leftover temporary files in " + dir.getName()
                + (temps == null ? "" : ": " + Arrays.toString(temps)));
    }

    private void check(boolean value, String message) {
        checks++;
        if (!value) throw new AssertionError(stage + ": " + message);
    }

    private void ui(ThrowingRunnable action) throws Exception {
        Throwable[] failure = {null};
        host.runOnMainSync(() -> {
            try { action.run(); } catch (Throwable error) { failure[0] = error; }
        });
        if (failure[0] instanceof Error) throw (Error) failure[0];
        if (failure[0] instanceof Exception) throw (Exception) failure[0];
        if (failure[0] != null) throw new AssertionError(failure[0]);
    }

    private Object get(String name) {
        try {
            Field field = Arisa32Activity.class.getDeclaredField(name);
            field.setAccessible(true);
            return field.get(activity);
        } catch (Exception error) {
            throw new AssertionError("Read field " + name, error);
        }
    }

    private void set(String name, Object value) {
        try {
            Field field = Arisa32Activity.class.getDeclaredField(name);
            field.setAccessible(true);
            field.set(activity, value);
        } catch (Exception error) {
            throw new AssertionError("Write field " + name, error);
        }
    }

    private Object call(String name, Class<?>[] types, Object... args) throws Exception {
        Method method = Arisa32Activity.class.getDeclaredMethod(name, types);
        method.setAccessible(true);
        return method.invoke(activity, args);
    }

    private interface ThrowingRunnable {
        void run() throws Exception;
    }
}
