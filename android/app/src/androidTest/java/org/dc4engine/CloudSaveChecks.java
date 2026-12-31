package org.dc4engine;

import android.app.AlertDialog;
import android.app.Instrumentation;
import android.content.SharedPreferences;
import android.content.res.Configuration;
import android.graphics.Bitmap;
import android.os.SystemClock;
import android.view.KeyEvent;
import android.view.View;
import android.view.ViewGroup;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.lang.reflect.Field;
import java.lang.reflect.Method;
import java.nio.file.Files;
import java.util.*;
import java.util.function.BooleanSupplier;
import org.dc4engine.profile.GameTitle;

final class CloudSaveChecks {
    private final Instrumentation test;
    private final Arisa32Activity activity;
    private final List<GameLibrary.Entry> visible = new ArrayList<>();
    private final Storage storage = new Storage();
    private CloudSyncManager manager;
    private CloudSaveUi cloud;
    private File root;
    private int checks;
    private final List<String> messages = new ArrayList<>();

    CloudSaveChecks(Instrumentation test, Arisa32Activity activity) {
        this.test = test;
        this.activity = activity;
    }

    int run() throws Exception {
        check(activity.getPackageName().equals("org.dc4engine.updateqa"), "isolated application");
        Object oldCloud = field("cloudSaveUi"), oldLibrary = field("library");
        root = new File(activity.getCacheDir(), "cloud-save-fixture");
        root.mkdirs();
        SharedPreferences prefs = activity.getSharedPreferences("cloud-save-fixture", 0);
        prefs.edit().clear().commit();
        manager = new CloudSyncManager(activity.getFilesDir(), prefs, storage, () -> true);
        manager.setEnabled(true);
        manager.setSchedule(CloudSyncManager.SCHEDULE_MANUAL);
        cloud = new CloudSaveUi(new UiHost(), manager);
        GameLibrary.Entry local = local("d".repeat(64), "missing-local/AdvData", "D.C. After Seasons", "dcas");
        GameLibrary.Entry remote = GameLibrary.remote(activity.getFilesDir(), "e".repeat(64),
                "PC fixture", "dcas", Collections.emptyList());
        visible.add(local);
        visible.add(remote);
        GameLibrary library = new GameLibrary(root);
        library.entries.add(local);
        library.connectPc(Collections.singletonList(remote));
        ui(() -> { set("cloudSaveUi", cloud); set("library", library); set("uiLanguage", "id"); });
        try {
            File localSaves = saves(local), remoteSaves = saves(remote);
            write(local, localSaves, 1);
            write(remote, remoteSaves, 3);
            check(!new File(root, "missing-local").exists(), "missing folder is not recreated by save resolution");
            library.save();
            GameLibrary restored = new GameLibrary(root);
            check(restored.entries.size() == 1 && restored.entries.get(0).profile().getId().equals("dcas"),
                    "missing game retains its identity for reconnect");
            transferDirections(local, localSaves, remote, remoteSaves);
            restoreFromBackupList(local, localSaves, remote, remoteSaves);
            syncAll(local, localSaves, remote, remoteSaves, library);
            deletion(local, localSaves, remote, remoteSaves, library);
            layouts(local, localSaves, remote, remoteSaves);
            liveFolderRemoval();
            return checks;
        } finally {
            ui(() -> {
                call(activity, "leaveGame", new Class<?>[]{boolean.class}, false);
                AlertDialog dialog = dialog();
                if (dialog != null) dialog.dismiss();
                set("cloudSaveUi", oldCloud);
                set("library", oldLibrary);
                activity.finish();
            });
            for (GameLibrary.Entry game : new GameLibrary.Entry[]{local, remote}) {
                SaveArchive.removeTree(activity.privateSaveRoot(game).getParentFile());
            }
            SaveArchive.removeTree(new File(activity.getFilesDir(), "games/qa-storage-live"));
            SaveArchive.removeTree(root);
            prefs.edit().clear().commit();
        }
    }

