package org.dc4engine;

import android.app.Activity;
import android.app.AlertDialog;
import android.app.Instrumentation;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.res.Configuration;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Rect;
import android.os.SystemClock;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewGroup;
import android.widget.Button;
import android.widget.ListView;
import android.widget.ProgressBar;
import android.widget.TextView;
import java.io.File;
import java.lang.reflect.Field;
import java.lang.reflect.Method;
import java.nio.file.Files;
import java.util.Collections;

final class BridgeLibraryChecks {
    private final UpdateDialogChecks host;
    private final Arisa32Activity activity;
    private final GameLibrary library;
    private GameLibrary.Entry game;
    private ViewGroup card;

    BridgeLibraryChecks(UpdateDialogChecks host, Arisa32Activity activity) {
        this.host = host;
        this.activity = activity;
        library = (GameLibrary) field("library", null);
    }

    void run() throws Exception {
        check(activity.getPackageName().equals("org.dc4engine.updateqa"), "isolated library");
        int localCount = library.entries.size();
        game = remote(true);
        activity.getSharedPreferences(game.id, 0).edit().clear().commit();
        File root = new File(activity.getFilesDir(), "games/" + game.id);
        SaveArchive.removeTree(root);
        try {
            ScenarioTitleChecks.run(activity, new File(root, "scenario-titles"));
            checkSlotLanguages(root);
            ui(() -> {
                library.connectPc(Collections.singletonList(game));
                layouts();
                preparation();
                field("uiLanguage", "en");
                card = card(game, 393);
                check(find(card, "LANGUAGE") != null && find(card, "REMOVE") == null, "PC actions");
                manage();
                check(index("Game language") >= 0 && index("Choose dialogue font") >= 0, "language and font");
                for (String section : new String[]{"Import", "Remove", "Delete", "Cloud Save", "Export saves"}) {
                    check(index(section) == -1, "no local command: " + section);
                }
                select("Choose dialogue font");
                check(dialog().getListView().getCount() == 3, "default, system and bundled fonts");
                select("System default");
                manage();
                select("Dialogue font size");
                select("21");
                manage();
                select("Visual effect");
                select("Low");
                manage();
                select("Full screen");
                select("On");
                manage();
                select("Cursor mode");
                select("On");
                manage();
                select("Screen mode");
                select("Stretch");
                check(game.cursorEnabled && game.fullscreen && game.fontSize == 21
                        && game.visualEffectLevel == 1 && game.stretchToScreen, "display choices applied");
                manage();
                select("Remote Play saves");
                Button export = dialog().getButton(AlertDialog.BUTTON_POSITIVE);
                check(export == null || export.getVisibility() != View.VISIBLE, "empty export hidden");
                check(dialog().getButton(AlertDialog.BUTTON_NEUTRAL).performClick(), "restore available on empty folder");
            });
            verifyPicker(Intent.ACTION_OPEN_DOCUMENT, "Choose ZIP");
            File legacy = new File(root, "saves/id/DC2PC00.dat");
            Files.createDirectories(legacy.getParentFile().toPath());
            Files.write(legacy.toPath(), new byte[]{7});
            File shared = saves("jp");
            check(shared.equals(new File(root, "saves/shared")) && shared.equals(saves("id"))
                    && shared.equals(saves("en")), "one folder across languages");
            File quick = game.profile().resolveQuickSaveFile(shared);
            check(Files.readAllBytes(quick.toPath())[0] == 7 && legacy.isFile(), "upgrade retains the original");
            ui(() -> {
                check(card.performLongClick(), "long press opens Manage");
                check(index("Export v0.8.9 saves") >= 0, "previous saves can be exported");
                select("Remote Play saves");
            });
            verifyPicker(Intent.ACTION_CREATE_DOCUMENT, "Export ZIP");
            ui(() -> {
                game.remoteLanguageChosen = true;
                game.language = "id";
                BridgePreferences.save(activity, game);
                manage();
                select("Remote Play saves");
                AlertDialog opened = dialog();
                call("closeBridge", new Class<?>[0]);
                check(!opened.isShowing() && !library.pcConnected() && library.visibleEntries().size() == localCount, "disconnect");
                check(field("documentGame", null) == null, "pending document cleared");
            });
            check(Files.readAllBytes(quick.toPath())[0] == 7, "disconnect preserves remote saves");
            GameLibrary.Entry next = remote(true), missing = remote(false);
            ui(() -> {
                BridgePreferences.restore(activity, next);
                BridgePreferences.restore(activity, missing);
                check(next.remoteLanguageChosen && next.language.equals("id") && next.stretchToScreen
                        && next.font.equals("SYSTEM_DEFAULT") && next.cursorEnabled && next.fullscreen
                        && next.fontSize == 21 && next.visualEffectLevel == 1, "preferences after reconnect");
                check(!missing.remoteLanguageChosen && missing.language.equals("jp"), "missing patch fallback");
                check(find(card(missing, 393), "LANGUAGE") != null, "original language available without a patch");
                library.connectPc(Collections.singletonList(next));
                check(quick.equals(next.profile().resolveQuickSaveFile(new File(activity.privateSaveRoot(next), "shared"))),
                        "reconnect uses the same quick save");
                find(card, "MANAGE").performClick();
                check(field("settingsDialog", null) == null, "stale card rejected");
            });
            remoteLanguagesAndFailures(missing);
            pingMeter();
            ui(() -> {
                field("uiLanguage", "id");
                CloudSaveUi cloud = (CloudSaveUi) field("cloudSaveUi", null);
                check(cloud.handleActivityResult(CloudSaveUi.REQUEST_PICK_ACCOUNT, Activity.RESULT_CANCELED, null),
                        "handle an empty sign-in result");
                check(dialog().isShowing() && find(dialog().getWindow().getDecorView(),
                        "Proses masuk belum selesai. Pilih kembali akun Google Anda.") != null,
                        "empty sign-in result explains how to retry");
                dialog().dismiss();
            });
        } finally {
            ui(() -> {
                call("closeBridge", new Class<?>[0]);
                activity.finish();
            });
            SaveArchive.removeTree(root);
        }
    }

