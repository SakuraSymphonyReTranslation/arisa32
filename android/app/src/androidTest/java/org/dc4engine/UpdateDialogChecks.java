package org.dc4engine;

import android.app.Activity;
import android.app.AlertDialog;
import android.app.Instrumentation;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.res.Configuration;
import android.graphics.Bitmap;
import android.graphics.Rect;
import android.os.Bundle;
import android.os.SystemClock;
import android.provider.Settings;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowManager;
import android.widget.ScrollView;
import android.widget.TextView;

import java.io.File;
import java.io.FileOutputStream;
import java.lang.reflect.Field;
import java.lang.reflect.Method;
import java.nio.charset.StandardCharsets;

public final class UpdateDialogChecks extends Instrumentation {
    private Arisa32Activity activity;
    private AlertDialog dialog;
    private ScrollView scroll;
    private int checks;
    private String scenario;
    private boolean networkOnly;
    private boolean sidebarOnly;
    private boolean graphicsOnly;
    private boolean navigationOnly;
    private boolean displayOnly;
    private boolean fontOnly;
    private boolean screenOnly;
    private boolean galleryOnly;
    private boolean cursorOnly;
    private boolean gameDataOnly;
    private boolean bridgeLibraryOnly;
    private boolean saveImportOnly;
    private boolean cloudSaveOnly;
    private boolean installerOnly;
    private String installMode;
    private String notesTag;
    private static final String STARTUP_FIXTURE_ID = "f".repeat(64);

    @Override public void onCreate(Bundle arguments) {
        super.onCreate(arguments);
        networkOnly = arguments != null && "true".equals(arguments.getString("networkOnly"));
        sidebarOnly = arguments != null && "true".equals(arguments.getString("sidebarOnly"));
        graphicsOnly = arguments != null && "true".equals(arguments.getString("graphicsOnly"));
        navigationOnly = arguments != null && "true".equals(arguments.getString("navigationOnly"));
        displayOnly = arguments != null && "true".equals(arguments.getString("displayOnly"));
        fontOnly = arguments != null && "true".equals(arguments.getString("fontOnly"));
        screenOnly = arguments != null && "true".equals(arguments.getString("screenOnly"));
        galleryOnly = arguments != null && "true".equals(arguments.getString("galleryOnly"));
        cursorOnly = arguments != null && "true".equals(arguments.getString("cursorOnly"));
        gameDataOnly = arguments != null && "true".equals(arguments.getString("gameDataOnly"));
        bridgeLibraryOnly = arguments != null && "true".equals(arguments.getString("bridgeLibraryOnly"));
        saveImportOnly = arguments != null && "true".equals(arguments.getString("saveImportOnly"));
        cloudSaveOnly = arguments != null && "true".equals(arguments.getString("cloudSaveOnly"));
        installerOnly = arguments != null && "true".equals(arguments.getString("installerOnly"));
        installMode = arguments == null ? null : arguments.getString("installMode");
        notesTag = arguments == null ? "v0.6.3" : arguments.getString("notesTag", "v0.6.3");
        start();
    }