    private void transferDirections(GameLibrary.Entry local, File localSaves,
                                    GameLibrary.Entry remote, File remoteSaves) throws Exception {
        ui(() -> { cloud.showGameCloudDialog(local); click("Unggah ke Cloud"); });
        await(() -> !cloud.isBusy(), "local upload");
        check(storage.files.size() == 1, "upload creates a cloud backup");
        ui(() -> { cloud.showGameCloudDialog(remote); click("Ambil dari Cloud"); positive(); });
        await(() -> !cloud.isBusy() && hasText("Konfirmasi tujuan simpanan"), "local to Remote Play confirmation");
        check(hasTextPart("Koleksi game lokal") && hasTextPart("Remote Play"), "source and destination are named");
        screenshot("local-to-remote");
        ui(() -> dialog().getButton(AlertDialog.BUTTON_NEGATIVE).performClick());
        check(read(remote, remoteSaves) == 3, "Cancel keeps remote saves");
        ui(() -> { cloud.showGameCloudDialog(remote); click("Ambil dari Cloud"); positive(); });
        await(() -> !cloud.isBusy() && hasText("Konfirmasi tujuan simpanan"), "confirmation after Cancel");
        ui(this::positive);
        await(() -> !cloud.isBusy() && readQuiet(remote, remoteSaves) == 1, "approved local to remote restore");
        write(remote, remoteSaves, 8);
        ui(() -> { cloud.showGameCloudDialog(remote); click("Unggah ke Cloud"); });
        await(() -> !cloud.isBusy(), "remote upload");
        ui(() -> { cloud.showGameCloudDialog(local); click("Ambil dari Cloud"); positive(); });
        await(() -> !cloud.isBusy() && hasText("Konfirmasi tujuan simpanan"), "remote to local confirmation");
        screenshot("remote-to-local");
        check(read(local, localSaves) == 1, "remote upload does not overwrite local saves");
        ui(this::positive);
        await(() -> !cloud.isBusy() && readQuiet(local, localSaves) == 8, "approved remote to local restore");
        check(!new File(root, "missing-local").exists(), "cloud restore uses private saves for a missing game");
        CloudSaveTarget target = CloudSaveTarget.forGame(local, localSaves);
        CloudSyncManager.RemoteBackupInfo unknown = new CloudSyncManager.RemoteBackupInfo("old", "old", "dcas", "dcas",
                "jp", 1, 1, 1, 1, CloudSaveTarget.UNKNOWN, "snapshot");
        boolean[] approved = {false};
        ui(() -> {
            call(cloud, "confirmOrigin", new Class<?>[]{GameLibrary.Entry.class, File.class,
                    CloudSyncManager.OriginConfirmationRequired.class, java.util.function.Consumer.class},
                    local, localSaves, new CloudSyncManager.OriginConfirmationRequired(storage.account.key(), target, unknown),
                    (java.util.function.Consumer<CloudSyncManager.RestoreApproval>) value -> approved[0] = true);
            check(hasTextPart("belum mencatat asal"), "legacy origin is explained");
            dialog().getButton(AlertDialog.BUTTON_NEGATIVE).performClick();
        });
        check(!approved[0], "legacy origin Cancel grants no approval");
        manager.removePending(local.id, local.language);
    }

    private void restoreFromBackupList(GameLibrary.Entry local, File localSaves,
                                       GameLibrary.Entry remote, File remoteSaves) throws Exception {
        CloudSyncManager.RemoteBackupInfo backup = manager.listCloudBackups().get(0);
        ui(() -> {
            chooseBackupDestination(backup, "Remote Play");
            check(hasTextPart(remoteSaves.getAbsolutePath()), "backup list identifies the Remote Play save folder");
            dialog().getButton(AlertDialog.BUTTON_NEGATIVE).performClick();
        });
        check(read(remote, remoteSaves) == 8, "backup list destination Cancel preserves Remote Play");
        write(local, localSaves, 5);
        ui(() -> { chooseBackupDestination(backup, "Koleksi game lokal"); positive(); });
        await(() -> !cloud.isBusy() && hasText("Konfirmasi tujuan simpanan"), "backup list checks cross-origin restore");
        ui(() -> dialog().getButton(AlertDialog.BUTTON_NEGATIVE).performClick());
        check(read(local, localSaves) == 5, "backup list origin Cancel preserves local saves");
        ui(() -> { chooseBackupDestination(backup, "Koleksi game lokal"); positive(); });
        await(() -> !cloud.isBusy() && hasText("Konfirmasi tujuan simpanan"), "backup list asks again after Cancel");
        ui(this::positive);
        await(() -> !cloud.isBusy() && readQuiet(local, localSaves) == 8, "backup list approval restores into the chosen collection");
        check(read(remote, remoteSaves) == 8, "backup list restore leaves the other collection intact");
    }