    private void checkSlotLanguages(File root) throws Exception {
        GameLibrary.Entry sample = GameLibrary.remote(root, "b".repeat(64), "PC game", "dc2pc",
                java.util.Arrays.asList("id", "en"));
        File slot = new File(root, "DC2PC02.dat");
        byte[] data = new byte[0x2B20];
        data[0] = 1;
        data[4] = 'A';
        Files.createDirectories(root.toPath());
        Files.write(slot.toPath(), data);
        writeTitle(sample.path, 'J');
        writeTitle(sample.indonesian, 'I');
        writeTitle(sample.english, 'E');
        Field selected = Arisa32Activity.class.getDeclaredField("selected");
        selected.setAccessible(true);
        Object previous = selected.get(activity);
        try {
            selected.set(activity, sample);
            String[] languages = {"id", "jp", "en", "id"};
            for (int i = 0; i < languages.length; i++) {
                sample.language = languages[i];
                Object title = call("resolveSlotExcerpt", new Class<?>[]{File.class, int.class}, slot, 1);
                check(String.valueOf("IJEI".charAt(i)).equals(title), "slot caption in " + languages[i]);
            }
            check(java.util.Arrays.equals(data, Files.readAllBytes(slot.toPath())), "language leaves save unchanged");
        } finally {
            selected.set(activity, previous);
        }
    }

    private static void writeTitle(String data, char caption) throws Exception {
        File mes = new File(data, "MES/sce_01.mes");
        Files.createDirectories(mes.getParentFile().toPath());
        Files.write(mes.toPath(), new byte[]{0,0,0,0,0x69,(byte)0x99, 0x42,'s','c','e','0',0,
                0x45,(byte)caption,0, 0x35,'s','c','e','0',0, 0x2e,1,'a',0,0});
    }

    private static Object bridgeField(BridgeUi bridge, String name, Object value) {
        try {
            Field f = BridgeUi.class.getDeclaredField(name);
            f.setAccessible(true);
            if (value != null) f.set(bridge, value);
            return f.get(bridge);
        } catch (ReflectiveOperationException e) { throw new AssertionError(name, e); }
    }

    private static BridgeClient offlineClient() throws Exception {
        return new BridgeClient(BridgeCode.scan("ARISA32:1:YCUGIBAAAEBAGBAFAYDQQCIKBMGA2DQPCAIREEYU"),
                () -> { throw new AssertionError("fixture must stay offline"); });
    }