    @Override public void onStart() {
        Bundle result = new Bundle();
        try {
            // The isolated QA application ID protects installed games and launcher preferences.
            check(getTargetContext().getPackageName().endsWith(".updateqa"), "Use the isolated updateqa application ID");
            if (networkOnly) {
                verifyPublishedNotes();
                result.putString("stream", "Published release notes checks passed: " + checks + "\n");
                finish(Activity.RESULT_OK, result);
                return;
            }
            getTargetContext().getSharedPreferences("launcher", 0).edit().putBoolean("autoCheckUpdate", false).commit();
            if (installerOnly) UpdateInstallChecks.prepare(this);
            if (graphicsOnly || navigationOnly || displayOnly || sidebarOnly || screenOnly || galleryOnly || cursorOnly || gameDataOnly || bridgeLibraryOnly || fontOnly || saveImportOnly || cloudSaveOnly) getTargetContext().getSharedPreferences("launcher", 0).edit()
                    .remove(FrameFilter.PREFERENCE).putBoolean("retainSession", false)
                    .remove("pausedGame").remove("pausedLanguage").commit();
            boolean startupFixture = prepareIsolatedStartup();
            IntentFilter storagePrompt = new IntentFilter(Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION);
            storagePrompt.addDataScheme("package");
            addMonitor(storagePrompt, new ActivityResult(Activity.RESULT_CANCELED, null), true);
            Intent launch = new Intent().setClassName(getTargetContext(), Arisa32Activity.class.getName())
                    .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
            activity = (Arisa32Activity) startActivitySync(launch);
            if (startupFixture) removeStartupFixture();
            runOnMainSync(() -> activity.getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON));
            waitForIdleSync();
            verifyDiagnosticIsolation();
            if (cloudSaveOnly) {
                scenario = "Cloud Save and removed game folders";
                int count = new CloudSaveChecks(this, activity).run();
                result.putString("stream", "Cloud Save and removed game folder checks passed · " + count + "\n");
                finish(Activity.RESULT_OK, result);
                return;
            }
            if (bridgeLibraryOnly) {
                scenario = "Remote Play library";
                check(!Arisa32Activity.isVersionNewer("v0.8.9", "0.8.9"), "same version requires a manual download");
                check(Arisa32Activity.isVersionNewer("v0.9.0", "0.8.9"), "next release is offered");
                new BridgeLibraryChecks(this, activity).run();
                result.putString("stream", "Remote Play library, settings, save folders and ping meter passed\n");
                finish(Activity.RESULT_OK, result);
                return;
            }
            if (fontOnly) {
                int count = new FontSelectionChecks(this, activity).run();
                result.putString("stream", "Font selection checks passed: " + count + "\n");
                finish(Activity.RESULT_OK, result);
                return;
            }
            if (gameDataOnly) {
                int count = new GameDataChecks(this, activity).run();
                result.putString("stream", "Game data checks passed: " + count + "\n");
                finish(Activity.RESULT_OK, result);
                return;
            }
            if (saveImportOnly) {
                int count = new SaveImportChecks(this, activity).run();
                result.putString("stream", "Save import SAF checks passed: " + count + "\n");
                finish(Activity.RESULT_OK, result);
                return;
            }
            if (cursorOnly) {
                int count = new CursorModeChecks(this, activity).run();
                result.putString("stream", "Cursor mode checks passed: " + count + "\n");
                finish(Activity.RESULT_OK, result);
                return;
            }
            if (galleryOnly) {
                int count = new GalleryPreviewChecks(this, activity).run();
                result.putString("stream", "Gallery preview checks passed: " + count + "\n");
                finish(Activity.RESULT_OK, result);
                return;
            }
            if (screenOnly) {
                int count = new ScreenModeChecks(this, activity).run();
                result.putString("stream", "Screen mode checks passed: " + count + "\n");
                finish(Activity.RESULT_OK, result);
                return;
            }
            if (displayOnly) {
                int count = new DisplaySettingsChecks(this, activity).run();
                result.putString("stream", "Display settings checks passed: " + count + "\n");
                finish(Activity.RESULT_OK, result);
                return;
            }
            if (installerOnly) {
                int count = new UpdateInstallChecks(this, activity).run(installMode);
                result.putString("stream", "In-app update checks passed: " + count + "\n");
                finish(Activity.RESULT_OK, result);
                return;
            }
            if (navigationOnly) {
                int count = new FloatingNavigationChecks(this, activity).run();
                result.putString("stream", "Floating navigation checks passed: " + count + "\n");
                finish(Activity.RESULT_OK, result);
                return;
            }
            if (graphicsOnly) {
                int count = new FrameFilterChecks(this, activity).run();
                result.putString("stream", "Frame filter checks passed: " + count + "\n");
                finish(Activity.RESULT_OK, result);
                return;
            }
            if (sidebarOnly) {
                int count = new SidebarNavigationChecks(this, activity).run();
                runUi(() -> activity.finish());
                result.putString("stream", "Sidebar navigation checks passed: " + count + "\n");
                finish(Activity.RESULT_OK, result);
                return;
            }
            for (String language : new String[]{"en", "id"}) {
                runCase(language, 1f, 540);
                runCase(language, 2f, 380);
            }
            runUi(() -> {
                show("en", "", 1f, 540);
                check(findText(dialog.getWindow().getDecorView(), "No release notes were provided for this version.") != null, "Empty notes state");
                dialog.dismiss();
                activity.finish();
            });
            result.putString("stream", "Update dialog checks passed: " + checks + "\n");
            finish(Activity.RESULT_OK, result);
        } catch (Throwable error) {
            android.util.Log.e("Arisa32QA", "Checks failed", error);
            result.putString("stream", (saveImportOnly ? "Save import SAF" : gameDataOnly ? "Game data" : cursorOnly ? "Cursor mode" : galleryOnly ? "Gallery preview" : navigationOnly ? "Floating navigation" : graphicsOnly ? "Frame filter" : sidebarOnly ? "Sidebar navigation" : displayOnly ? "Display settings" : screenOnly ? "Screen mode" : "Update dialog")
                    + " checks FAILED (" + scenario + "): " + error + "\n");
            finish(Activity.RESULT_CANCELED, result);
        }
    }

    private boolean prepareIsolatedStartup() throws Exception {
        GameLibrary library = new GameLibrary(getTargetContext().getFilesDir());
        if (!library.entries.isEmpty()) return false;
        File root = new File(getTargetContext().getFilesDir(), "qa-startup-fixture");
        File script = new File(root, "MES/start.mes");
        script.getParentFile().mkdirs();
        try (FileOutputStream out = new FileOutputStream(script)) { out.write(0); }
        GameLibrary.Entry entry = new GameLibrary.Entry();
        entry.id = STARTUP_FIXTURE_ID;
        entry.title = "QA startup fixture";
        entry.path = root.getAbsolutePath();
        library.entries.add(entry);
        // A nonempty QA library prevents startup from discovering games in shared storage.
        library.save();
        return true;
    }

    private void removeStartupFixture() throws Exception {
        Throwable[] failure = new Throwable[1];
        runUi(() -> {
            try {
                Field field = Arisa32Activity.class.getDeclaredField("library");
                field.setAccessible(true);
                GameLibrary library = (GameLibrary) field.get(activity);
                library.entries.removeIf(entry -> STARTUP_FIXTURE_ID.equals(entry.id));
                library.save();
                Method method = Arisa32Activity.class.getDeclaredMethod("showLibrary");
                method.setAccessible(true);
                method.invoke(activity);
            } catch (Throwable error) { failure[0] = error; }
        });
        if (failure[0] != null) throw new AssertionError("Remove QA startup fixture", failure[0]);
    }

    private void verifyDiagnosticIsolation() throws Exception {
        check(DiagTrailLog.enabled(), "QA build enables diagnostic trail");
        File root = getTargetContext().getFilesDir();
        String path = DiagTrailLog.beginSession(getTargetContext(), null, root.getPath(), root.getPath(),
                false, FrameFilter.OFF, false, true, false);
        File log = new File(path).getCanonicalFile();
        File external = getTargetContext().getExternalFilesDir(null);
        boolean appSpecific = log.getParentFile().equals(root.getCanonicalFile())
                || external != null && log.getParentFile().equals(external.getCanonicalFile());
        check(appSpecific && log.isFile(), "QA diagnostic log stays in app-specific storage");
        DiagTrailLog.log("QA diagnostic isolation verified");
        android.util.Log.i("Arisa32QA", "Diagnostic isolation checks passed at " + path);
    }

    private void verifyPublishedNotes() throws Exception {
        Method read = Arisa32Activity.class.getDeclaredMethod("readUpdateText", String.class, String.class);
        read.setAccessible(true);
        for (String language : new String[]{"id", "en"}) {
            scenario = "published-" + language;
            String source = (String) read.invoke(null, ReleaseNotes.url(notesTag, language), "text/plain");
            ReleaseNotes.Content notes = ReleaseNotes.parse(source, "Fallback");
            String fixture;
            try (var input = getContext().getAssets().open(notesTag + "/" + language + ".md")) {
                fixture = new String(input.readAllBytes(), StandardCharsets.UTF_8);
            }
            ReleaseNotes.Content expected = ReleaseNotes.parse(fixture, "Fallback");
            check(notes.title.equals(expected.title), "Published title matches language");
            check(notes.body.equals(expected.body), "Published full body matches language");
        }
        scenario = "missing-translation";
        try {
            read.invoke(null, ReleaseNotes.url("v0.0.0-missing-translation", "en"), "text/plain");
            throw new AssertionError("Missing translation should report HTTP failure");
        } catch (java.lang.reflect.InvocationTargetException expected) {
            check(expected.getCause() instanceof java.io.IOException, "Translation failure uses optional-notes fallback");
        }
    }

    private void runCase(String language, float fontScale, int widthDp) throws Exception {
        scenario = language + "-font" + fontScale + "-width" + widthDp;
        String markdown;
        try (var input = getContext().getAssets().open(notesTag + "/" + language + ".md")) {
            markdown = new String(input.readAllBytes(), StandardCharsets.UTF_8);
        }
        ReleaseNotes.Content notes = ReleaseNotes.parse(markdown, "Fallback");
        check(notes.body.length() > 500, "Fixture exercises the old truncation");
        runUi(() -> show(language, markdown, fontScale, widthDp));
        awaitDialog();
        screenshot(scenario + "-top");
        runUi(() -> {
            check(findText(dialog.getWindow().getDecorView(), notes.title) != null, "Localized release title");
            check(findText(scroll, notes.body) != null, "Entire release body retained");
            check(scroll.canScrollVertically(1), "Long description scrolls");
            check(scroll.getWidth() <= dialog.getWindow().getDecorView().getWidth(), "No horizontal overflow");
            verifyButtons();
        });
        int[] xy = new int[2];
        runUi(() -> scroll.getLocationOnScreen(xy));
        float x = xy[0] + scroll.getWidth() / 2f;
        float fromY = xy[1] + scroll.getHeight() * .8f;
        float toY = xy[1] + scroll.getHeight() * .2f;
        long down = SystemClock.uptimeMillis();
        pointer(down, down, MotionEvent.ACTION_DOWN, x, fromY);
        for (int i = 1; i <= 8; i++) {
            SystemClock.sleep(30);
            pointer(down, SystemClock.uptimeMillis(), MotionEvent.ACTION_MOVE, x, fromY + (toY - fromY) * i / 8);
        }
        SystemClock.sleep(300);
        pointer(down, SystemClock.uptimeMillis(), MotionEvent.ACTION_UP, x, toY);
        SystemClock.sleep(350);
        runUi(() -> {
            check(scroll.getScrollY() > 0, "Touch gesture scrolls the description");
            scroll.setSmoothScrollingEnabled(false);
            scroll.fullScroll(View.FOCUS_DOWN);
        });
        waitForIdleSync();
        runUi(() -> {
            check(!scroll.canScrollVertically(1), "Last paragraph reachable");
            TextView body = findText(scroll, notes.body);
            Rect lastLine = new Rect();
            body.getLineBounds(body.getLineCount() - 1, lastLine);
            scroll.offsetDescendantRectToMyCoords(body, lastLine);
            check(lastLine.bottom - scroll.getScrollY() <= scroll.getHeight(), "Final line visible above actions");
            verifyButtons();
        });
        screenshot(scenario + "-bottom");
        sendKeyDownUpSync(KeyEvent.KEYCODE_BACK);
        waitForIdleSync();
        check(!dialog.isShowing(), "Back dismisses dialog");

        for (int key : new int[]{KeyEvent.KEYCODE_ENTER, KeyEvent.KEYCODE_SPACE}) {
            runUi(() -> show(language, markdown, fontScale, widthDp));
            awaitDialog();
            tabToLater();
            sendKeyDownUpSync(key);
            waitForIdleSync();
            check(!dialog.isShowing(), KeyEvent.keyCodeToString(key) + " activates Later");
        }

        for (int button : new int[]{AlertDialog.BUTTON_NEUTRAL, AlertDialog.BUTTON_POSITIVE}) {
            IntentFilter openUrl = new IntentFilter(Intent.ACTION_VIEW);
            openUrl.addDataScheme("https");
            ActivityMonitor monitor = addMonitor(openUrl, new ActivityResult(Activity.RESULT_OK, null), true);
            try {
                runUi(() -> show(language, markdown, fontScale, widthDp));
                awaitDialog();
                runUi(() -> dialog.getButton(button).performClick());
                waitForIdleSync();
                check(monitor.getHits() == (button == AlertDialog.BUTTON_NEUTRAL ? 1 : 0),
                        "Only the explicit release link opens a URL");
                if (button == AlertDialog.BUTTON_POSITIVE) {
                    check(AppUpdate.get(activity).state().stage == AppUpdate.Stage.FAILED, "Missing APK stays inside Arisa32");
                    runUi(() -> {
                        try {
                            Field field = Arisa32Activity.class.getDeclaredField("updateUi");
                            field.setAccessible(true);
                            Field window = UpdateUi.class.getDeclaredField("dialog");
                            window.setAccessible(true);
                            ((AlertDialog) window.get(field.get(activity))).getButton(AlertDialog.BUTTON_NEGATIVE).performClick();
                        } catch (Exception e) { throw new AssertionError(e); }
                    });
                }
            } finally {
                removeMonitor(monitor);
            }
        }
        Bundle progress = new Bundle();
        progress.putString("stream", scenario + " passed: touch scroll, final line, unclipped actions, Back, "
                + "Tab across all actions, Later via Enter/Space, release link and in-app update\n");
        sendStatus(0, progress);
    }

    private void tabToLater() {
        setInTouchMode(false);
        boolean[] reached = new boolean[3];
        int[] buttons = {AlertDialog.BUTTON_POSITIVE, AlertDialog.BUTTON_NEUTRAL, AlertDialog.BUTTON_NEGATIVE};
        StringBuilder trail = new StringBuilder();
        for (int step = 0; step < 24; step++) {
            sendKeyDownUpSync(KeyEvent.KEYCODE_TAB);
            waitForIdleSync();
            boolean[] later = {false};
            runUi(() -> {
                View focused = dialog.getWindow().getDecorView().findFocus();
                if (trail.length() > 0) trail.append(" -> ");
                trail.append(focused instanceof TextView ? ((TextView) focused).getText()
                        : focused == null ? "none" : focused.getClass().getSimpleName());
                for (int i = 0; i < buttons.length; i++) {
                    if (focused == dialog.getButton(buttons[i])) reached[i] = true;
                }
                later[0] = focused == dialog.getButton(AlertDialog.BUTTON_NEGATIVE);
            });
            if (reached[0] && reached[1] && reached[2] && later[0]) {
                check(true, "Tab reaches every action and returns to Later");
                return;
            }
        }
        check(false, "Tab must reach every action and return to Later; focus trail: " + trail);
    }

    private void show(String language, String markdown, float fontScale, int widthDp) {
        try {
            Configuration config = new Configuration(activity.getResources().getConfiguration());
            config.fontScale = fontScale;
            activity.getResources().updateConfiguration(config, null);
            Field field = Arisa32Activity.class.getDeclaredField("uiLanguage");
            field.setAccessible(true);
            field.set(activity, language);
            activity.getSharedPreferences("launcher", 0).edit().putString("uiLanguage", language).commit();
            ReleaseNotes.Content notes = ReleaseNotes.parse(markdown, "Arisa32 " + notesTag);
            Method method = Arisa32Activity.class.getDeclaredMethod("showUpdateDialog", String.class, String.class, String.class, AppUpdate.Asset.class, String.class);
            method.setAccessible(true);
            dialog = (AlertDialog) method.invoke(activity, notesTag, notes.title, notes.body,
                    new AppUpdate.Asset("v0.6.4", null, 0, null), "https://example.org/release");
            dialog.getWindow().getDecorView().post(() -> dialog.getWindow().setLayout(
                    ArisaUi.dp(activity, widthDp), ViewGroup.LayoutParams.WRAP_CONTENT));
            scroll = findScroll(dialog.getWindow().getDecorView());
        } catch (Exception e) {
            throw new AssertionError(e);
        }
    }

    private void verifyButtons() {
        Rect window = new Rect();
        dialog.getWindow().getDecorView().getGlobalVisibleRect(window);
        for (int id : new int[]{AlertDialog.BUTTON_POSITIVE, AlertDialog.BUTTON_NEUTRAL, AlertDialog.BUTTON_NEGATIVE}) {
            View button = dialog.getButton(id);
            Rect visible = new Rect();
            boolean shown = button.getGlobalVisibleRect(visible);
            String geometry = "button=" + id + " (" + ((TextView) button).getText() + "), visible=" + visible.toShortString()
                    + ", measured=" + button.getMeasuredWidth() + "x" + button.getMeasuredHeight()
                    + ", laidOut=" + button.getWidth() + "x" + button.getHeight() + ", window=" + window.toShortString();
            check(shown, "Action visible: " + geometry);
            check(window.contains(visible), "Action within dialog: " + geometry);
            check(visible.height() >= ArisaUi.dp(activity, 44), "Action touch height: " + geometry);
            check(visible.width() == button.getWidth() && visible.height() == button.getHeight(), "Action not clipped: " + geometry);
        }
    }

    void runUi(Runnable action) {
        Throwable[] failure = {null};
        runOnMainSync(() -> {
            try {
                action.run();
            } catch (Throwable error) {
                failure[0] = error;
            }
        });
        if (failure[0] instanceof Error) throw (Error) failure[0];
        if (failure[0] instanceof RuntimeException) throw (RuntimeException) failure[0];
        if (failure[0] != null) throw new AssertionError("UI action failed", failure[0]);
    }

    private void pointer(long down, long time, int action, float x, float y) {
        MotionEvent event = MotionEvent.obtain(down, time, action, x, y, 0);
        sendPointerSync(event);
        event.recycle();
    }

    private void awaitDialog() {
        for (int i = 0; i < 100; i++) {
            boolean[] ready = {false};
            runUi(() -> ready[0] = dialog.getWindow().getDecorView().hasWindowFocus()
                    && dialog.getButton(AlertDialog.BUTTON_NEGATIVE).getWidth() > 0);
            if (ready[0]) return;
            SystemClock.sleep(30);
        }
        throw new AssertionError("Dialog did not receive window focus");
    }

    private void screenshot(String name) throws Exception {
        SystemClock.sleep(150);
        Bitmap bitmap = getUiAutomation().takeScreenshot();
        File directory = new File(getTargetContext().getExternalFilesDir(null), "update-dialog-checks");
        directory.mkdirs();
        try (FileOutputStream out = new FileOutputStream(new File(directory, name + ".png"))) {
            bitmap.compress(Bitmap.CompressFormat.PNG, 100, out);
        } finally {
            bitmap.recycle();
        }
    }

    private ScrollView findScroll(View view) {
        if (view instanceof ArisaUi.LimitedScroll) return (ScrollView) view;
        if (view instanceof ViewGroup) for (int i = 0; i < ((ViewGroup) view).getChildCount(); i++) {
            ScrollView found = findScroll(((ViewGroup) view).getChildAt(i));
            if (found != null) return found;
        }
        return null;
    }

    private TextView findText(View view, String text) {
        if (view instanceof TextView && ((TextView) view).getText().toString().equals(text)) return (TextView) view;
        if (view instanceof ViewGroup) for (int i = 0; i < ((ViewGroup) view).getChildCount(); i++) {
            TextView found = findText(((ViewGroup) view).getChildAt(i), text);
            if (found != null) return found;
        }
        return null;
    }

    private void check(boolean success, String label) {
        checks++;
        if (!success) throw new AssertionError(scenario + ": " + label);
    }
}