    private void chooseBackupDestination(CloudSyncManager.RemoteBackupInfo backup, String collection) {
        call(cloud, "startRestoreFromCloudList", new Class<?>[]{CloudSyncManager.RemoteBackupInfo.class}, backup);
        check(hasText("Pilih Folder Game Tujuan"), "backup list offers matching destinations");
        android.widget.ListView list = dialog().getListView();
        check(list.getCount() == 2, "backup list includes local and Remote Play destinations");
        for (int index = 0; index < list.getCount(); index++) {
            if (!list.getAdapter().getItem(index).toString().contains(collection)) continue;
            list.performItemClick(null, index, index);
            return;
        }
        throw new AssertionError("Missing backup destination " + collection);
    }

    private void syncAll(GameLibrary.Entry local, File localSaves, GameLibrary.Entry remote,
                         File remoteSaves, GameLibrary library) throws Exception {
        cloud.rememberRemoteGames(visible);
        visible.remove(remote);
        library.disconnectPc();
        manager.setGameAutoSyncEnabled(remote.id, false);
        write(remote, remoteSaves, 9);
        int uploads = storage.uploads;
        ui(() -> { cloud.showCloudPanel(); click("Sinkronkan semua game"); });
        await(() -> !cloud.isBusy() && hasTextPart("game tersinkron"), "all collections sync summary");
        check(storage.uploads == uploads + 1, "manual sync includes disconnected Remote Play with auto-sync off");
        check(hasTextPart("2 game tersinkron"), "both local and remote targets are counted");
        ui(() -> { dialog().dismiss(); cloud.showCloudPanel(); click("Sinkronkan semua game"); });
        await(() -> !cloud.isBusy() && hasTextPart("1 perlu ditinjau"), "cross-origin sync is queued for review");
        check(read(local, localSaves) == 8 && manager.reviewTargets().size() == 1, "sync all waits for approval");
        ui(this::positive);
        ui(() -> {
            check(dialog().getListView().getCount() == 1, "review queue lists the pending target");
            dialog().getListView().performItemClick(null, 0, 0);
        });
        await(() -> !cloud.isBusy() && hasText("Konfirmasi tujuan simpanan"), "review opens destination confirmation");
        ui(() -> dialog().getButton(AlertDialog.BUTTON_NEGATIVE).performClick());
        visible.add(remote);
        library.connectPc(Collections.singletonList(remote));
    }

    private void deletion(GameLibrary.Entry local, File localSaves, GameLibrary.Entry remote,
                          File remoteSaves, GameLibrary library) throws Exception {
        ui(() -> { call(activity, "showRemoteSaves", new Class<?>[]{GameLibrary.Entry.class}, remote); });
        screenshot("remote-save-menu");
        ui(() -> {
            click("Cloud Save (Google Drive)");
            check(hasTextPart("Remote Play"), "Remote Play opens its cloud controls");
            call(activity, "showRemoteSaves", new Class<?>[]{GameLibrary.Entry.class}, remote);
            click("Hapus simpanan di HP ini");
            check(hasTextPart("Google Drive tetap ada"), "delete names the preserved locations");
            dialog().getButton(AlertDialog.BUTTON_NEGATIVE).performClick();
        });
        check(read(remote, remoteSaves) == 9, "delete Cancel keeps saves");
        int backups = storage.files.size();
        ui(() -> {
            call(activity, "confirmDeleteRemoteSaves", new Class<?>[]{GameLibrary.Entry.class}, remote);
            positive();
        });
        await(() -> !Boolean.TRUE.equals(field("ioBusy")), "remote deletion finishes");
        check(!remote.profile().saveTarget(remoteSaves, 0).exists(), "approved deletion clears remote saves");
        check(read(local, localSaves) == 8, "remote deletion preserves local saves");
        check(storage.files.size() == backups, "remote deletion preserves cloud backups");
        check(manager.lastSyncTime(CloudSaveTarget.forGame(remote, remoteSaves)) == 0, "remote deletion clears its baseline");
        check(manager.lastSyncTime(CloudSaveTarget.forGame(local, localSaves)) > 0, "remote deletion preserves local baseline");
    }