    private void remoteLanguagesAndFailures(GameLibrary.Entry missing) throws Exception {
        android.content.SharedPreferences auth = activity.getSharedPreferences("arisa32_cloud_auth", 0);
        BridgeClient client = offlineClient();
        Method failed = BridgeUi.class.getDeclaredMethod("launchFailed", Exception.class);
        failed.setAccessible(true);
        GameLibrary.Entry dc4 = GameLibrary.remote(activity.getFilesDir(), "c".repeat(64), "D.C.4", "dc4",
                java.util.Arrays.asList("id", "en"));
        GameLibrary.Entry ds = GameLibrary.remote(activity.getFilesDir(), "d".repeat(64), "Dal Segno", "dal_segno",
                java.util.Arrays.asList("jp", "id"));
        try {
            auth.edit().putString("account_email", "test@example.invalid").putString("account_id", "qa").commit();
            ui(() -> {
                BridgeUi bridge = new BridgeUi(activity, (CloudSaveUi) field("cloudSaveUi", null));
                bridgeField(bridge, "client", client);
                set("bridge", bridge);
                library.connectPc(java.util.Arrays.asList(dc4, ds, missing));
                for (GameLibrary.Entry entry : new GameLibrary.Entry[]{dc4, ds}) {
                    for (String code : new String[]{"id", "en", "jp"}) {
                        card = card(entry, 393);
                        manage();
                        select("Game language");
                        AlertDialog picker = (AlertDialog) bridgeField(bridge, "dialog", null);
                        ListView list = picker.getListView();
                        int i = entry.languages().indexOf(code);
                        check(picker.isShowing() && list.getCount() == 3 && i >= 0, "all languages for " + entry.title);
                        check(activity.contentName(entry, code).contentEquals(list.getItemAtPosition(i).toString()), "option " + code);
                        check(list.performItemClick(null, i, i) && entry.remoteLanguageChosen && entry.language.equals(code), "select " + code);
                        check(find(card(entry, 393), entry.languageBadge()) != null, "badge after choosing " + code);
                    }
                }
                for (String language : new String[]{"en", "id", "jp"}) {
                    field("uiLanguage", language);
                    check(find(card(missing, 393), activity.tr("LANGUAGE", "BAHASA", "言語")).performClick(), "language button");
                    AlertDialog info = (AlertDialog) bridgeField(bridge, "dialog", null);
                    check(info.isShowing() && info.getListView() == null, "original only " + language);
                    info.dismiss();
                }
                field("uiLanguage", "en");
                for (Exception e : new Exception[]{new java.net.SocketTimeoutException(), new BridgeClient.Rejected(423, "borrow/0"),
                        new BridgeClient.Rejected(412, "borrow/0"), new BridgeAccount.Unavailable()}) {
                    bridgeField(bridge, "launch", new BridgePreparation(activity));
                    try { failed.invoke(bridge, e); }
                    catch (ReflectiveOperationException error) { throw new AssertionError(error); }
                    check(bridgeField(bridge, "launch", null) == null && library.pcIndex(dc4) == 0
                            && library.pcIndex(ds) == 1 && field("bridge", null) == bridge, "recover from " + e);
                    ((AlertDialog) bridgeField(bridge, "dialog", null)).dismiss();
                }
                auth.edit().clear().apply();
                call("selectRemote", new Class<?>[]{GameLibrary.Entry.class, boolean.class}, dc4, false);
                check(!library.pcConnected() && field("bridge", null) == null, "sign-out removes PC cards");
            });
        } finally {
            client.close();
            auth.edit().clear().commit();
        }
    }

