package org.dc4engine;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.RectF;
import android.os.Build;
import android.os.Environment;
import android.os.Handler;
import android.os.SystemClock;
import android.util.Log;
import android.view.PixelCopy;
import android.view.SurfaceView;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.text.SimpleDateFormat;
import java.util.Arrays;
import java.util.Date;
import java.util.Locale;

/** Session trail mirrored to logcat and a file when DIAG_TRAIL is enabled. */
final class DiagTrailLog {
    private static final String TAG = "arisa32";
    private static final String FILE_NAME = "arisa32_diag_trail.log";
    private static final Object LOCK = new Object();
    private static File activeFile;
    private static long sessionStartMs;
    private static int javaLines;

    private DiagTrailLog() {}

    static boolean enabled() {
        return BuildConfig.DIAG_TRAIL;
    }

    static String activePath() {
        synchronized (LOCK) {
            return activeFile == null ? "" : activeFile.getAbsolutePath();
        }
    }

    static String beginSession(Context context, GameLibrary.Entry entry, String dataDir, String saveDir,
                               boolean canvasOnlySurface, int textureFilter, boolean stretchToScreen,
                               boolean visualEffects, boolean showFps) {
        if (!enabled()) return "";
        synchronized (LOCK) {
            sessionStartMs = SystemClock.uptimeMillis();
            javaLines = 0;
            activeFile = selectWritableFile(context);
            if (activeFile != null) {
                try (FileOutputStream out = new FileOutputStream(activeFile, false)) {
                    String stamp = new SimpleDateFormat("yyyy-MM-dd HH:mm:ss", Locale.US).format(new Date());
                    out.write(("=== Arisa32 Diagnostic Trail " + stamp + " ===\n").getBytes(StandardCharsets.UTF_8));
                } catch (IOException error) {
                    Log.w(TAG, "[TRAIL] cannot reset file: " + error.getMessage());
                    activeFile = null;
                }
            }
        }
        String soc = Build.VERSION.SDK_INT >= 31 ? Build.SOC_MODEL : "n/a";
        log("app=" + BuildConfig.VERSION_NAME + " code=" + BuildConfig.VERSION_CODE
                + " device=" + Build.MANUFACTURER + " " + Build.MODEL
                + " hw=" + Build.HARDWARE + " board=" + Build.BOARD + " soc=" + soc
                + " android=" + Build.VERSION.RELEASE + " sdk=" + Build.VERSION.SDK_INT
                + " abis=" + Arrays.toString(Build.SUPPORTED_ABIS));
        log("logFile=" + activePath());
        if (entry != null) {
            String profileId = entry.profile() != null ? entry.profile().getId() : "null";
            String titleId = entry.gameTitle != null ? entry.gameTitle.id : String.valueOf(entry.title);
            log("game profile=" + profileId + " titleId=" + titleId
                    + " lang=" + entry.language + " enc=" + entry.encoding()
                    + " overlay=" + entry.overlay());
        }
        log("dirs data=" + dataDir + " save=" + saveDir);
        log("display canvasOnly=" + canvasOnlySurface + " filter=" + textureFilter
                + " stretch=" + stretchToScreen + " vfx=" + visualEffects + " fps=" + showFps);
        listSystemDir("base/GRP/SYSTEM", new File(dataDir, "GRP/SYSTEM"));
        if (entry != null && !entry.overlay().isEmpty()) {
            listSystemDir("overlay/GRP/SYSTEM", new File(entry.overlay(), "GRP/SYSTEM"));
        }
        return activePath();
    }

    static void log(String message) {
        if (!enabled() || message == null) return;
        synchronized (LOCK) {
            if (javaLines >= 400) return;
            javaLines++;
            double sec = Math.max(0.0, (SystemClock.uptimeMillis() - sessionStartMs) / 1000.0);
            String formatted = String.format(Locale.US, "[JAVA +%.3fs] %s", sec, message);
            Log.i(TAG, "[TRAIL] " + formatted);
            if (activeFile == null) return;
            try (FileOutputStream out = new FileOutputStream(activeFile, true)) {
                out.write((formatted + "\n").getBytes(StandardCharsets.UTF_8));
            } catch (IOException ignored) {
                // Keep logcat output flowing even if storage becomes unavailable.
            }
        }
    }

    static void sampleBitmap(Bitmap bitmap, int appliedMode, String backend, float fps, RectF dest) {
        if (!enabled() || bitmap == null || bitmap.isRecycled()) return;
        int w = bitmap.getWidth(), h = bitmap.getHeight();
        if (w <= 0 || h <= 0) return;
        int sky = sample(bitmap, w / 2, h * 80 / 720);
        int mid = sample(bitmap, w / 2, h / 2);
        int hm = sample(bitmap, w * 420 / 1280, h * 560 / 720);
        int bar = sample(bitmap, w / 2, h * 700 / 720);
        log(String.format(Locale.US,
                "bitmap %dx%d cfg=%s alpha=%b premul=%b backend=%s filter=%d fps=%.1f dest=[%.0f,%.0f,%.0f,%.0f] px sky=%08X mid=%08X hm=%08X bar=%08X",
                w, h, bitmap.getConfig(), bitmap.hasAlpha(), bitmap.isPremultiplied(),
                backend, appliedMode, fps,
                dest == null ? 0f : dest.left, dest == null ? 0f : dest.top,
                dest == null ? 0f : dest.right, dest == null ? 0f : dest.bottom,
                sky, mid, hm, bar));
    }