    private void liveFolderRemoval() throws Exception {
        File data = new File(root, "live-game/AdvData");
        GalleryPreviewChecks.fixture(data, 0xaab6);
        GameLibrary.Entry game = local("qa-storage-live", "live-game/AdvData", "Storage fixture", "dc4");
        File external = saves(game);
        ui(() -> {
            call(activity, "dc4Configure", new Class<?>[]{String.class,String.class,String.class,String.class,String.class},
                    external.getAbsolutePath(), "", "windows-31j", "", "jp");
            check(Boolean.TRUE.equals(call(activity, "dc4Init", new Class<?>[]{String.class}, game.path)), "native fixture starts");
            set("selected", game); set("initialized", true); set("activeSaveDir", external);
            set("inLibrary", false); set("surfaceReady", true); set("resumed", true);
            set("pauseCheckpoint", new File(root, "pause.dc4save").getAbsolutePath());
            try { SaveFileAccess.beginGame(activity, external, activity.privateSaveRoot(game)); }
            catch (Exception error) { throw new AssertionError(error); }
            call(activity, "dc4SetPaused", new Class<?>[]{boolean.class,String.class}, true, "");
        });
        SaveArchive.removeTree(data.getParentFile());
        ui(() -> call(activity, "startRendering", new Class<?>[0]));
        check(!data.getParentFile().exists(), "resuming after manual removal does not recreate the game folder");
        check(Boolean.TRUE.equals(field("inLibrary")) && Boolean.FALSE.equals(field("initialized")), "missing live game returns to library");
        check(new File(SharedSaves.directory(activity.privateSaveRoot(game)), "read-lines.txt").isFile(),
                "native shutdown preserves progress in private storage");
    }

    private GameLibrary.Entry local(String id, String path, String title, String profile) throws IOException {
        GameLibrary.Entry game = GameLibrary.remote(activity.getFilesDir(), "d".repeat(64), title, profile, Collections.emptyList());
        game.remote = false;
        game.id = id; game.path = new File(root, path).getAbsolutePath(); game.title = title;
        return game;
    }

    private void layouts(GameLibrary.Entry local, File localSaves, GameLibrary.Entry remote, File remoteSaves) throws Exception {
        Configuration initial = new Configuration(activity.getResources().getConfiguration());
        SystemClock.sleep(3500);
        try {
            for (String language : new String[]{"en", "id", "jp"}) {
                ui(() -> {
                    Configuration config = new Configuration(initial);
                    config.fontScale = 2f;
                    activity.getResources().updateConfiguration(config, activity.getResources().getDisplayMetrics());
                    set("uiLanguage", language);
                    CloudSyncManager.RemoteBackupInfo backup = new CloudSyncManager.RemoteBackupInfo("layout", "layout", "dcas", "dcas",
                            "jp", 1, 1, 1, 1, CloudSaveTarget.REMOTE_PLAY, "layout");
                    call(cloud, "confirmOrigin", new Class<?>[]{GameLibrary.Entry.class, File.class,
                            CloudSyncManager.OriginConfirmationRequired.class, java.util.function.Consumer.class},
                            local, localSaves, new CloudSyncManager.OriginConfirmationRequired(storage.account.key(),
                                    CloudSaveTarget.forGame(local, localSaves), backup),
                            (java.util.function.Consumer<CloudSyncManager.RestoreApproval>) value -> {});
                    dialog().getWindow().setLayout(ArisaUi.dp(activity, 320), ViewGroup.LayoutParams.WRAP_CONTENT);
                });
                screenshot("origin-" + language + "-font200-width320");
                if ("jp".equals(language)) {
                    ui(() -> {
                        View message = dialog().findViewById(android.R.id.message);
                        while (!(message instanceof ScrollView) && message.getParent() instanceof View parent) message = parent;
                        check(message instanceof ScrollView, "long confirmation has a scroll container");
                        ScrollView scroll = (ScrollView) message;
                        scroll.scrollTo(0, scroll.getChildAt(0).getBottom());
                        check(scroll.getScrollY() + scroll.getHeight() >= scroll.getChildAt(0).getBottom(),
                                "long confirmation can reach its final line");
                    });
                    screenshot("origin-jp-font200-width320-bottom");
                }
                test.sendKeyDownUpSync(KeyEvent.KEYCODE_TAB);
                ui(() -> {
                    verifyText(dialog().getWindow().getDecorView());
                    check(dialog().getButton(AlertDialog.BUTTON_NEGATIVE).requestFocus(), "Cancel is keyboard focusable");
                    check(dialog().getButton(AlertDialog.BUTTON_NEGATIVE).isFocused()
                            && dialog().getButton(AlertDialog.BUTTON_NEGATIVE).getBackground().isStateful(),
                            "Cancel exposes its native keyboard focus state");
                });
                if ("en".equals(language)) screenshot("origin-keyboard-focus");
                test.sendKeyDownUpSync(KeyEvent.KEYCODE_ENTER);
                ui(() -> check(!dialog().isShowing(), "Enter activates Cancel"));
            }
            ui(() -> { dialog().setCancelable(false); dialog().show(); });
            test.sendKeyDownUpSync(KeyEvent.KEYCODE_ESCAPE);
            ui(() -> {
                check(dialog().isShowing(), "Escape respects a non-cancelable dialog");
                dialog().setCancelable(true);
            });
            test.sendKeyDownUpSync(KeyEvent.KEYCODE_ESCAPE);
            ui(() -> check(!dialog().isShowing(), "Escape dismisses confirmation"));
        } finally {
            ui(() -> { activity.getResources().updateConfiguration(initial, activity.getResources().getDisplayMetrics()); set("uiLanguage", "id"); });
        }
    }