    private void preparation() {
        for (String language : new String[]{"en", "id", "jp"}) {
            field("uiLanguage", language);
            BridgePreparation progress = new BridgePreparation(activity);
            AlertDialog shown = new ArisaUi.DialogBuilder(activity).setTitle(game.title).setView(progress.view).show();
            try {
                ViewGroup body = (ViewGroup) progress.view.getChildAt(0);
                ProgressBar bar = null;
                for (int i = 0; i < body.getChildCount(); i++) {
                    if (body.getChildAt(i) instanceof ProgressBar found) bar = found;
                }
                check(bar != null && bar.isIndeterminate(), "old PC without progress");
                TextView counts = (TextView) body.getChildAt(body.getChildCount() - 1);
                check(counts.getVisibility() == View.GONE, "no guessed totals");
                progress.update(BridgeProgress.parse("scan 500 9"));
                String files = activity.tr("Files", "Berkas", "ファイル");
                String folders = activity.tr("Folders", "Folder", "フォルダー");
                check(counts.getVisibility() == View.VISIBLE && bar.isIndeterminate()
                        && (files + "  500\n" + folders + "  9").contentEquals(counts.getText()), "counting " + language);
                progress.update(BridgeProgress.parse("check 8192 25800 57 112"));
                check(!bar.isIndeterminate() && bar.getMax() == 25912 && bar.getProgress() == 8249, "combined progress");
                String formatted = language.equals("id") ? "8.192 / 25.800" : "8,192 / 25,800";
                check((files + "  " + formatted + "\n" + folders + "  57 / 112").contentEquals(counts.getText()), "totals " + language);
                progress.update(BridgeProgress.parse("scan 500 9"));
                check(bar.getProgress() == 8249, "ignore delayed scan");
                progress.update(BridgeProgress.parse("check 25800 25800 112 112"));
                progress.readingIndex();
                String index = ((TextView) body.getChildAt(0)).getText().toString();
                progress.update(BridgeProgress.parse("check 8192 25800 57 112"));
                check(bar.getProgress() == bar.getMax() && find(body, index) != null, "ignore late progress");
            } finally { shown.dismiss(); }
        }
    }

    private void wifiIcon(BridgePingMeter meter, int latency) {
        Bitmap image = Bitmap.createBitmap(meter.getWidth(), meter.getHeight(), Bitmap.Config.ARGB_8888);
        try {
            meter.draw(new Canvas(image));
            int color = latency == 14 ? 0xff63e6a2 : latency == 95 ? 0xffffad52 : 0xffff727a;
            int x = ArisaUi.dp(activity, 15);
            int segments = 0;
            boolean lit = false;
            for (int y = 0; y < image.getHeight(); ++y) {
                boolean next = image.getPixel(x, y) == color;
                if (next && !lit) ++segments;
                lit = next;
            }
            check(segments == BridgePing.bars(latency) + 1, "colored Wi-Fi arcs and dot " + latency);
        } finally { image.recycle(); }
    }

    private void pingMeter() throws Exception {
        BridgeClient client = offlineClient();
        android.content.SharedPreferences prefs = activity.getSharedPreferences("launcher", 0);
        ui(() -> {
            call("closeBridge", new Class<?>[0]);
            prefs.edit().remove(BridgePingMeter.PREFERENCE).apply();
            BridgeUi ui = new BridgeUi(activity, (CloudSaveUi) field("cloudSaveUi", null));
            bridgeField(ui, "client", client);
            set("bridge", ui);
            set("selected", game);
            set("inLibrary", false);
            set("initializationFailed", true);
            call("createGameSurface", new Class<?>[0]);
            check(meter().getVisibility() == View.GONE, "hidden while loading");
            View overlay = (View) field("launchOverlay", null);
            ((ViewGroup) overlay.getParent()).removeView(overlay);
            set("launchOverlay", null);
            set("running", true);
            call("updatePingMeter", new Class<?>[0]);
        });
        check(field("renderThread", null) == null, "offline meter does not start the engine");
        for (int latency : new int[]{14, 95, 201}) {
            long start = SystemClock.elapsedRealtime();
            SystemClock.sleep(latency);
            client.ping.received(start, start + latency);
            SystemClock.sleep(550);
            ui(() -> {
                BridgePingMeter meter = meter();
                check(meter.isShown() && (latency + " ms").contentEquals(meter.getText()), "live ping " + latency);
                check(!meter.isFocusable() && !meter.isClickable(), "no input focus");
                MotionEvent tap = MotionEvent.obtain(0, 0, MotionEvent.ACTION_DOWN, 3, 3, 0);
                try { check(!meter.dispatchTouchEvent(tap), "game receives taps"); }
                finally { tap.recycle(); }
                View parent = (View) meter.getParent();
                int right = parent.getWidth() - parent.getPaddingRight() - meter.getRight();
                int bottom = parent.getHeight() - parent.getPaddingBottom() - meter.getBottom();
                check(right >= ArisaUi.dp(activity, 10) && right <= ArisaUi.dp(activity, 64)
                        && bottom == ArisaUi.dp(activity, 12), "bottom right, within safe area");
                check(meter.getLayout().getEllipsisCount(0) == 0, "unclipped latency");
                wifiIcon(meter, latency);
            });
        }
        ui(() -> call("updateGalleryBack", new Class<?>[]{boolean.class}, true));
        ui(() -> {
            View gallery = (View) field("galleryBack", null);
            check(gallery.isShown() && gallery.getTop() > meter().getBottom(), "clear of gallery controls");
            call("updateGalleryBack", new Class<?>[]{boolean.class}, false);
            for (String language : new String[]{"en", "id", "jp"}) {
                field("uiLanguage", language);
                pingOption(false);
                check(!meter().isShown() && !prefs.getBoolean(BridgePingMeter.PREFERENCE, true), "hidden and saved");
                call("updatePingMeter", new Class<?>[0]);
                check(!meter().isShown(), "stays hidden");
                pingOption(true);
                check(meter().isShown() && prefs.getBoolean(BridgePingMeter.PREFERENCE, false), "active and saved");
            }
            set("resumed", false);
            call("updatePingMeter", new Class<?>[0]);
            check(!meter().isShown(), "paused");
            set("resumed", true);
            call("updatePingMeter", new Class<?>[0]);
            check(meter().isShown() && "… ms".contentEquals(meter().getText()), "fresh sample required");
            set("running", false);
            call("leaveGame", new Class<?>[]{boolean.class}, false);
            check(meter() == null, "removed on exit");
            GameLibrary.Entry local = new GameLibrary.Entry();
            local.title = "Local";
            local.path = activity.getCacheDir().getAbsolutePath();
            local.id = "b".repeat(64);
            set("selected", local);
            set("inLibrary", false);
            set("initializationFailed", true);
            call("createGameSurface", new Class<?>[0]);
            check(meter() == null, "no meter for local game with PC connected");
            field("uiLanguage", "en");
            call("showExtras", new Class<?>[]{boolean.class}, false);
            check(find(dialog().getWindow().getDecorView(), "Show ping") == null, "no local setting");
            dialog().dismiss();
        });
    }