    static void sampleSurface(SurfaceView view, Handler mainHandler, String label) {
        if (!enabled() || Build.VERSION.SDK_INT < 26 || view == null || mainHandler == null) return;
        if (!view.getHolder().getSurface().isValid() || view.getWidth() <= 0 || view.getHeight() <= 0) return;
        Bitmap copy = Bitmap.createBitmap(160, 90, Bitmap.Config.ARGB_8888);
        try {
            PixelCopy.request(view, copy, status -> {
                try {
                    if (status != PixelCopy.SUCCESS) {
                        log("surfaceCopy(" + label + ") failed status=" + status);
                        return;
                    }
                    int sky = sample(copy, 80, 10);
                    int mid = sample(copy, 80, 45);
                    int hm = sample(copy, 52, 70);
                    int bar = sample(copy, 80, 87);
                    log(String.format(Locale.US,
                            "surfaceCopy(%s) view=%dx%d px sky=%08X mid=%08X hm=%08X bar=%08X",
                            label, view.getWidth(), view.getHeight(), sky, mid, hm, bar));
                } finally {
                    copy.recycle();
                }
            }, mainHandler);
        } catch (RuntimeException error) {
            copy.recycle();
            log("surfaceCopy(" + label + ") error=" + error.getMessage());
        }
    }

    private static int sample(Bitmap bitmap, int x, int y) {
        int cx = Math.max(0, Math.min(bitmap.getWidth() - 1, x));
        int cy = Math.max(0, Math.min(bitmap.getHeight() - 1, y));
        return bitmap.getPixel(cx, cy);
    }

    private static void listSystemDir(String label, File dir) {
        File resolved = findDirCaseInsensitive(dir);
        if (resolved == null || !resolved.isDirectory()) {
            log("dir " + label + ": missing (" + dir.getAbsolutePath() + ")");
            return;
        }
        File[] files = resolved.listFiles();
        if (files == null) {
            log("dir " + label + ": unreadable (" + resolved.getAbsolutePath() + ")");
            return;
        }
        Arrays.sort(files, (a, b) -> a.getName().compareToIgnoreCase(b.getName()));
        StringBuilder sb = new StringBuilder();
        sb.append("dir ").append(label).append(" (").append(files.length).append("):");
        int shown = 0;
        for (File f : files) {
            if (!f.isFile()) continue;
            String low = f.getName().toLowerCase(Locale.US);
            if (!low.contains("title") && !low.contains("meswin") && shown >= 12) continue;
            sb.append(' ').append(f.getName()).append('=').append(f.length());
            if (++shown >= 24) break;
        }
        log(sb.toString());
    }

    private static File findDirCaseInsensitive(File target) {
        if (target.isDirectory()) return target;
        File parent = target.getParentFile();
        if (parent == null) return null;
        File resolvedParent = findDirCaseInsensitive(parent);
        if (resolvedParent == null) return null;
        File[] children = resolvedParent.listFiles();
        if (children == null) return null;
        for (File child : children) {
            if (child.isDirectory() && child.getName().equalsIgnoreCase(target.getName())) return child;
        }
        return null;
    }

    static boolean usesSharedDownloads(String packageName) {
        return "org.dc4engine".equals(packageName);
    }

    private static File selectWritableFile(Context context) {
        boolean sharedDownloads = usesSharedDownloads(context.getPackageName());
        if (sharedDownloads) {
            File downloads = Environment.getExternalStoragePublicDirectory(Environment.DIRECTORY_DOWNLOADS);
            if (downloads != null && (downloads.isDirectory() || downloads.mkdirs())) {
                File candidate = new File(downloads, FILE_NAME);
                if (canWrite(candidate)) return candidate;
            }
        }
        File appDir = context.getExternalFilesDir(null);
        if (appDir != null && (appDir.isDirectory() || appDir.mkdirs())) {
            File candidate = new File(appDir, FILE_NAME);
            if (canWrite(candidate)) return candidate;
        }
        if (!sharedDownloads) {
            File candidate = new File(context.getFilesDir(), FILE_NAME);
            if (canWrite(candidate)) return candidate;
        }
        return null;
    }

    private static boolean canWrite(File file) {
        try (FileOutputStream out = new FileOutputStream(file, true)) {
            return true;
        } catch (IOException ignored) {
            return false;
        }
    }
}