    private void verifyText(View view) {
        if (view instanceof TextView label && label.getVisibility() == View.VISIBLE && label.getLayout() != null) {
            for (int line = 0; line < label.getLayout().getLineCount(); line++) {
                check(label.getLayout().getEllipsisCount(line) == 0, "text remains visible " + label.getText());
                check(label.getLayout().getLineMax(line) <= label.getWidth() - label.getPaddingLeft() - label.getPaddingRight() + 2,
                        "text fits horizontally " + label.getText());
            }
        }
        if (view instanceof ViewGroup group) for (int i = 0; i < group.getChildCount(); i++) verifyText(group.getChildAt(i));
    }

    private File saves(GameLibrary.Entry game) {
        return (File) call(activity, "savesDir", new Class<?>[]{GameLibrary.Entry.class,String.class}, game, game.language);
    }

    private void write(GameLibrary.Entry game, File dir, int value) throws Exception {
        dir.mkdirs(); Files.write(game.profile().saveTarget(dir, 0).toPath(), new byte[]{(byte)value});
    }
    private int read(GameLibrary.Entry game, File dir) throws Exception { return Files.readAllBytes(game.profile().saveTarget(dir, 0).toPath())[0]; }
    private int readQuiet(GameLibrary.Entry game, File dir) { try { return read(game, dir); } catch (Exception error) { return -1; } }
    private void positive() { check(dialog().getButton(AlertDialog.BUTTON_POSITIVE).performClick(), "positive action"); }
    private AlertDialog dialog() { return (AlertDialog)field("settingsDialog"); }