    private BridgePingMeter meter() { return (BridgePingMeter) field("pingMeter", null); }

    private void pingOption(boolean enabled) {
        call("showExtras", new Class<?>[]{boolean.class}, false);
        String name = activity.tr("Show ping", "Tampilkan ping", "Pingを表示");
        View option = find(dialog().getWindow().getDecorView(), name);
        check(option != null, "remote ping option " + name);
        while (!option.isClickable()) option = (View) option.getParent();
        check(option.isFocusable() && option.performClick(), "open " + name);
        check(dialog().getListView().getCheckedItemPosition() == (enabled ? 1 : 0), "current selection");
        select(enabled ? activity.tr("On", "Aktif", "オン") : activity.tr("Off", "Nonaktif", "オフ"));
    }

    private void set(String name, Object value) {
        try {
            Field field = Arisa32Activity.class.getDeclaredField(name);
            field.setAccessible(true);
            field.set(activity, value);
        } catch (ReflectiveOperationException e) { throw new AssertionError(name, e); }
    }

    private void layouts() {
        GameLibrary.Entry local = new GameLibrary.Entry();
        local.title = game.title;
        local.id = "b".repeat(64);
        local.path = activity.getCacheDir().getAbsolutePath();
        Configuration initial = new Configuration(activity.getResources().getConfiguration());
        try {
            for (float scale : new float[]{1.15f, 2f}) {
                Configuration config = new Configuration(initial);
                config.fontScale = scale;
                activity.getResources().updateConfiguration(config, activity.getResources().getDisplayMetrics());
                for (String language : new String[]{"en", "id", "jp"}) {
                    field("uiLanguage", language);
                    for (int width : new int[]{320, 393, 640}) {
                        ViewGroup pc = card(game, width), phone = card(local, width);
                        Rect badge = bounds(pc, game.languageBadge()), tag = bounds(pc, "Remote Play");
                        check(badge.right == bounds(phone, local.languageBadge()).right, "language aligned at " + width);
                        check(tag.right < badge.left || tag.bottom < badge.top, "tags separated at " + width + " " + tag + " " + badge);
                        if (scale == 1.15f && width == 393) {
                            check(tag.top == badge.top && tag.right < badge.left, "tags beside each other");
                            check(bounds(pc, activity.tr("LAUNCH", "JALANKAN", "起動")).top ==
                                    bounds(pc, activity.tr("MANAGE", "KELOLA", "管理")).top, "buttons beside each other");
                        }
                    }
                }
            }
        } finally {
            activity.getResources().updateConfiguration(initial, activity.getResources().getDisplayMetrics());
        }
    }