    private void click(String label) {
        View view = find(dialog().getWindow().getDecorView(), label, false);
        check(view != null, "control exists " + label);
        while (!view.isClickable() && view.getParent() instanceof View parent) view = parent;
        check(view.performClick(), "control works " + label);
    }
    private boolean hasText(String text) { return dialog() != null && dialog().isShowing() && find(dialog().getWindow().getDecorView(), text, false) != null; }
    private boolean hasTextPart(String text) { return dialog() != null && dialog().isShowing() && find(dialog().getWindow().getDecorView(), text, true) != null; }
    private View find(View view, String text, boolean partial) {
        if (view instanceof TextView label && (partial ? label.getText().toString().contains(text) : text.contentEquals(label.getText()))) return view;
        if (view instanceof ViewGroup group) for (int i=0;i<group.getChildCount();i++) {
            View result = find(group.getChildAt(i), text, partial); if(result != null) return result;
        }
        return null;
    }
    private void await(BooleanSupplier ready, String message) {
        long end = SystemClock.uptimeMillis() + 20000;
        while (SystemClock.uptimeMillis() < end) {
            test.waitForIdleSync();
            boolean[] done = {false};
            test.runOnMainSync(() -> done[0] = ready.getAsBoolean());
            if (done[0]) { checks++; return; }
            SystemClock.sleep(50);
        }
        throw new AssertionError("Timed out after " + checks + " checks for " + message + " · " + messages);
    }
    private void screenshot(String name) throws Exception {
        test.waitForIdleSync(); SystemClock.sleep(4500);
        Bitmap bitmap = test.getUiAutomation().takeScreenshot();
        File folder = new File(activity.getExternalFilesDir(null), "cloud-save-checks"); folder.mkdirs();
        try (FileOutputStream out = new FileOutputStream(new File(folder,name + ".png"))) { bitmap.compress(Bitmap.CompressFormat.PNG,100,out); }
        finally { bitmap.recycle(); }
    }
    private void ui(Runnable action) {
        Throwable[] error = {null}; test.runOnMainSync(() -> { try { action.run(); } catch(Throwable failure) { error[0]=failure; } });
        if(error[0] != null) throw new AssertionError("After " + checks + " checks · " + error[0],error[0]); test.waitForIdleSync();
    }
    private Object field(String name) { try { Field f=Arisa32Activity.class.getDeclaredField(name);f.setAccessible(true);return f.get(activity); } catch(Exception e){throw new AssertionError(e);} }
    private void set(String name,Object value) { try { Field f=Arisa32Activity.class.getDeclaredField(name);f.setAccessible(true);f.set(activity,value); } catch(Exception e){throw new AssertionError(e);} }
    private Object call(Object target,String name,Class<?>[] types,Object... values) {
        try { Method m=target.getClass().getDeclaredMethod(name,types);m.setAccessible(true);return m.invoke(target,values); }
        catch(Exception error){throw new AssertionError(name,error);}
    }
    private void check(boolean condition,String message) { checks++; if(!condition)throw new AssertionError(message); }

    private final class UiHost implements CloudSaveUi.Host {
        public Arisa32Activity activity(){return activity;}
        public String appLanguage(){return (String)field("uiLanguage");}
        public String tr(String en,String id,String jp){return activity.tr(en,id,jp);}
        public void notifyUser(String message){messages.add(message);}
        public void refreshLibraryIfVisible(){}
        public File resolveSavesDir(GameLibrary.Entry game){return saves(game);}
        public String displayTitle(GameLibrary.Entry game){return game.title;}
        public List<GameLibrary.Entry> libraryEntries(){return new ArrayList<>(visible);}
        public AlertDialog.Builder dialog(){return new ArisaUi.DialogBuilder(activity,this::trackDialog);}
        public void trackDialog(AlertDialog dialog){set("settingsDialog",dialog);}
        public void showSheet(String title,LinearLayout body){dismissSettings();call(activity,"sheet",new Class<?>[]{String.class,LinearLayout.class},title,body);}
        public void dismissSettings(){AlertDialog open=CloudSaveChecks.this.dialog();if(open!=null)open.dismiss();}
    }

    private static final class Storage implements CloudSaveStorage {
        final GoogleDriveCloudClient.AccountInfo account = new GoogleDriveCloudClient.AccountInfo("qa", "qa@example.invalid", "QA fixture");
        final Map<String,GoogleDriveCloudClient.RemoteFile> files = new LinkedHashMap<>();
        final Map<String,byte[]> contents = new HashMap<>();
        int uploads;
        public boolean isSignedIn(){return true;}
        public GoogleDriveCloudClient.AccountInfo currentAccount(){return account;}
        public void signOut(){}
        public synchronized GoogleDriveCloudClient.RemoteFile findAppDataFile(String name){return files.get(name);}
        public synchronized List<GoogleDriveCloudClient.RemoteFile> listAppDataFiles(){return new ArrayList<>(files.values());}
        public synchronized void deleteAppDataFile(String id){files.values().removeIf(file->file.id.equals(id));contents.remove(id);}
        public synchronized byte[] downloadFile(String id){return contents.get(id).clone();}
        public synchronized GoogleDriveCloudClient.RemoteFile uploadAppDataFile(String id,String name,byte[] bytes,Map<String,String> props){
            uploads++;if(id==null)id=UUID.randomUUID().toString();
            GoogleDriveCloudClient.RemoteFile file=new GoogleDriveCloudClient.RemoteFile(id,name,bytes.length,"",new HashMap<>(props));
            files.put(name,file);contents.put(id,bytes.clone());return file;
        }
    }
}