    private ViewGroup card(GameLibrary.Entry entry, int width) {
        ViewGroup view = (ViewGroup) call("libraryCard", new Class<?>[]{GameLibrary.Entry.class}, entry);
        view.measure(View.MeasureSpec.makeMeasureSpec(ArisaUi.dp(activity, width - 52), View.MeasureSpec.EXACTLY), 0);
        view.layout(0, 0, view.getMeasuredWidth(), view.getMeasuredHeight());
        verifyLabels(view);
        return view;
    }

    private void verifyLabels(ViewGroup parent) {
        for (int i = 0; i < parent.getChildCount(); i++) {
            View child = parent.getChildAt(i);
            check(child.getLeft() >= 0 && child.getRight() <= parent.getWidth(), "card overflow");
            if (child instanceof ViewGroup group) verifyLabels(group);
            if (child instanceof Button button) {
                check(button.isFocusable() && button.isClickable() && button.getHeight() >= ArisaUi.dp(activity, 44), "tap target");
                check(button.getLineCount() == 1 && button.getLayout().getEllipsisCount(0) == 0, "button fits: " + button.getText());
            }
        }
    }

    private void verifyPicker(String action, String label) throws Exception {
        IntentFilter filter = new IntentFilter(action);
        filter.addCategory(Intent.CATEGORY_OPENABLE);
        filter.addDataType("application/zip");
        Instrumentation.ActivityMonitor monitor = host.addMonitor(filter,
                new Instrumentation.ActivityResult(Activity.RESULT_CANCELED, null), true);
        try {
            host.waitForIdleSync();
            ui(() -> {
                Button button = dialog().getButton(AlertDialog.BUTTON_POSITIVE);
                check(label.contentEquals(button.getText()), "Expected " + label + ", got " + button.getText());
                check(button.performClick(), label);
            });
            host.waitForIdleSync();
            check(monitor.getHits() == 1, "ZIP picker: " + action);
        } finally {
            host.removeMonitor(monitor);
        }
    }

    private static Rect bounds(ViewGroup card, String label) {
        TextView view = find(card, label);
        check(view != null && view.getLineCount() == 1, "single line: " + label);
        Rect r = new Rect();
        view.getDrawingRect(r);
        card.offsetDescendantRectToMyCoords(view, r);
        return r;
    }

    private static TextView find(View root, String label) {
        if (root instanceof TextView text && label.contentEquals(text.getText())) return text;
        if (!(root instanceof ViewGroup group)) return null;
        for (int i = 0; i < group.getChildCount(); ++i) {
            TextView found = find(group.getChildAt(i), label);
            if (found != null) return found;
        }
        return null;
    }

    private void manage() {
        check(find(card, "MANAGE").performClick() && dialog().isShowing(), "Manage opens");
    }

    private int index(String prefix) {
        ListView list = dialog().getListView();
        for (int i = 0; i < list.getCount(); ++i) if (list.getItemAtPosition(i).toString().startsWith(prefix)) return i;
        return -1;
    }

    private void select(String label) {
        int i = index(label);
        check(i >= 0 && dialog().getListView().performItemClick(null, i, i), label);
    }

    private AlertDialog dialog() { return (AlertDialog) field("settingsDialog", null); }

    private GameLibrary.Entry remote(boolean withPatch) throws Exception {
        return GameLibrary.remote(activity.getFilesDir(), "a".repeat(64), "PC game", "dc2pc",
                withPatch ? Collections.singletonList("id") : Collections.emptyList());
    }

    private File saves(String language) {
        return (File) call("savesDir", new Class<?>[]{GameLibrary.Entry.class, String.class}, game, language);
    }

    private Object call(String name, Class<?>[] types, Object... args) {
        try {
            Method method = Arisa32Activity.class.getDeclaredMethod(name, types);
            method.setAccessible(true);
            return method.invoke(activity, args);
        } catch (ReflectiveOperationException e) { throw new AssertionError(name, e); }
    }

    private Object field(String name, String language) {
        try {
            Field field = Arisa32Activity.class.getDeclaredField(name);
            field.setAccessible(true);
            if (language != null) field.set(activity, language);
            return field.get(activity);
        } catch (ReflectiveOperationException e) { throw new AssertionError(name, e); }
    }

    private void ui(Runnable action) { host.runUi(action); host.waitForIdleSync(); }

    private static void check(boolean result, String message) {
        if (!result) throw new AssertionError(message);
    }
}
