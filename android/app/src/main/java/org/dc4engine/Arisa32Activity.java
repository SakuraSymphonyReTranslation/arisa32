package org.dc4engine;

import android.Manifest;
import android.app.Activity;
import android.content.Context;
import android.app.AlertDialog;
import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.content.SharedPreferences;
import android.content.res.ColorStateList;
import android.media.AudioAttributes;
import android.media.AudioFocusRequest;
import android.media.AudioManager;
import android.media.MediaPlayer;
import android.view.Gravity;
import android.view.View;
import android.widget.*;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.Collections;
import java.util.HashSet;
import java.util.List;
import java.util.UUID;
import java.util.concurrent.atomic.AtomicBoolean;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import android.content.Intent;
import android.provider.DocumentsContract;
import android.os.storage.StorageManager;
import android.os.storage.StorageVolume;
import android.content.pm.PackageManager;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.Rect;
import android.graphics.RectF;
import android.graphics.Typeface;
import android.graphics.drawable.Drawable;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.RippleDrawable;
import android.graphics.drawable.StateListDrawable;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Environment;
import android.os.SystemClock;
import android.provider.Settings;
import android.util.Log;
import android.view.MotionEvent;
import android.view.Surface;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.KeyEvent;
import android.view.TextureView;
import android.graphics.Matrix;
import android.graphics.SurfaceTexture;
import android.view.Window;
import android.view.WindowManager;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.widget.Toast;

import java.io.BufferedReader;
import java.net.HttpURLConnection;
import java.net.URL;
import org.json.JSONArray;
import org.json.JSONObject;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.nio.charset.Charset;
import java.nio.charset.StandardCharsets;
import java.text.SimpleDateFormat;
import java.util.Date;
import java.util.HashMap;
import java.util.Locale;
import java.util.Map;
import java.util.concurrent.ConcurrentLinkedQueue;
import org.dc4engine.profile.DalSegnoProfile;
import org.dc4engine.profile.Dc3Profile;
import org.dc4engine.profile.DcPlusCommunicationProfile;
import org.dc4engine.profile.GameProfile;
import org.dc4engine.profile.GameSaveDirectory;
import org.dc4engine.profile.SaveMetadata;
import org.dc4engine.profile.GameProfileRegistry;
import org.dc4engine.profile.GameFonts;
import org.dc4engine.profile.GameTitle;

import static org.dc4engine.GameLibrary.probeDir;

/** Android presentation/input shell; scene execution stays in arisa32core. */
public class Arisa32Activity extends Activity implements SurfaceHolder.Callback {
    private static final String TAG = "arisa32";
    private static final int W = ScreenViewport.WIDTH;
    private static final int H = ScreenViewport.HEIGHT;
    private static final Charset SJIS = Charset.forName("windows-31j");
    private static final String DCPC_LATIN_NAME = "Junichi";

    static {
        try {
            System.loadLibrary("arisa32");
        } catch (UnsatisfiedLinkError e) {
            System.loadLibrary("dc4");
        }
    }

    private static native void dc4SetDiagLogPath(String path);
    private native boolean dc4Init(String dataDir);
    private native void dc4Quit();
    private native void dc4RelocateSaveDirectory(String saveDir);
    private native boolean dc4ReplayFailed();
    private static native String dc4MigrateDcpcSaves(String dataDir, String saveDir, String internalDir);
    private native void dc4Configure(String saveDir, String overlayDir, String textEncoding, String fontPath, String language);
    private native void dc4ConfigureDisplay(int fontSize, int visualEffectLevel);
    private static native byte[][] dc4ExtractOverlayScenarioTitles(String overlayDir);
    private native String dc4OpenMenu(String name);
    private native boolean dc4MenuActive();
    private native boolean dc4GalleryPreviewActive();
    private native long dc4NativeGalleryFrameInfo();
    private native boolean dc4GalleryFrame(Bitmap bitmap);
    private native boolean dc4MenuFrame(Bitmap bitmap);
    private native String dc4MenuTouch(int action, int x, int y);
    private native String dc4PlaybackSettings();
    private native String dc4ValidateSaveFile(String base, String overlay, String encoding, String path);
    private native boolean dc4Advance();
    private native boolean dc4BrowseDialogue(int direction);
    private native boolean dc4SetSidebarVisible(boolean visible);
    private native void dc4CloseSidebarImmediately();
    private native String dc4BackOrSidemenu(boolean slots, boolean backlog);
    private native boolean dc4SidebarVisible();
    private native boolean dc4NamePending();
    private native String[] dc4NameValues();
    private native boolean dc4SetName(byte[] family, byte[] given, boolean confirm);
    private native String[] dc4DcpcNameValues();
    private native boolean dc4SetDcpcName(byte[] name);
    private native void dc4RenderScene(Bitmap bitmap, boolean skipping);
    private native void dc4SetPlaybackModes(boolean autoMode, boolean skipMode);
    private native int dc4MovieFrameSize();
    private native boolean dc4MovieFrame(Bitmap bitmap, boolean force);
    private native String dc4CurrentLine();
    private native String dc4Touch(int action, int x, int y);
    private native String dc4SetPaused(boolean paused, String checkpoint);
    private native String dc4Status();
    private native String dc4Speaker();
    private native boolean dc4SkipAdvance();
    private native String dc4Save(String path);
    private native String dc4SaveWithIcon(String path, int characterIcon);
    private native boolean dc4SaveLoadAllowed();
    private native String dc4Load(String path);
    private native String dc4LoadSlot(String path, boolean quick);
    private native void dc4RenderPreview(Bitmap bitmap);
    private native void dc4LogOpen();
    private native void dc4LogSetCursorEnabled(boolean enabled);
    private native boolean dc4LogFrame(Bitmap bitmap);
    private native String dc4LogTouch(int action, int x, int y);
    private native void dc4LogClear();
    private native String dc4SlotsOpen(boolean loading, boolean latest, boolean quick);
    private native void dc4SlotInfo(int index, boolean occupied, String timestamp,
                                   String excerpt, Bitmap thumbnail, int characterIcon, String dcpcSavePath);
    private native int dc4SelectedSaveIcon();
    private native boolean dc4SlotsFrame(Bitmap bitmap);
    private native String dc4SlotsTouch(int action, int x, int y);
    private native String dc4RequestConfirm(String action);
    private native boolean dc4ConfirmActive();
    private native boolean dc4CancelConfirmation();
    private native void dc4ConfirmFrame(Bitmap bitmap);
    private native String dc4ConfirmTouch(int action, int x, int y);
    private native void dc4MovieCompleted();

    private SurfaceView surface;
    private boolean canvasOnlySurface = Build.VERSION.SDK_INT >= 33;
    private FrameLayout gameLayout;
    private TextView bubble;
    private TextView backSidemenu;
    private Button galleryBack;
    private BridgePingMeter pingMeter;
    private volatile boolean galleryPreviewActive;
    private FloatingNavigation navigation;
    private FrameLayout movieContainer;
    private TextureView movieTextureView;
    private Surface movieSurface;
    private MediaPlayer movieMediaPlayer;
    private FileInputStream movieFis;
    private volatile boolean moviePlaying = false;
    private long movieStartTime = 0;

    private boolean isKotoriSongMovie(String path) {
        if (path == null) return false;
        String lower = path.toLowerCase(Locale.ROOT);
        return lower.contains("kotori_uta01") || lower.contains("kotori_uta02");
    }

    public void playMovie(final String path, final float gain) {
        runOnUiThread(() -> {
            if (destroyed || gameLayout == null) {
                dc4MovieCompleted();
                return;
            }
            stopMovie();

            final File file = new File(path);
            if (!file.exists()) {
                Log.e(TAG, "Movie file not found: " + path);
                dc4MovieCompleted();
                return;
            }

            moviePlaying = true;
            updateCursorActivity();
            movieStartTime = SystemClock.uptimeMillis();

            if (!isKotoriSongMovie(path)) {
                try {
                    AudioManager am = (AudioManager) getSystemService(Context.AUDIO_SERVICE);
                    if (am != null) {
                        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
                            AudioAttributes aa = new AudioAttributes.Builder()
                                    .setUsage(AudioAttributes.USAGE_MEDIA)
                                    .setContentType(AudioAttributes.CONTENT_TYPE_MOVIE)
                                    .build();
                            AudioFocusRequest afr = new AudioFocusRequest.Builder(AudioManager.AUDIOFOCUS_GAIN)
                                    .setAudioAttributes(aa)
                                    .build();
                            am.requestAudioFocus(afr);
                        } else {
                            am.requestAudioFocus(null, AudioManager.STREAM_MUSIC, AudioManager.AUDIOFOCUS_GAIN);
                        }
                    }
                } catch (Throwable t) {
                    Log.w(TAG, "Cannot request audio focus", t);
                }
            }

            movieContainer = new FrameLayout(this);
            movieContainer.setBackgroundColor(Color.BLACK);

            gameLayout.addView(movieContainer, new FrameLayout.LayoutParams(
                    FrameLayout.LayoutParams.MATCH_PARENT,
                    FrameLayout.LayoutParams.MATCH_PARENT));
            movieContainer.bringToFront();
            if (pingMeter != null) pingMeter.bringToFront();

            movieContainer.setOnTouchListener((v, event) -> {
                if (event.getAction() == MotionEvent.ACTION_UP) {
                    if (SystemClock.uptimeMillis() - movieStartTime > 1000) {
                        onMovieFinished();
                        return true;
                    }
                }
                return true;
            });

            startMediaPlayer(file, path, gain);
        });
    }

    private void adjustTextureViewAspectRatio(int videoWidth, int videoHeight) {
        if (videoWidth <= 0 || videoHeight <= 0 || movieTextureView == null || movieContainer == null) return;
        int viewWidth = movieContainer.getWidth();
        int viewHeight = movieContainer.getHeight();
        if (viewWidth <= 0 || viewHeight <= 0) return;

        float sx = 1.0f;
        float sy = 1.0f;
        float videoRatio = (float) videoWidth / (float) videoHeight;
        float viewRatio = (float) viewWidth / (float) viewHeight;

        if (stretchToScreen) {
            sx = sy = 1.0f;
        } else if (videoRatio > viewRatio) {
            sy = viewRatio / videoRatio;
        } else {
            sx = videoRatio / viewRatio;
        }

        Matrix matrix = new Matrix();
        matrix.setScale(sx, sy, viewWidth / 2f, viewHeight / 2f);
        movieTextureView.setTransform(matrix);
    }

    private void startMediaPlayer(File file, String path, float gain) {
        if (movieContainer == null) return;
        movieTextureView = new TextureView(this);
        movieContainer.addView(movieTextureView, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT,
                FrameLayout.LayoutParams.MATCH_PARENT,
                Gravity.CENTER));

        if (movieTextureView.isAvailable()) {
            startMediaPlayerInternal(movieTextureView.getSurfaceTexture(), file, path, gain);
        } else {
            movieTextureView.setSurfaceTextureListener(new TextureView.SurfaceTextureListener() {
                @Override
                public void onSurfaceTextureAvailable(SurfaceTexture surfaceTexture, int width, int height) {
                    startMediaPlayerInternal(surfaceTexture, file, path, gain);
                }

                @Override
                public void onSurfaceTextureSizeChanged(SurfaceTexture surfaceTexture, int width, int height) {
                    if (movieMediaPlayer != null) {
                        adjustTextureViewAspectRatio(movieMediaPlayer.getVideoWidth(), movieMediaPlayer.getVideoHeight());
                    }
                }

                @Override
                public boolean onSurfaceTextureDestroyed(SurfaceTexture surfaceTexture) {
                    releaseMoviePlayer();
                    return true;
                }

                @Override
                public void onSurfaceTextureUpdated(SurfaceTexture surfaceTexture) {}
            });
        }
    }

    private void startMediaPlayerInternal(SurfaceTexture surfaceTexture, File file, String path, float gain) {
        try {
            if (movieSurface != null) {
                try { movieSurface.release(); } catch (Throwable ignored) {}
                movieSurface = null;
            }
            movieSurface = new Surface(surfaceTexture);
            movieMediaPlayer = new MediaPlayer();
            movieFis = new FileInputStream(file);
            movieMediaPlayer.setDataSource(movieFis.getFD());
            movieMediaPlayer.setSurface(movieSurface);
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.LOLLIPOP) {
                AudioAttributes aa = new AudioAttributes.Builder()
                        .setUsage(AudioAttributes.USAGE_MEDIA)
                        .setContentType(AudioAttributes.CONTENT_TYPE_MOVIE)
                        .build();
                movieMediaPlayer.setAudioAttributes(aa);
            }
            movieMediaPlayer.setVolume(gain, gain);
            movieMediaPlayer.setOnVideoSizeChangedListener((player, w, h) -> {
                adjustTextureViewAspectRatio(w, h);
            });
            movieMediaPlayer.setOnPreparedListener(mp -> {
                try {
                    adjustTextureViewAspectRatio(mp.getVideoWidth(), mp.getVideoHeight());
                    mp.start();
                    Log.i(TAG, "Hardware movie playback started: " + path);
                } catch (Throwable t) {
                    Log.e(TAG, "Cannot start mediaPlayer", t);
                    onMovieFinished();
                }
            });
            movieMediaPlayer.setOnCompletionListener(mp -> onMovieFinished());
            movieMediaPlayer.setOnErrorListener((mp, what, extra) -> {
                Log.e(TAG, "MediaPlayer error: what=" + what + ", extra=" + extra);
                onMovieFinished();
                return true;
            });
            movieMediaPlayer.prepareAsync();
        } catch (Throwable t) {
            Log.e(TAG, "Failed to initialize MediaPlayer for: " + path, t);
            onMovieFinished();
        }
    }

    public void stopMovie() {
        runOnUiThread(this::onMovieFinished);
    }

    private void releaseMoviePlayer() {
        if (movieMediaPlayer != null) {
            try { movieMediaPlayer.stop(); } catch (Throwable ignored) {}
            try { movieMediaPlayer.release(); } catch (Throwable ignored) {}
            movieMediaPlayer = null;
        }
        if (movieSurface != null) {
            try { movieSurface.release(); } catch (Throwable ignored) {}
            movieSurface = null;
        }
        if (movieFis != null) {
            try { movieFis.close(); } catch (Throwable ignored) {}
            movieFis = null;
        }
    }

    private void onMovieFinished() {
        if (!moviePlaying) return;
        moviePlaying = false;
        updateCursorActivity();
        releaseMoviePlayer();
        if (movieContainer != null) {
            movieContainer.setVisibility(View.GONE);
            try { gameLayout.removeView(movieContainer); } catch (Throwable ignored) {}
            movieContainer = null;
        }
        movieTextureView = null;
        if (renderThread != null) {
            menuCommands.offer(this::dc4MovieCompleted);
        } else {
            dc4MovieCompleted();
        }
    }

    private GameLibrary library;
    private GameLibrary.Entry selected;
    private BridgeUi bridge;
    private TextView pcStatus;
    private AlertDialog remoteSettings;
    private SharedPreferences preferences;
    private String uiLanguage = "en";
    private volatile boolean ioBusy;
    private boolean inLibrary = true, destroyed;
    private final ExecutorService fileWorker = Executors.newSingleThreadExecutor();
    private AtomicBoolean importCancelled;
    private AlertDialog progressDialog;
    private TextView progressMessage;
    private ProgressBar progressBar;
    private View launchOverlay;
    private boolean firstFramePending;
    private AlertDialog settingsDialog;
    private GameLibrary.Entry documentGame;
    private String documentLanguage;
    private File previousExport;
    private boolean exportIncludeCompanions = true;
    private String pendingOverlayLanguage;
    private String pendingTitleHint;
    private static final int PICK_GAME = 20, PICK_OVERLAY = 21, PICK_FONT = 22, EXPORT_SAVES = 23, IMPORT_SAVES = 24, PICK_WALLPAPER = 25, IMPORT_SAVES_TREE = 26;
    private static final int TEXT = ArisaUi.TEXT, MUTED = ArisaUi.MUTED;

    private static boolean isDirectoryWritable(File dir) {
        if (dir == null || !dir.isDirectory()) return false;
        if (dir.canWrite()) return true;
        File test = new File(dir, ".wtest_" + System.currentTimeMillis());
        try {
            if (test.createNewFile()) {
                test.delete();
                return true;
            }
        } catch (Throwable ignored) {}
        return false;
    }

    private static boolean usesDcpcSaveData(GameLibrary.Entry game) {
        return !game.remote && DcPlusCommunicationProfile.isFamily(game.profile().getId());
    }

    private static File gamePath(GameLibrary.Entry game) {
        return game.path == null || game.path.isEmpty() ? null : new File(game.path);
    }

    private File internalCheckpoint(GameLibrary.Entry game) {
        return new File(getFilesDir(), "games/" + game.id + "/pause-" + game.language + ".dc4save");
    }

    private File checkpointFile(GameLibrary.Entry game, File saveDir) {
        return usesDcpcSaveData(game) && saveDir != null
                ? new File(saveDir, ".arisa32-pause-" + game.language + ".dc4save")
                : internalCheckpoint(game);
    }

    private static File resolveGameRoot(File gamePath, File advData) {
        if (gamePath != null && gamePath.getName().equalsIgnoreCase("AdvData") && gamePath.getParentFile() != null) {
            return gamePath.getParentFile();
        }
        if (advData != null && !advData.equals(gamePath) && advData.getParentFile() != null) {
            return advData.getParentFile();

        }
        return gamePath;
    }

    File privateSaveRoot(GameLibrary.Entry game) {
        return new File(getFilesDir(), "games/" + game.id + "/saves");
    }

    private File savesDir(GameLibrary.Entry game, String language) throws IOException {
        if (game == null) return new File(getFilesDir(), "saves");
        if (initialized && selected != null && game.id.equals(selected.id)
                && language.equals(selected.language) && activeSaveDir != null) return activeSaveDir;
        try (SaveFileAccess.Lease ignored = SaveFileAccess.acquireForPausedGame(
                privateSaveRoot(game), initialized ? null : this)) {
            return resolveSavesDir(game, language);
        }
    }

    private File resolveSavesDir(GameLibrary.Entry game, String language) throws IOException {
        File internalDir = SharedSaves.prepare(privateSaveRoot(game), game.profile());
        if (game.remote) return internalDir;
        File gamePath = gamePath(game);
        if (GameLibrary.probeDir(gamePath) == null) return internalDir;
        if (usesDcpcSaveData(game)) {
            File target = GameSaveDirectory.dcpcSaveDirectory(gamePath);
            SaveArchive.recover(target);
            if (target != null && !target.isDirectory()) target.mkdir();
            if (!isDirectoryWritable(target)) throw new IOException("Cannot access save folder: " + target);
            if (DcPlusCommunicationProfile.ID.equals(game.profile().getId())) {
                String error = dc4MigrateDcpcSaves(gamePath.getAbsolutePath(), target.getAbsolutePath(), internalDir.getAbsolutePath());
                if (!error.isEmpty()) throw new IOException(error);
            }
            return target;
        }

        if (!internalDir.exists()) internalDir.mkdirs();
        if (gamePath == null) return internalDir;
        if (DalSegnoProfile.isDstEdition(game.profile().getId())) {
            File patch = game.indonesian.isEmpty() ? null : new File(game.indonesian);
            File target = GameSaveDirectory.dalSegnoAllAgeSaveDirectory(gamePath, patch, language);
            if (target == null) return internalDir;
            SaveArchive.recover(target);
            if (!target.isDirectory()) target.mkdir();
            if (!isDirectoryWritable(target)) return internalDir;
            File legacyPatchSaves = GameSaveDirectory.legacyDalSegnoAllAgePatchSaveDirectory(gamePath, patch);
            if (legacyPatchSaves != null && legacyPatchSaves.isDirectory() && !legacyPatchSaves.equals(target)) {
                SharedSaves.migrateMissing(legacyPatchSaves, target, game.profile());
            }
            SharedSaves.migrateMissing(internalDir, target, game.profile());
            return target;
        }
        File advData = null;
        if (new File(gamePath, "MES").isDirectory() || new File(gamePath, "mes").isDirectory()) {
            advData = gamePath;
        } else {
            for (String sub : new String[]{"AdvData", "Advdata", "advdata", "ADVDATA"}) {
                File candidate = new File(gamePath, sub);
                if (candidate.isDirectory()) { advData = candidate; break; }
            }
            if (advData == null) {
                File[] children = gamePath.listFiles();
                if (children != null) {
                    for (File c : children) {
                        if (c.isDirectory() && c.getName().equalsIgnoreCase("AdvData")) {
                            advData = c; break;
                        }
                    }
                }
            }
        }
        if (advData == null) advData = gamePath;

        File gameRoot = resolveGameRoot(gamePath, advData);
        File targetSaveDir = GameSaveDirectory.resolve(gameRoot, gamePath, advData);

        if (targetSaveDir != null && targetSaveDir.isDirectory() && isDirectoryWritable(targetSaveDir)) {
            if ("dc2pc".equals(game.profile().getId())) {
                try {
                    GameSaveDirectory.migrateDc2pcSnapshots(advData, targetSaveDir);
                } catch (IOException error) { Log.w(TAG, "DC2PC save migration failed", error); }
            }
            SharedSaves.migrateMissing(internalDir, targetSaveDir, game.profile());
            return targetSaveDir;
        }

        return internalDir;
    }

    String tr(String en, String id, String jp) { return uiLanguage.equals("id") ? id : uiLanguage.equals("jp") ? jp : en; }
    private String displayTitle(GameLibrary.Entry game) {
        if (game == null) return "Game";
        String localized = GameTitle.localizedDisplayName(game.title, game.profile().getId(), uiLanguage);
        return localized.isEmpty() ? "Game" : localized;
    }
    private String displayTitle(String rawTitle, String presetId) {
        GameTitle known = presetId != null ? GameTitle.byPresetId(presetId) : null;
        if (known != null) return known.localizedTitle(uiLanguage);
        return GameTitle.localizedDisplayName(rawTitle, null, uiLanguage);
    }
    private void addGamePreset(LinearLayout body, String presetId, String defaultPath) {
        GameTitle title = GameTitle.byPresetId(presetId);
        if (title == null) return;
        setting(body, title.localizedTitle(uiLanguage), "CIRCUS · ADV32",
                () -> showGameAddOptions(title.displayName, defaultPath, presetId));
    }
    private int dp(float value) { return (int) (value * getResources().getDisplayMetrics().density + .5f); }
    private Thread renderThread;
    private boolean namePromptShown;
    private volatile boolean nameDialogOpen;
    private volatile boolean dcpcNameDialogOpen;
    private AlertDialog dcpcNameDialog;
    private volatile boolean running;
    // Lifecycle flags are owned by the UI thread, not the render thread.
    private boolean resumed;
    private boolean surfaceReady;
    private boolean initialized;
    private boolean initializationFailed;
    private boolean awaitingStorageAccess;
    private String dataDir;
    private File activeSaveDir;
    private String pauseCheckpoint;
    private boolean retainSession = true, restorePausedSession;
    private int activePointerId = -1;
    private int secondaryPointerId = -1;
    private CursorOverlay cursorOverlay;
    private boolean cursorMovieFrame;
    private boolean cursorWindowFocused;
    private final ConcurrentLinkedQueue<Touch> touches = new ConcurrentLinkedQueue<>();
    // Dialog callbacks enqueue work; every native call still runs on the render thread.
    private final ConcurrentLinkedQueue<Runnable> menuCommands = new ConcurrentLinkedQueue<>();

    // Shell UI state, owned by the render thread; the volatile flags are also
    // cleared from onPause (UI thread) so no mode survives the background.
    private volatile boolean autoMode, skipMode, backlogOpen, slotMenuOpen;
    private boolean slotMenuLoading, slotsFromSidebar;
    private int lastLineSerial = -1;
    private long revealedAt;
    private boolean wasRevealed, choiceNotified, wasEnded;
    private long lastSkipTick;
    private static final int SLOT_COUNT = 100;
    private File pickerLatestFile, pickerLatestCopy;
    private File[] pickerSaveFiles;
    private File pickerSaveDir;
    private Paint badgePaint, badgeBgPaint;
    private Paint fpsPaint, fpsBgPaint;
    private volatile boolean showFps = true;
    private volatile int textureFilter = FrameFilter.DEFAULT;
    private volatile boolean stretchToScreen;
    private volatile boolean autoCheckUpdate = true;
    private float currentFps = 60.0f;
    private static boolean updateCheckedThisSession = false;
    private boolean checkingUpdate;
    private UpdateUi updateUi;
    private CloudSaveUi cloudSaveUi;
    private AlertDialog updateOffer;
    private static final String ACTION_UPDATE = "org.dc4engine.CHECK_UPDATE";
    private SimpleDateFormat dateFormat;

    // Parsed dc4Status fields.
    private int stLine;
    private boolean stChoice, stVoice, stAnim, stRevealed, stVisible, stEnded;
    private boolean stReviewing, stSidebar;
    private int autoDelayMs = 1200;
    private boolean waitVoice = true, stopAutoChoice = true, stopSkipChoice = true, skipAllowed = true, skipFast;

    private static final class Touch {
        final int action, x, y;
        final Boolean cursorEnabled;
        Touch(int action, int x, int y) {
            this.action = action; this.x = x; this.y = y; this.cursorEnabled = null;
        }
        private Touch(boolean cursorEnabled) {
            action = x = y = -1;
            this.cursorEnabled = cursorEnabled;
        }
        static Touch cursorMode(boolean enabled) { return new Touch(enabled); }
    }

    /** MS932, matching Windows CP932 rather than strict JIS-only decoding. */
    public String decodeSjis(byte[] bytes) { return new String(bytes, SJIS); }

    /** Reads an APK asset directly into memory so bundled fonts never duplicate onto app storage. */
    public byte[] readAssetBytes(String assetPath) {
        if (assetPath == null || assetPath.isEmpty()) return null;
        try (InputStream in = getAssets().open(assetPath);
             java.io.ByteArrayOutputStream out = new java.io.ByteArrayOutputStream()) {
            byte[] buf = new byte[65536];
            int n;
            while ((n = in.read(buf)) >= 0) out.write(buf, 0, n);
            return out.toByteArray();
        } catch (IOException e) {
            Log.w(TAG, "Cannot read bundled asset " + assetPath + ": " + e.getMessage());
            return null;
        }
    }

    private void notifyUser(String message) {
        if (message != null && !message.isEmpty())
            runOnUiThread(() -> Toast.makeText(this, message, Toast.LENGTH_LONG).show());
    }

    private void cleanupLegacyExtractedBundledFonts() {
        File legacyGothic = new File(getFilesDir(), "fonts/MSGOTHIC.TTC");
        File legacyPretendardDir = new File(getFilesDir(), "fonts/bundled");
        File legacyPretendard = new File(legacyPretendardDir, "PretendardJP-Bold.ttf");
        boolean changed = false;
        if (library != null) {
            for (GameLibrary.Entry entry : library.entries) {
                if (entry.font == null || entry.font.isEmpty()) continue;
                if (entry.font.equalsIgnoreCase(legacyGothic.getAbsolutePath())) {
                    entry.font = "";
                    changed = true;
                } else if (entry.font.equalsIgnoreCase(legacyPretendard.getAbsolutePath())) {
                    entry.font = GameFonts.BUNDLED_PRETENDARD;
                    changed = true;
                }
            }
            if (changed) persistLibrary();
        }
        if (legacyGothic.isFile()) legacyGothic.delete();
        if (legacyPretendard.isFile()) legacyPretendard.delete();
        if (legacyPretendardDir.isDirectory()) legacyPretendardDir.delete();
    }

    private String effectiveFont(GameLibrary.Entry game) {
        if (game == null) return "";
        File data = new File(game.path);
        GameProfile profile = game.profile();
        String selectedFont = game.font;
        File legacyGothic = new File(getFilesDir(), "fonts/MSGOTHIC.TTC");
        File legacyPretendard = new File(getFilesDir(), "fonts/bundled/PretendardJP-Bold.ttf");
        if (selectedFont != null && selectedFont.equalsIgnoreCase(legacyGothic.getAbsolutePath())) {
            selectedFont = GameFonts.BUNDLED_MS_GOTHIC;
        } else if (selectedFont != null && selectedFont.equalsIgnoreCase(legacyPretendard.getAbsolutePath())) {
            selectedFont = GameFonts.BUNDLED_PRETENDARD;
        }
        return GameFonts.resolveWithAssetDefault(profile, data, selectedFont);
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        if (Build.VERSION.SDK_INT >= 33) {
            // Route predictive Back through the same movie/menu handling as
            // the on-screen Back button instead of finishing the game activity.
            getOnBackInvokedDispatcher().registerOnBackInvokedCallback(
                    android.window.OnBackInvokedDispatcher.PRIORITY_DEFAULT, this::onBackPressed);
        }
        // Emulate Japanese system environment (Locale Emulator) by default
        Locale.setDefault(Locale.JAPAN);
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.N) {
            Locale.setDefault(Locale.Category.DISPLAY, Locale.JAPAN);
            Locale.setDefault(Locale.Category.FORMAT, Locale.JAPAN);
        }
        requestWindowFeature(Window.FEATURE_NO_TITLE);
        getWindow().setFlags(WindowManager.LayoutParams.FLAG_FULLSCREEN,
                WindowManager.LayoutParams.FLAG_FULLSCREEN);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        preferences = getSharedPreferences("launcher", MODE_PRIVATE);
        uiLanguage = preferences.getString("uiLanguage", "en");
        updateUi = new UpdateUi(this);
        cloudSaveUi = new CloudSaveUi(new CloudSaveUi.Host() {
            @Override public Arisa32Activity activity() { return Arisa32Activity.this; }
            @Override public String appLanguage() { return uiLanguage; }
            @Override public String tr(String en, String id, String jp) { return Arisa32Activity.this.tr(en, id, jp); }
            @Override public void notifyUser(String message) { Arisa32Activity.this.notifyUser(message); }
            @Override public void refreshLibraryIfVisible() { refreshRemoteLibrary(); }
            @Override public File resolveSavesDir(GameLibrary.Entry game) throws IOException {
                return savesDir(game, game.language);
            }
            @Override public String displayTitle(GameLibrary.Entry game) { return Arisa32Activity.this.displayTitle(game); }
            @Override public List<GameLibrary.Entry> libraryEntries() {
                return library != null ? library.visibleEntries() : Collections.emptyList();
            }
            @Override public AlertDialog.Builder dialog() {
                return new ArisaUi.DialogBuilder(Arisa32Activity.this, dialog -> settingsDialog = dialog);
            }
            @Override public void showSheet(String title, LinearLayout body) {
                if (settingsDialog != null) settingsDialog.dismiss();
                sheet(title, body);
            }
            @Override public void dismissSettings() {
                if (settingsDialog != null) { settingsDialog.dismiss(); settingsDialog = null; }
            }
            @Override public void trackDialog(AlertDialog dialog) { settingsDialog = dialog; }
        });
        retainSession = preferences.getBoolean("retainSession", true);
        showFps = preferences.getBoolean("showFps", true);
        textureFilter = FrameFilter.normalize(preferences.getInt(FrameFilter.PREFERENCE, FrameFilter.DEFAULT));
        autoCheckUpdate = preferences.getBoolean("autoCheckUpdate", true);
        if (!storageAccessGranted()) {
            ensureStorageAccess();
        }
        try { library = new GameLibrary(getFilesDir()); }
        catch (IOException error) { notifyUser(error.getMessage()); finish(); return; }
        cleanupLegacyExtractedBundledFonts();
        if (savedInstanceState != null) {
            documentGame = library.find(savedInstanceState.getString("documentGameId", ""));
            documentLanguage = savedInstanceState.getString("documentLanguage");
            exportIncludeCompanions = savedInstanceState.getBoolean("exportIncludeCompanions", true);
        }
        showLibrary();
        if (ACTION_UPDATE.equals(getIntent().getAction())) {
            getIntent().setAction(Intent.ACTION_MAIN);
            checkForUpdates(true);
        } else if (autoCheckUpdate) {
            checkForUpdates(false);
        }
        String resumeGame = preferences.getString("pausedGame", "");
        String resumeLanguage = preferences.getString("pausedLanguage", "");
        if (retainSession && storageAccessGranted() && !resumeGame.isEmpty()) {
            for (GameLibrary.Entry game : library.entries) {
                if (!game.id.equals(resumeGame) || !game.language.equals(resumeLanguage)) continue;
                File saveDir = usesDcpcSaveData(game) ? GameSaveDirectory.dcpcSaveDirectory(gamePath(game)) : null;
                if (checkpointFile(game, saveDir).isFile() || (saveDir != null && internalCheckpoint(game).isFile())) {
                    restorePausedSession = true;
                    launchGame(game);
                }
                break;
            }
        }
        if (library.entries.isEmpty()) {
            File found = resolveDataDir();
            if (found != null) registerPath(found, null, null, false);
        }
    }

    private void createGameSurface() {
        gameLayout = new FrameLayout(this);
        gameLayout.setBackgroundColor(Color.BLACK);
        gameLayout.setFitsSystemWindows(true);
        surface = new SurfaceView(this);
        surface.getHolder().addCallback(this);
        // Keep the surface at its actual size so drawing and touch use the same viewport.
        surface.setOnTouchListener((v, event) -> {
            // Waiting on the storage grant: a tap re-opens the settings screen.
            if (!running && awaitingStorageAccess) {
                if (event.getActionMasked() == MotionEvent.ACTION_UP) ensureStorageAccess();
                return true;
            }
            if (!running) return true;
            if (cursorOverlay != null && cursorOverlay.handleTouch(event)) {
                if (event.getActionMasked() == MotionEvent.ACTION_UP) v.performClick();
                return true;
            }
            int action = event.getActionMasked();
            RectF viewport = inputViewport(surface.getWidth(), surface.getHeight());
            // Allow a second finger to press side-margin minigame controls (x < 160 or x >= 1120)
            // while the primary finger drags or holds the opposite flipper/playfield.
            if (action == MotionEvent.ACTION_POINTER_DOWN && secondaryPointerId < 0) {
                int pIdx = event.getActionIndex();
                int sx = ScreenViewport.gameX(viewport, event.getX(pIdx), event.getY(pIdx));
                int sy = ScreenViewport.gameY(viewport, event.getX(pIdx), event.getY(pIdx));
                if (sx >= 0 && (sx < 160 || sx >= 1120)) {
                    secondaryPointerId = event.getPointerId(pIdx);
                    touches.offer(new Touch(MotionEvent.ACTION_DOWN, sx, sy));
                }
                return true;
            }
            if (action == MotionEvent.ACTION_POINTER_UP &&
                    event.getPointerId(event.getActionIndex()) == secondaryPointerId) {
                int pIdx = event.getActionIndex();
                int sx = ScreenViewport.gameX(viewport, event.getX(pIdx), event.getY(pIdx));
                int sy = ScreenViewport.gameY(viewport, event.getX(pIdx), event.getY(pIdx));
                secondaryPointerId = -1;
                touches.offer(new Touch(MotionEvent.ACTION_UP, sx, sy));
                return true;
            }
            // Only the finger that began the gesture participates for primary drag/tap.
            if (action == MotionEvent.ACTION_DOWN) activePointerId = event.getPointerId(0);
            if (action == MotionEvent.ACTION_POINTER_UP &&
                    event.getPointerId(event.getActionIndex()) == activePointerId)
                action = MotionEvent.ACTION_CANCEL;
            if (action != MotionEvent.ACTION_DOWN && action != MotionEvent.ACTION_UP &&
                    action != MotionEvent.ACTION_MOVE && action != MotionEvent.ACTION_CANCEL) return true;
            int index = event.findPointerIndex(activePointerId);
            if (index < 0) action = MotionEvent.ACTION_CANCEL;
            int x = -1, y = -1;
            if (index >= 0) {
                x = ScreenViewport.gameX(viewport, event.getX(index), event.getY(index));
                y = ScreenViewport.gameY(viewport, event.getX(index), event.getY(index));
            }
            touches.offer(new Touch(action, x, y));
            if (action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_CANCEL) {
                activePointerId = -1;
                if (action == MotionEvent.ACTION_CANCEL) secondaryPointerId = -1;
            }
            if (action == MotionEvent.ACTION_UP) v.performClick();
            return true;
        });
        surface.setOnHoverListener((v, event) -> {
            if (!running || !isDalSegno() || activePointerId >= 0) return false;
            int action = event.getActionMasked();
            if (action == MotionEvent.ACTION_HOVER_EXIT) {
                touches.offer(new Touch(MotionEvent.ACTION_MOVE, -1, -1));
            } else if (action == MotionEvent.ACTION_HOVER_ENTER || action == MotionEvent.ACTION_HOVER_MOVE) {
                RectF bounds = viewport(v.getWidth(), v.getHeight());
                int x = ScreenViewport.gameX(bounds, event.getX(), event.getY());
                int y = ScreenViewport.gameY(bounds, event.getX(), event.getY());
                touches.offer(new Touch(MotionEvent.ACTION_MOVE, x, y));
            } else {
                return false;
            }
            return true;
        });
        gameLayout.addView(surface, new FrameLayout.LayoutParams(-1, -1));
        cursorMovieFrame = false;
        cursorOverlay = new CursorOverlay(this, (action, x, y) -> touches.offer(new Touch(action, x, y)));
        cursorOverlay.setCursorEnabled(selected != null && selected.cursorEnabled);
        gameLayout.addView(cursorOverlay, new FrameLayout.LayoutParams(-1, -1));
        surface.addOnLayoutChangeListener((v, l, t, r, b, ol, ot, or, ob) -> {
            if (cursorOverlay != null) cursorOverlay.setViewport(inputViewport(r-l, b-t));
        });
        addSettingsBubble();
        if (selected.remote && bridge != null) {
            pingMeter = new BridgePingMeter(this, bridge.ping());
            gameLayout.addView(pingMeter);
            galleryBack.addOnLayoutChangeListener((v, l, t, r, b, ol, ot, or, ob) -> clampBubble());
        }
        if (!isDalSegno() || selected.remote) {
            showLaunchOverlay(null);
        }
        setContentView(gameLayout);
        applyFullscreen();
    }

    private void applyFullscreen() {
        boolean fullscreen = !inLibrary && selected != null && selected.fullscreen;
        Window window = getWindow();
        View decor = window.getDecorView();
        window.addFlags(WindowManager.LayoutParams.FLAG_FULLSCREEN);
        if (Build.VERSION.SDK_INT >= 28) {
            WindowManager.LayoutParams attributes = window.getAttributes();
            attributes.layoutInDisplayCutoutMode = fullscreen
                    ? WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES
                    : WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_DEFAULT;
            window.setAttributes(attributes);
        }
        if (!inLibrary && gameLayout != null) {
            gameLayout.setFitsSystemWindows(!fullscreen);
            gameLayout.setPadding(0, 0, 0, 0);
            gameLayout.requestApplyInsets();
        }
        if (Build.VERSION.SDK_INT >= 30) {
            WindowInsetsController controller = window.getInsetsController();
            if (controller != null) {
                controller.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
                controller.hide(WindowInsets.Type.statusBars());
                if (fullscreen) controller.hide(WindowInsets.Type.navigationBars());
                else controller.show(WindowInsets.Type.navigationBars());
            }
        } else {
            decor.setSystemUiVisibility(View.SYSTEM_UI_FLAG_FULLSCREEN
                    | (fullscreen ? View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY : 0));
        }
    }

    private void setFullscreen(GameLibrary.Entry game, boolean enabled) {
        game.fullscreen = enabled;
        persistGameSettings(game);
        if (!inLibrary && selected == game) applyFullscreen();
    }

    private void updateViewport() {
        activePointerId = -1;
        secondaryPointerId = -1;
        touches.offer(new Touch(MotionEvent.ACTION_CANCEL, -1, -1));
        if (cursorOverlay != null && surface != null) {
            cursorOverlay.cancelGesture();
            cursorOverlay.setViewport(inputViewport(surface.getWidth(), surface.getHeight()));
        }
        clampBubble();
        if (movieMediaPlayer != null)
            adjustTextureViewAspectRatio(movieMediaPlayer.getVideoWidth(), movieMediaPlayer.getVideoHeight());
    }

    private RectF viewport(int width, int height) {
        return ScreenViewport.frame(width, height, stretchToScreen);
    }

    private RectF inputViewport(int width, int height) {
        if (!galleryPreviewActive || !isDcpc()) return viewport(width, height);
        return ScreenViewport.movie(ScreenViewport.frame(width, height, true), 4, 3, false);
    }

    private void updateCursorActivity() {
        if (cursorOverlay != null) cursorOverlay.setActive(running && resumed && cursorWindowFocused
                && !inLibrary && launchOverlay == null && !moviePlaying && !cursorMovieFrame);
    }

    private void setCursorEnabled(GameLibrary.Entry game, boolean enabled) {
        game.cursorEnabled = enabled;
        persistGameSettings(game);
        if (!inLibrary && selected == game && cursorOverlay != null) {
            activePointerId = -1;
            touches.offer(new Touch(MotionEvent.ACTION_CANCEL, -1, -1));
            cursorOverlay.setCursorEnabled(enabled);
            touches.offer(Touch.cursorMode(enabled));
            updateCursorActivity();
        }
    }

    /**
     * Finds DC4/AdvData on shared storage without assuming letter case; Android
     * filesystems are case-sensitive and file managers rename freely. Needs
     * all-files access on Android 11+ (or the legacy read permission below).
     */
    public static class StorageLocation {
        public final String id;
        public final String label;
        public final File root;
        public final boolean isRemovable;
        public final boolean isPrimary;

        public StorageLocation(String id, String label, File root, boolean isRemovable, boolean isPrimary) {
            this.id = id;
            this.label = label;
            this.root = root;
            this.isRemovable = isRemovable;
            this.isPrimary = isPrimary;
        }
    }

    private List<StorageLocation> getStorageLocations() {
        ArrayList<StorageLocation> list = new ArrayList<>();
        HashSet<String> seenPaths = new HashSet<>();

        // 1. Primary external storage (/storage/emulated/0)
        File primary = Environment.getExternalStorageDirectory();
        if (primary != null && primary.isDirectory()) {
            try {
                String cPath = primary.getCanonicalPath();
                seenPaths.add(cPath);
                list.add(new StorageLocation("primary", tr("Internal Storage", "Penyimpanan Internal", "内部ストレージ"), primary, false, true));
            } catch (IOException ignored) {}
        }

        // 2. StorageManager (API 24+)
        try {
            StorageManager sm = (StorageManager) getSystemService(STORAGE_SERVICE);
            if (sm != null && Build.VERSION.SDK_INT >= Build.VERSION_CODES.N) {
                List<StorageVolume> volumes = sm.getStorageVolumes();
                for (StorageVolume sv : volumes) {
                    File dir = null;
                    if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
                        dir = sv.getDirectory();
                    } else {
                        try {
                            java.lang.reflect.Method m = sv.getClass().getMethod("getPathFile");
                            dir = (File) m.invoke(sv);
                        } catch (Throwable ignored) {
                            try {
                                java.lang.reflect.Method m = sv.getClass().getMethod("getPath");
                                String p = (String) m.invoke(sv);
                                if (p != null) dir = new File(p);
                            } catch (Throwable ignored2) {}
                        }
                    }
                    if (dir != null && dir.isDirectory()) {
                        String cPath = dir.getCanonicalPath();
                        if (!seenPaths.contains(cPath)) {
                            seenPaths.add(cPath);
                            boolean removable = sv.isRemovable();
                            String desc = sv.getDescription(this);
                            String label = (desc != null && !desc.isEmpty()) ? desc : (removable ? tr("External Storage", "Penyimpanan Eksternal", "外部ストレージ") : tr("Internal Storage", "Penyimpanan Internal", "内部ストレージ"));
                            list.add(new StorageLocation(dir.getName(), label, dir, removable, sv.isPrimary()));
                        }
                    }
                }
            }
        } catch (Throwable ignored) {}

        // 3. getExternalFilesDirs(null)
        try {
            File[] extDirs = getExternalFilesDirs(null);
            if (extDirs != null) {
                for (File f : extDirs) {
                    if (f == null) continue;
                    String abs = f.getAbsolutePath();
                    int idx = abs.indexOf("/Android/data");
                    if (idx > 0) {
                        File volRoot = new File(abs.substring(0, idx));
                        if (volRoot.isDirectory()) {
                            String cPath = volRoot.getCanonicalPath();
                            if (!seenPaths.contains(cPath)) {
                                seenPaths.add(cPath);
                                String name = volRoot.getName();
                                String label = tr("External Storage (" + name + ")", "Penyimpanan Eksternal (" + name + ")", "外部ストレージ (" + name + ")");
                                list.add(new StorageLocation(name, label, volRoot, true, false));
                            }
                        }
                    }
                }
            }
        } catch (Throwable ignored) {}

        // 4. Scan /storage directly
        try {
            File storageDir = new File("/storage");
            File[] dirs = storageDir.listFiles();
            if (dirs != null) {
                for (File d : dirs) {
                    if (!d.isDirectory()) continue;
                    String name = d.getName();
                    if (name.equalsIgnoreCase("self") || name.equalsIgnoreCase("emulated") || name.equalsIgnoreCase("knox")) continue;
                    String cPath = d.getCanonicalPath();
                    if (!seenPaths.contains(cPath)) {
                        seenPaths.add(cPath);
                        String label = tr("External Storage (" + name + ")", "Penyimpanan Eksternal (" + name + ")", "外部ストレージ (" + name + ")");
                        list.add(new StorageLocation(name, label, d, true, false));
                    }
                }
            }
        } catch (Throwable ignored) {}

        return list;
    }

    private File resolveUriToDirectPath(Uri uri) {
        if (uri == null) return null;
        if ("file".equalsIgnoreCase(uri.getScheme())) return new File(uri.getPath());
        if (!"content".equalsIgnoreCase(uri.getScheme())) return null;
        if (!"com.android.externalstorage.documents".equals(uri.getAuthority())) return null;

        String docId = DocumentsContract.isTreeUri(uri)
                ? DocumentsContract.getTreeDocumentId(uri)
                : DocumentsContract.getDocumentId(uri);
        if (docId == null) return null;

        String[] parts = docId.split(":", 2);
        String volume = parts[0];
        String relative = parts.length > 1 ? parts[1] : "";
        if ("primary".equalsIgnoreCase(volume)) {
            return new File(Environment.getExternalStorageDirectory(), relative);
        }
        File candidate = new File("/storage/" + volume, relative);
        if (candidate.exists()) return candidate;
        File candidateMnt = new File("/mnt/media_rw/" + volume, relative);
        if (candidateMnt.exists()) return candidateMnt;
        for (StorageLocation loc : getStorageLocations()) {
            if (loc.root.getName().equalsIgnoreCase(volume)) return new File(loc.root, relative);
        }
        return candidate;
    }

    private File findSharedDataDir() {
        for (StorageLocation loc : getStorageLocations()) {
            File hit = findSharedDataInRoot(loc.root);
            if (hit != null) return hit;
        }
        return null;
    }

    private File findSharedDataInRoot(File root) {
        File[] entries = root == null ? null : root.listFiles();
        if (entries == null) return null;
        for (File entry : entries) {
            File hit = probeSharedEntry(entry);
            if (hit != null) return hit;
        }
        return null;
    }

    private File probeSharedEntry(File entry) {
        if (!entry.isDirectory() || !isSharedContainerName(entry.getName())) return null;
        File hit = probeAdvData(entry);
        if (hit != null) return hit;
        if (GameLibrary.kirikiriGame(entry) != null) return null;
        File[] inner = entry.listFiles();
        if (inner == null) return null;
        for (File child : inner) {
            if (!child.isDirectory() || !isSharedChildName(child.getName())) continue;
            File subHit = probeDir(child);
            if (subHit == null) subHit = probeAdvData(child);
            if (subHit != null) return subHit;
        }
        return null;
    }

    private File probeAdvData(File dir) {
        File hit = probeDir(new File(dir, "AdvData"));
        return hit != null ? hit : probeDir(new File(dir, "Advdata"));
    }

    private static boolean isSharedContainerName(String raw) {
        String name = raw.toLowerCase(Locale.ROOT);
        return name.contains("dc4") || name.contains("plus harmony") || name.contains("dc3")
                || name.contains("dc2") || name.contains("dal segno") || name.equals("circus")
                || name.equals("games") || name.equals("gamehub");
    }

    private static boolean isSharedChildName(String raw) {
        String name = raw.toLowerCase(Locale.ROOT);
        return name.equals("advdata") || name.contains("dc4") || name.contains("plus harmony")
                || name.contains("dc3") || name.contains("dc2") || name.contains("ds");
    }

    private File resolveDataDir() {
        String extra = getIntent().getStringExtra("data_dir");
        if (extra != null) {
            File hit = probeDir(new File(extra));
            if (hit != null) return hit;
        }
        File external = getExternalFilesDir(null);
        if (external != null) {
            File hit = probeDir(new File(external, "AdvData"));
            if (hit != null) return hit;
        }
        File hit = probeDir(new File(getFilesDir(), "AdvData"));
        if (hit != null) return hit;

        for (StorageLocation loc : getStorageLocations()) {
            File r = loc.root;
            hit = probeDir(new File(r, "DC4PH/AdvData"));
            if (hit != null) return hit;
            hit = probeDir(new File(r, "DC4/AdvData"));
            if (hit != null) return hit;
            hit = probeDir(new File(r, "AdvData"));
            if (hit != null) return hit;
        }
        return findSharedDataDir();
    }

    /** True when the app is allowed to read arbitrary shared-storage paths. */
    private boolean storageAccessGranted() {
        if (Build.VERSION.SDK_INT >= 30) return Environment.isExternalStorageManager();
        if (Build.VERSION.SDK_INT >= 23) {
            return checkSelfPermission(Manifest.permission.READ_EXTERNAL_STORAGE)
                    == PackageManager.PERMISSION_GRANTED;
        }
        return true; // Permissions are granted at installation on Android 5.x (API < 23)
    }

    /**
     * The app-specific folders always work; shared storage (DC4/AdvData) needs
     * the user's explicit grant. Returns false when access still must be given.
     */
    private boolean ensureStorageAccess() {
        if (storageAccessGranted()) return true;
        awaitingStorageAccess = true;
        if (Build.VERSION.SDK_INT >= 30) {
            notifyUser(tr("Allow Arisa32 to read your game folder.", "Izinkan Arisa32 membaca folder game Anda.", "Arisa32 にゲームフォルダーの読み取りを許可してください。"));
            Intent intent = new Intent(Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION,
                    Uri.parse("package:" + getPackageName()));
            try {
                startActivity(intent);
            } catch (RuntimeException error) {
                startActivity(new Intent(Settings.ACTION_MANAGE_ALL_FILES_ACCESS_PERMISSION));
            }
        } else if (Build.VERSION.SDK_INT >= 23) {
            notifyUser(tr("Allow Arisa32 to read your game folder.", "Izinkan Arisa32 membaca folder game Anda.", "Arisa32 にゲームフォルダーの読み取りを許可してください。"));
            requestPermissions(new String[]{Manifest.permission.READ_EXTERNAL_STORAGE}, 1);
        }
        return false;
    }

    // Starting/stopping is always on the UI thread. No JNI call can race quit:
    // native lifecycle access happens only before start or after a full join.
    private void startRendering() {
        if (!resumed || inLibrary || ioBusy || selected == null || !surfaceReady || renderThread != null || initializationFailed) return;
        if (!selected.remote && GameLibrary.probeDir(gamePath(selected)) == null) {
            leaveGame(true);
            notifyUser(tr("Game files are unavailable. Your saves remain in Arisa32. Add the game folder again to play.",
                    "Berkas game tidak tersedia. Simpanan tetap disimpan di Arisa32. Tambahkan kembali folder game untuk bermain.",
                    "ゲームデータを読み取れません。セーブはArisa32に保持されています。ゲームフォルダーを再追加してください。"));
            return;
        }
        if (!initialized) {
            dataDir = selected.path;
            try {
                activeSaveDir = savesDir(selected, selected.language);
                if (!SaveFileAccess.beginGame(this, activeSaveDir, privateSaveRoot(selected))) throw new SaveFileAccess.BusyException();
                SaveArchive.recover(activeSaveDir);
                activeSaveDir.mkdirs();
                pauseCheckpoint = checkpointFile(selected, activeSaveDir).getAbsolutePath();
                dc4Configure(activeSaveDir.getAbsolutePath(), selected.overlay(), selected.encoding(), effectiveFont(selected), selected.language);
                dc4ConfigureDisplay(selected.fontSize, selected.visualEffectLevel);
                if (DiagTrailLog.enabled()) {
                    String diagPath = DiagTrailLog.beginSession(this, selected, dataDir, activeSaveDir.getAbsolutePath(),
                            canvasOnlySurface, textureFilter, stretchToScreen, selected.visualEffectLevel > 0, showFps);
                    dc4SetDiagLogPath(diagPath);
                }
                Log.i(TAG, "data dir: " + dataDir);
                initialized = dc4Init(dataDir);
            } catch (IOException error) {
                Log.e(TAG, "Could not prepare saves for " + dataDir, error);
            }
            if (!initialized) {
                SaveFileAccess.endGame(this);
                initializationFailed = true;
                Log.e(TAG, "dc4Init failed: " + dataDir);
                if (selected.remote) {
                    if (bridge != null) bridge.returnGame();
                    showLaunchOverlay(tr("Could not start the game. Check the game profile and AdvData folder in Bridge.",
                            "Game gagal dimulai. Periksa profil game dan folder AdvData di Bridge.",
                            "ゲームを起動できません。BridgeでゲームのプロファイルとAdvDataフォルダーを確認してください。"));
                    return;
                }
                showLaunchOverlay(tr("The game could not start. Check that the complete AdvData folder is available, then add it again.",
                        "Game tidak dapat dimulai. Pastikan folder AdvData lengkap tersedia, lalu tambahkan kembali.",
                        "ゲームを起動できません。完全な AdvData フォルダーを確認し、再追加してください。"));
                return;
            }
            if (selected.remote && bridge != null) bridge.logLaunchTime("Remote game initialized");
        }
        notifyUser(dc4SetPaused(false, pauseCheckpoint));
        if (restorePausedSession) {
            restorePausedSession = false;
            File checkpoint = new File(pauseCheckpoint);
            if (usesDcpcSaveData(selected) && !checkpoint.isFile()) checkpoint = internalCheckpoint(selected);
            String error = dc4Load(checkpoint.getAbsolutePath());
            if (!error.isEmpty()) notifyUser(error);
            lastLineSerial = -1;
        }
        touches.clear();
        dc4LogSetCursorEnabled(selected.cursorEnabled);
        running = true;
        cursorMovieFrame = false;
        updateCursorActivity();
        firstFramePending = launchOverlay != null;
        updatePingMeter();
        final View pendingOverlay = launchOverlay;
        final boolean dalSegno = isDalSegno();
        final boolean dcpc = isDcpc();
        final boolean dc3 = Dc3Profile.isFamily(currentProfile().getId());
        renderThread = new Thread(() -> {
            Bitmap frame = Bitmap.createBitmap(W, H, Bitmap.Config.ARGB_8888);
            SurfaceFrameRenderer renderer = new SurfaceFrameRenderer(surface.getHolder(), !canvasOnlySurface,
                    (canvas, vp, dest, fitted) -> drawOverlays(canvas, vp, getActiveFrameInVp(fitted, dest, vp)));
            Bitmap movieBitmap = null;
            Bitmap stillGalleryFrame = null, movingGalleryFrame = null;
            long stillGalleryInfo = 0;
            boolean cursorMovie = false;
            final CursorOverlay renderingCursor = cursorOverlay;
            long fpsLastTime = SystemClock.uptimeMillis();
            int fpsFrameCount = 0;
            long diagLastSampleMs = 0;
            int diagSamples = 0;
            final android.os.Handler diagHandler = DiagTrailLog.enabled()
                    ? new android.os.Handler(android.os.Looper.getMainLooper()) : null;
            try {
                while (running) {
                    long started = SystemClock.uptimeMillis();
                    if (showFps) {
                        fpsFrameCount++;
                        if (started - fpsLastTime >= 500) {
                            currentFps = (fpsFrameCount * 1000.0f) / Math.max(1, started - fpsLastTime);
                            fpsFrameCount = 0;
                            fpsLastTime = started;
                        }
                    }
                    try {
                        Runnable command;
                        while ((command = menuCommands.poll()) != null) {
                            if (!quitAfterMenuVoice) command.run();
                        }
                        Touch touch;
                        while ((touch = touches.poll()) != null) dispatchTouch(touch);
                        if (selected.remote && dc4ReplayFailed()) {
                            notifyUser(tr("Couldn’t load this track from your PC. Try selecting it again.",
                                    "Lagu dari PC gagal dimuat. Coba pilih lagi.",
                                    "PCから曲を読み込めませんでした。もう一度選択してください。"));
                        }
                        pollPersonalName();
                        Bitmap displayBitmap = frame;
                        boolean stillGallery = false;
                        boolean preview = dc4GalleryPreviewActive();
                        boolean confirming = dc4ConfirmActive();
                        if (preview && !confirming && !dc3) {
                            long info = dcpc || dalSegno ? dc4NativeGalleryFrameInfo() : 0;
                            if (info != 0) {
                                if (info != stillGalleryInfo) {
                                    int width = (int) (info >>> 16) & 0xffff;
                                    int height = (int) info & 0xffff;
                                    Bitmap next = Bitmap.createBitmap(width, height, Bitmap.Config.ARGB_8888);
                                    if (dc4GalleryFrame(next)) {
                                        stillGalleryFrame = next;
                                        stillGalleryInfo = info;
                                    }
                                }
                                stillGallery = info == stillGalleryInfo;
                                if (stillGallery) displayBitmap = stillGalleryFrame;
                            } else if (!dalSegno) {
                                int size = dcpc ? (H * 4 / 3) << 16 | H : gallerySurfaceSize();
                                int width = size >>> 16, height = size & 0xffff;
                                if (movingGalleryFrame == null || movingGalleryFrame.getWidth() != width
                                        || movingGalleryFrame.getHeight() != height)
                                    movingGalleryFrame = Bitmap.createBitmap(width, height, Bitmap.Config.ARGB_8888);
                                if (dc4GalleryFrame(movingGalleryFrame)) displayBitmap = movingGalleryFrame;
                            }
                        } else {
                            stillGalleryFrame = movingGalleryFrame = null;
                            stillGalleryInfo = 0;
                        }
                        boolean fitGallery = stillGallery || (dcpc && displayBitmap != frame);
                        if (displayBitmap == frame) {
                            if (confirming) dc4ConfirmFrame(frame);
                            else if (dc4MenuActive()) dc4MenuFrame(frame);
                            else if (slotMenuOpen) dc4SlotsFrame(frame);
                            else if (backlogOpen) dc4LogFrame(frame);
                            else {
                                dc4SetPlaybackModes(autoMode, skipMode);
                                dc4RenderScene(frame, skipMode);
                            }
                        }
                        int movieSize = confirming ? 0 : dc4MovieFrameSize();
                        if (movieSize != 0) {
                            int movieWidth = movieSize >>> 16, movieHeight = movieSize & 0xffff;
                            boolean newBitmap = movieBitmap == null || movieBitmap.getWidth() != movieWidth ||
                                    movieBitmap.getHeight() != movieHeight;
                            if (newBitmap) {
                                // Drop the previous texture reference; the render thread owns this bitmap.
                                movieBitmap = Bitmap.createBitmap(movieWidth, movieHeight, Bitmap.Config.ARGB_8888);
                            }
                            if (dc4MovieFrame(movieBitmap, newBitmap)) displayBitmap = movieBitmap;
                        } else movieBitmap = null;
                        pollStatus();
                        if (dcpc && dc4GalleryPreviewActive()) autoMode = skipMode = false;
                        else driveModes(SystemClock.uptimeMillis());
                        boolean isMovie = displayBitmap == movieBitmap && movieBitmap != null;
                        if (cursorMovie != isMovie) {
                            cursorMovie = isMovie;
                            runOnUiThread(() -> {
                                if (cursorOverlay != renderingCursor) return;
                                cursorMovieFrame = isMovie;
                                updateCursorActivity();
                            });
                        }
                        int applied = renderer.draw(displayBitmap, isMovie, stretchToScreen, textureFilter,
                                autoMode || skipMode || showFps, fitGallery && !isMovie, stillGallery && !isMovie);
                        if (DiagTrailLog.enabled() && applied >= 0 && diagSamples < 24
                                && started - diagLastSampleMs >= 1000) {
                            diagLastSampleMs = started;
                            diagSamples++;
                            DiagTrailLog.sampleBitmap(displayBitmap, applied, renderer.lastBackend(), currentFps,
                                    renderer.lastDestination());
                            if (diagSamples == 2 || diagSamples == 5 || diagSamples == 8 || diagSamples == 12) {
                                final int shot = diagSamples;
                                runOnUiThread(() -> DiagTrailLog.sampleSurface(surface, diagHandler, "t" + shot));
                            }
                        }
                        canvasOnlySurface = !renderer.usesGles();
                        if (applied >= 0 && firstFramePending) {
                            firstFramePending = false;
                            runOnUiThread(() -> {
                                if (launchOverlay == pendingOverlay && !initializationFailed) {
                                    gameLayout.removeView(launchOverlay); launchOverlay = null;
                                    if (pingMeter != null && bridge != null) bridge.logLaunchTime("First remote frame rendered");
                                    updatePingMeter();
                                    updateCursorActivity();
                                }
                            });
                        }
                        updateGalleryBack(!firstFramePending && !moviePlaying && dc4GalleryPreviewActive());
                    } catch (RuntimeException error) {
                        if (running) {
                            Log.e(TAG, "render loop failed", error);
                            notifyUser("Rendering stopped. See logcat dc4.");
                        }
                        running = false;
                    }
                    try {
                        Thread.sleep(Math.max(1, 16 - (SystemClock.uptimeMillis() - started)));
                    } catch (InterruptedException ignored) { break; }
                }
            } finally {
                renderer.close();
                updateGalleryBack(false);
                runOnUiThread(() -> {
                    if (cursorOverlay == renderingCursor) {
                        updateCursorActivity();
                        updatePingMeter();
                    }
                });
            }
        }, "dc4-render");
        renderThread.start();
    }

    private int gallerySurfaceSize() {
        Rect bounds = surface.getHolder().getSurfaceFrame();
        RectF viewport = ScreenViewport.frame(bounds.width(), bounds.height(), stretchToScreen);
        int units = Math.max(1, Math.min(240,
                (int) Math.ceil(Math.max(viewport.width() / 16, viewport.height() / 9))));
        return (units * 16) << 16 | (units * 9);
    }

    private void stopRendering() {
        stopRendering(true);
    }

    private void stopRendering(boolean saveCheckpoint) {
        running = false;
        updatePingMeter();
        updateCursorActivity();
        Thread thread = renderThread;
        if (thread != null) {
            thread.interrupt();
            boolean interrupted = false;
            for (;;) {
                try { thread.join(); break; }
                catch (InterruptedException ignored) { interrupted = true; }
            }
            renderThread = null;
            if (interrupted) Thread.currentThread().interrupt();
        }
        touches.clear();
        menuCommands.clear();
        activePointerId = -1;
        updateGalleryBack(false);
        if (initialized) {
            preserveSavesWhenGameMissing();
            notifyUser(dc4SetPaused(true, saveCheckpoint && retainSession ? pauseCheckpoint : ""));
        }
    }

    private void preserveSavesWhenGameMissing() {
        if (selected == null || selected.remote || activeSaveDir == null
                || GameLibrary.probeDir(gamePath(selected)) != null) return;
        try (SaveFileAccess.Lease ignored = SaveFileAccess.acquireForPausedGame(privateSaveRoot(selected), this)) {
            File fallback = SharedSaves.prepare(privateSaveRoot(selected), selected.profile());
            if (!fallback.equals(activeSaveDir) && activeSaveDir.isDirectory()) {
                SharedSaves.migrateMissing(activeSaveDir, fallback, selected.profile());
            }
            dc4RelocateSaveDirectory(fallback.getAbsolutePath());
            activeSaveDir = fallback;
            pauseCheckpoint = internalCheckpoint(selected).getAbsolutePath();
            SaveFileAccess.beginGame(this, fallback, privateSaveRoot(selected));
        } catch (IOException error) {
            Log.e(TAG, "Could not preserve saves after game folder disappeared", error);
            dc4RelocateSaveDirectory("");
            pauseCheckpoint = "";
            notifyUser(error.getMessage());
        }
    }

    // ------------------------------------------------------------------ input

    /** Routes one queued touch to the open overlay or to the native scene. */
    private void dispatchTouch(Touch touch) {
        if (dcpcNameDialogOpen) return;
        if (touch.cursorEnabled != null) {
            dc4LogSetCursorEnabled(touch.cursorEnabled);
            return;
        }
        if (quitAfterMenuVoice) return;
        if(dc4ConfirmActive()){
            handleOriginalAction(dc4ConfirmTouch(touch.action,touch.x,touch.y));return;
        }
        if (dc4MenuActive()) {
            handleOriginalAction(dc4MenuTouch(touch.action, touch.x, touch.y));
            return;
        }
        if (backlogOpen) { backlogTouch(touch); return; }
        if (slotMenuOpen) { slotTouch(touch); return; }
        final String out = dc4Touch(touch.action, touch.x, touch.y);
        if (out == null) return;
        if ("quit".equals(out) || ":quit".equals(out) || "end".equals(out)) {
            handleOriginalAction("quit");
        } else if (out.startsWith(":")) {
            shellAction(out);
        } else if (!out.isEmpty()) {
            notifyUser(out);
        } else if (touch.action == MotionEvent.ACTION_UP && touch.x >= 0) {
            // A plain scene tap cancels auto/skip, like the desktop shell.
            if (!stChoice || stopAutoChoice) autoMode = false;
            if (!stChoice || stopSkipChoice) skipMode = false;
        }
    }

    private void shellAction(String tag) {
        switch (tag) {
            case ":dcpcname":
                openDcpcNameEditor();
                break;
            case ":namegiven":
            case ":namefamily":
            case ":nameedit":
                namePromptShown = false;
                pollPersonalName();
                break;
            case ":auto":
                autoMode = !stChoice && !autoMode;
                skipMode = false;
                break;
            case ":rapid":
            case ":skip":
            case ":aaskip":
                skipMode = !stChoice && !skipMode;
                autoMode = false;
                break;
            case ":backlog":
            case ":aalog":
                openBacklog();
                break;
            case ":up":
            case ":down":
                autoMode = skipMode = false;
                dc4BrowseDialogue(tag.equals(":up") ? -1 : 1);
                break;
            case ":sidebarclose":
                autoMode = skipMode = false;
                dc4SetSidebarVisible(false);
                break;
            case ":sidebarwin":
            case ":full":
            case ":aawin_size":
                autoMode = skipMode = false;
                dc4CloseSidebarImmediately();
                runOnUiThread(() -> {
                    if (selected != null) setFullscreen(selected, !selected.fullscreen);
                });
                break;
            case ":qs":
            case ":aaqsave":
            case ":qsave":
                autoMode=skipMode=false;handleOriginalAction(dc4RequestConfirm("quick-save"));
                break;
            case ":ql":
            case ":aaqload":
                autoMode=skipMode=false;handleOriginalAction(dc4RequestConfirm("quick-load"));
                break;
            case ":ds":
            case ":aasave":
                openSlots(false);
                break;
            case ":dl":
            case ":aaload":
                openSlots(true);
                break;
            case ":option":
            case ":aaconfig":
            case ":menu":
                closeMenus();
                dc4CloseSidebarImmediately();
                autoMode = skipMode = false;
                notifyUser(dc4OpenMenu("config"));
                break;
            case ":aatitle":
                String profileId = currentProfile().getId();
                if (!"dc2dm".equals(profileId) && !DcPlusCommunicationProfile.isFamily(profileId)) dc4CloseSidebarImmediately();
                autoMode=skipMode=false;handleOriginalAction(dc4RequestConfirm("title"));
                break;
            case ":n":
            case ":off":
            case ":close":
            case ":clear":
            case ":change":
                autoMode = false;
                skipMode = false;
                break;
            default:
                break;
        }
    }

    private void openDcpcNameEditor() {
        if (dcpcNameDialogOpen) return;
        String[] names = dc4DcpcNameValues();
        if (names == null || names.length != 2) return;
        autoMode = skipMode = false;
        dcpcNameDialogOpen = true;
        runOnUiThread(() -> showDcpcNameEditor(names[0], names[1]));
    }

    private void showDcpcNameEditor(String current, String defaultName) {
        if (!resumed || inLibrary) {
            dcpcNameDialogOpen = false;
            return;
        }
        AlertDialog.Builder builder = new AlertDialog.Builder(this, R.style.ArisaDialog);
        EditText name = new EditText(builder.getContext());
        name.setId(View.generateViewId());
        name.setInputType(android.text.InputType.TYPE_CLASS_TEXT | android.text.InputType.TYPE_TEXT_VARIATION_PERSON_NAME);
        name.setSingleLine();
        name.setImeOptions(android.view.inputmethod.EditorInfo.IME_ACTION_DONE
                | android.view.inputmethod.EditorInfo.IME_FLAG_NO_FULLSCREEN
                | android.view.inputmethod.EditorInfo.IME_FLAG_NO_EXTRACT_UI);
        name.setMinHeight(dp(48));
        name.setText(current.equals(defaultName) ? DCPC_LATIN_NAME : current);
        TextView label = text(tr("First name (up to 10 characters)", "Nama depan (maks. 10 karakter)",
                "名前（10文字まで）"), 14, ArisaUi.TEXT);
        label.setLabelFor(name.getId());
        LinearLayout form = ArisaUi.column(this);
        form.setPadding(dp(24), dp(8), dp(24), dp(8));
        form.addView(label);
        form.addView(name, new LinearLayout.LayoutParams(-1, -2));
        Button reset = dcpcNamePreset(builder.getContext(), name, tr("Default", "Bawaan", "初期値"), defaultName);
        Button latin = dcpcNamePreset(builder.getContext(), name, DCPC_LATIN_NAME, DCPC_LATIN_NAME);
        latin.setAllCaps(false);
        LinearLayout presets = new LinearLayout(builder.getContext());
        presets.addView(reset, new LinearLayout.LayoutParams(-2, -2));
        LinearLayout.LayoutParams latinLayout = new LinearLayout.LayoutParams(-2, -2);
        latinLayout.setMarginStart(dp(4));
        presets.addView(latin, latinLayout);
        form.addView(presets, new LinearLayout.LayoutParams(-1, -2));
        ScrollView scroll = new ScrollView(this);
        scroll.setFillViewport(true);
        scroll.addView(form);

        AlertDialog entry = builder.setTitle(tr("Protagonist name", "Nama protagonis", "主人公の名前"))
                .setView(scroll)
                .setPositiveButton(tr("Save", "Simpan", "保存"), null)
                .setNegativeButton(tr("Cancel", "Batal", "キャンセル"), null)
                .create();
        entry.setCanceledOnTouchOutside(false);
        entry.setOnDismissListener(d -> {
            dcpcNameDialog = null;
            if (settingsDialog == entry) settingsDialog = null;
            dcpcNameDialogOpen = false;
            applyFullscreen();
        });
        entry.setOnShowListener(d -> {
            Button save = entry.getButton(AlertDialog.BUTTON_POSITIVE);
            Button cancel = entry.getButton(AlertDialog.BUTTON_NEGATIVE);
            save.setMinHeight(dp(48));
            cancel.setMinHeight(dp(48));
            save.setOnClickListener(v -> submitDcpcName(entry, name, save, cancel, reset, latin));
            name.setOnEditorActionListener((v, action, event) -> {
                if (action != android.view.inputmethod.EditorInfo.IME_ACTION_DONE) return false;
                if (save.isEnabled()) save.performClick();
                return true;
            });
            entry.setOnKeyListener((dialog, keyCode, event) -> {
                if (keyCode != KeyEvent.KEYCODE_ESCAPE) return false;
                if (event.getAction() == KeyEvent.ACTION_UP && cancel.isEnabled()) entry.cancel();
                return true;
            });
            name.requestFocus();
            name.selectAll();
        });
        dcpcNameDialog = settingsDialog = entry;
        entry.getWindow().setSoftInputMode(WindowManager.LayoutParams.SOFT_INPUT_ADJUST_RESIZE
                | WindowManager.LayoutParams.SOFT_INPUT_STATE_ALWAYS_HIDDEN);
        entry.show();
    }

    private Button dcpcNamePreset(Context context, EditText name, String label, String value) {
        Button button = new Button(context, null, android.R.attr.buttonBarButtonStyle);
        button.setText(label);
        button.setMinHeight(dp(48));
        button.setOnClickListener(v -> {
            name.setError(null);
            name.setText(value);
            name.requestFocus();
            name.selectAll();
        });
        return button;
    }

    private void submitDcpcName(AlertDialog entry, EditText name, Button... buttons) {
        String value = name.getText().toString().trim();
        if (value.replace('\u3000', ' ').trim().isEmpty()) {
            name.setError(tr("Enter a first name", "Masukkan nama depan", "名前を入力してください"));
            name.requestFocus();
            return;
        }
        if (value.codePointCount(0, value.length()) > 10) {
            name.setError(tr("Use 10 characters or fewer", "Gunakan maksimal 10 karakter", "10文字以内で入力してください"));
            name.requestFocus();
            return;
        }
        if (!SJIS.newEncoder().canEncode(value) || value.indexOf('$') >= 0 || value.indexOf('&') >= 0 || value.indexOf('#') >= 0) {
            name.setError(tr("Use characters supported by the game", "Gunakan karakter yang didukung game", "ゲームで使える文字を入力してください"));
            name.requestFocus();
            return;
        }
        byte[] encoded = value.getBytes(SJIS);

        entry.setCancelable(false);
        name.setEnabled(false);
        for (Button button : buttons) button.setEnabled(false);
        menuCommands.add(() -> {
            boolean saved = dc4SetDcpcName(encoded);
            runOnUiThread(() -> {
                if (!entry.isShowing()) return;
                if (saved) {
                    entry.dismiss();
                    return;
                }
                entry.setCancelable(true);
                name.setEnabled(true);
                for (Button button : buttons) button.setEnabled(true);
                name.setError(tr("Could not save the name. Try again.", "Nama gagal disimpan. Coba lagi.", "名前を保存できませんでした。再度お試しください。"));
                name.requestFocus();
            });
        });
    }

    private void pollPersonalName() {
        if (!dc4NamePending()) { namePromptShown = false; return; }
        autoMode = skipMode = false;
        if (namePromptShown || nameDialogOpen) return;
        String[] values = dc4NameValues();
        if (values == null || values.length != 2) return;
        namePromptShown = true; nameDialogOpen = true;
        runOnUiThread(() -> showPersonalName(values));
    }

    private void showPersonalName(String[] values) {
        if (!resumed || inLibrary) { nameDialogOpen = false; return; }
        LinearLayout body = ArisaUi.column(this);
        body.setPadding(dp(20), dp(8), dp(20), dp(8));
        body.addView(text(tr("Enter a first name, then a family name. Default restores Takamura Atsuya.",
                "Isi nama depan, lalu nama belakang. Default mengembalikan Takamura Atsuya.",
                "名前、姓の順に入力してください。DefaultでTakamura Atsuyaに戻せます。"), 14, ArisaUi.TEXT));
        String firstLabel = tr("First name", "Nama depan", "名前");
        String familyLabel = tr("Family name", "Nama belakang", "姓");
        EditText first = ArisaUi.input(this, firstLabel), family = ArisaUi.input(this, familyLabel);
        first.setId(View.generateViewId()); family.setId(View.generateViewId());
        for (EditText field : new EditText[]{first, family}) {
            field.setSingleLine(true);
            field.setInputType(android.text.InputType.TYPE_CLASS_TEXT | android.text.InputType.TYPE_TEXT_VARIATION_PERSON_NAME);
            field.setFilters(new android.text.InputFilter[]{new android.text.InputFilter.LengthFilter(19)});
        }
        first.setText(values[1]); family.setText(values[0]);
        first.setImeOptions(android.view.inputmethod.EditorInfo.IME_ACTION_NEXT);
        first.setNextFocusForwardId(family.getId());
        family.setImeOptions(android.view.inputmethod.EditorInfo.IME_ACTION_DONE);
        for (int i = 0; i < 2; ++i) {
            TextView label = text(i == 0 ? firstLabel : familyLabel, 14, ArisaUi.TEXT);
            label.setLabelFor(i == 0 ? first.getId() : family.getId());
            label.setPadding(0, dp(12), 0, dp(4)); body.addView(label);
            body.addView(i == 0 ? first : family, new LinearLayout.LayoutParams(-1, -2));
        }
        ScrollView scroll = new ScrollView(this); scroll.setFillViewport(true); scroll.addView(body);
        AlertDialog entry = dialog().setTitle(tr("Enter Personal Information", "Masukkan nama karakter", "主人公の名前"))
                .setView(scroll)
                .setPositiveButton(tr("Confirm", "Konfirmasi", "確認"), null)
                .setNeutralButton("Default", null)
                .setNegativeButton(tr("Back", "Kembali", "戻る"), null).create();
        entry.setOnDismissListener(d -> { nameDialogOpen = false; applyFullscreen(); });
        entry.setOnShowListener(d -> {
            entry.getButton(AlertDialog.BUTTON_NEUTRAL).setOnClickListener(v -> {
                first.setText("Atsuya"); family.setText("Takamura"); first.requestFocus(); first.selectAll();
            });
            entry.getButton(AlertDialog.BUTTON_POSITIVE).setOnClickListener(v -> {
                EditText[] fields = {first, family};
                byte[][] encoded = new byte[2][];
                for (int i = 0; i < fields.length; ++i) {
                    String value = fields[i].getText().toString().trim();
                    String error = null;
                    if (value.isEmpty()) error = tr("Enter a name", "Nama wajib diisi", "名前を入力してください");
                    else if (!SJIS.newEncoder().canEncode(value) || value.indexOf('$') >= 0 || value.indexOf('&') >= 0 || value.indexOf('#') >= 0)
                        error = tr("Use letters supported by the game, without $, & or #", "Gunakan huruf yang didukung game, tanpa $, & atau #", "ゲーム対応の文字を使ってください。$, &, # は使えません");
                    else if ((encoded[i] = value.getBytes(SJIS)).length > 19)
                        error = tr("Name is too long (19 bytes maximum)", "Nama terlalu panjang (maksimal 19 byte)", "名前が長すぎます（最大19バイト）");
                    if (error != null) { fields[i].setError(error); fields[i].requestFocus(); return; }
                }
                menuCommands.add(() -> {
                    if (!dc4SetName(encoded[1], encoded[0], true)) notifyUser(tr("Could not apply name", "Nama belum bisa diterapkan", "名前を設定できません"));
                });
                entry.dismiss();
            });
            first.setOnEditorActionListener((v, action, event) -> {
                if (action != android.view.inputmethod.EditorInfo.IME_ACTION_NEXT) return false;
                family.requestFocus(); family.selectAll(); return true;
            });
            family.setOnEditorActionListener((v, action, event) -> {
                if (action != android.view.inputmethod.EditorInfo.IME_ACTION_DONE) return false;
                entry.getButton(AlertDialog.BUTTON_POSITIVE).performClick(); return true;
            });
            first.requestFocus(); first.selectAll();
            first.post(() -> {
                android.view.inputmethod.InputMethodManager keyboard = (android.view.inputmethod.InputMethodManager) getSystemService(INPUT_METHOD_SERVICE);
                if (keyboard != null) keyboard.showSoftInput(first, android.view.inputmethod.InputMethodManager.SHOW_IMPLICIT);
            });
        });
        settingsDialog = entry;
        entry.show();
        entry.getWindow().setSoftInputMode(WindowManager.LayoutParams.SOFT_INPUT_ADJUST_RESIZE | WindowManager.LayoutParams.SOFT_INPUT_STATE_ALWAYS_VISIBLE);
    }

    private void openBacklog() {
        autoMode = skipMode = false;
        if (isDcpc()) {
            dc4BrowseDialogue(-1);
            return;
        }
        backlogOpen = true;
        dc4LogOpen();
    }

    private void closeMenus() {
        slotMenuOpen = false;
        slotsFromSidebar = false;
        backlogOpen = false;
    }

    private void returnFromSlots() {
        final boolean restoreSidebar = slotsFromSidebar;
        closeMenus();
        if (restoreSidebar) dc4SetSidebarVisible(true);
    }

    private void backlogTouch(Touch touch) {
        final String out = dc4LogTouch(touch.action, touch.x, touch.y);
        if (out == null || out.isEmpty()) return;
        if (out.equals("close") || out.equals("jump")) closeMenus();
        else if (!out.equals("check") && !out.equals("voice")) notifyUser(out);
    }

    private void slotTouch(Touch touch) {
        final String action = dc4SlotsTouch(touch.action, touch.x, touch.y);
        if (action == null || action.isEmpty()) return;
        if (action.startsWith("slot:")) {
            final int slot = Integer.parseInt(action.substring(5));
            if (slot < 0 || slot >= SLOT_COUNT) return;
            persistState(slotMenuLoading, slot, dc4SelectedSaveIcon());
        } else if (action.equals("load") || action.equals("save")) {
            slotMenuLoading = action.equals("load");
        } else if (action.equals("close")) { returnFromSlots(); notifyUser(dc4OpenMenu("resume")); }
        else if (action.equals("config")) { closeMenus(); notifyUser(dc4OpenMenu("config")); }
        else if (action.equals("title")) menuCommands.add(() -> { closeMenus(); notifyUser(dc4OpenMenu("title")); });
        else if (action.equals("quit")) handleOriginalAction("quit-confirmed");
        else if (action.equals("quick")) persistState(true, -1);
        else if (action.equals("quicksave")) persistState(false, -1, dc4SelectedSaveIcon());
        else if (action.equals("latest") && pickerLatestFile != null) persistState(true, -2);
        else if (action.equals("automatic")) persistState(true, -3);
    }

    private void openSlots(boolean loading) {
        if (!dc4SaveLoadAllowed()) return;
        final long started = android.os.SystemClock.elapsedRealtime();
        slotsFromSidebar = isDcpc() && dc4SidebarVisible();
        dc4CloseSidebarImmediately();
        autoMode = false;
        skipMode = false;
        backlogOpen = false;
        slotMenuLoading = loading;
        refreshSlots();
        final long prepared = android.os.SystemClock.elapsedRealtime();
        File quick = pickerSaveFiles[0];
        notifyUser(dc4SlotsOpen(loading, pickerLatestFile != null,
                quick != null && quick.isFile()));
        slotMenuOpen = true;
        Log.i(TAG, "Save/Load menu: prepare=" + (prepared-started) + "ms open="
                + (android.os.SystemClock.elapsedRealtime()-prepared) + "ms");
    }

    // ------------------------------------------------------------ save / load

    private GameProfile currentProfile() {
        return selected == null ? GameProfileRegistry.getProfileById(null) : selected.profile();
    }

    private boolean hasNativeSidebar() {
        String id = currentProfile().getId();
        return DcPlusCommunicationProfile.isFamily(id) || "dc2pc".equals(id) || "dc2sc".equals(id) || "dc2dm".equals(id)
                || "dc2ty".equals(id) || "dc2fl".equals(id)
                || DalSegnoProfile.isFamily(id) || Dc3Profile.isFamily(id);
    }

    private File resolveSlotSaveFile(File dir, int slotIndex) {
        if (dir == null) return null;
        return currentProfile().resolveSlotSaveFile(dir, slotIndex);
    }

    private File resolveQuickSaveFile(File dir) {
        if (dir == null) return null;
        return currentProfile().resolveQuickSaveFile(dir);
    }

    private static File findThumbnailImage(File saveFile) {
        if (saveFile == null || !saveFile.isFile()) return null;
        String path = saveFile.getAbsolutePath();
        int dot = path.lastIndexOf('.');
        String baseWithoutExt = dot > 0 ? path.substring(0, dot) : path;

        for (String ext : new String[]{".png", ".PNG", ".preview.bmp", ".bmp", ".BMP", ".jpg", ".JPG", ".jpeg", ".JPEG"}) {
            File f1 = new File(path + ext);
            if (f1.isFile() && f1.length() > 0) return f1;
            File f2 = new File(baseWithoutExt + ext);
            if (f2.isFile() && f2.length() > 0) return f2;
        }
        return null;
    }

    private Bitmap resolveSlotThumbnail(File saveFile) {
        if (saveFile == null || !saveFile.isFile()) return null;
        File targetImg = findThumbnailImage(saveFile);
        if (targetImg == null) return null;

        try {
            BitmapFactory.Options options = new BitmapFactory.Options();
            options.inJustDecodeBounds = true;
            BitmapFactory.decodeFile(targetImg.getAbsolutePath(), options);
            options.inSampleSize = 1;
            while (options.outWidth / (options.inSampleSize * 2) >= 128
                    && options.outHeight / (options.inSampleSize * 2) >= 72)
                options.inSampleSize *= 2;
            options.inJustDecodeBounds = false;
            options.inPreferredConfig = Bitmap.Config.ARGB_8888;
            Bitmap orig = BitmapFactory.decodeFile(targetImg.getAbsolutePath(), options);
            if (orig == null) return null;

            Bitmap argb = orig;
            if (orig.getConfig() != Bitmap.Config.ARGB_8888) {
                argb = orig.copy(Bitmap.Config.ARGB_8888, false);
                orig.recycle();
            }
            if (argb == null) return null;

            if (argb.getWidth() != 128 || argb.getHeight() != 72) {
                Bitmap scaled = Bitmap.createScaledBitmap(argb, 128, 72, true);
                argb.recycle();
                return scaled;
            }
            return argb;
        } catch (Throwable ignored) {}
        return null;
    }

    private final Map<String, String> scriptTitles = new HashMap<>();
    private final Map<String, String> jpToIdTitles = new HashMap<>();
    private String currentTitleGamePath = null;
    private boolean remoteBasePending;

    private void loadScenarioTitles(GameLibrary.Entry game, String script) {
        if (game == null || game.path == null) return;
        String lang = game.language == null ? "jp" : game.language;
        String overlay = game.overlay();
        String encoding = game.encoding();
        String cacheKey = game.path + "|" + lang + "|" + overlay + "|" + encoding;
        if (cacheKey.equals(currentTitleGamePath)) {
            if (remoteBasePending) fillMissingRemoteTitle(game, script);
            return;
        }
        currentTitleGamePath = cacheKey;
        remoteBasePending = false;
        scriptTitles.clear();
        jpToIdTitles.clear();
        String profileId = game.profile().getId();
        if ("dcas".equals(profileId)) {
            loadBundledScenarioTitles(profileId);
            return;
        }
        if (usesBundledOriginalTitles(profileId)) {
            loadLocalizedScenarioTitles(game, lang, overlay, encoding, script);
            return;
        }
        if (game.remote && !overlay.isEmpty()) {
            scriptTitles.putAll(extractMesScenarioTitles(new File(overlay), encoding));
            remoteBasePending = true;
            fillMissingRemoteTitle(game, script);
            return;
        }
        loadBundledScenarioTitles(profileId);

        File base = new File(game.path);
        File parent = base.getParentFile();
        File overlayDir = overlay.isEmpty() ? null : new File(overlay);

        // Read base AdvData/MES/sce_*.mes so unpatched JP/EN builds use their own
        // authentic scenario titles rather than a different language's bundled table.
        String baseEncoding = overlayDir == null ? encoding : "windows-31j";
        Map<String, String> baseMesTitles = extractMesScenarioTitles(base, baseEncoding);
        if (!baseMesTitles.isEmpty()) scriptTitles.putAll(baseMesTitles);

        if (overlayDir != null || !"jp".equalsIgnoreCase(lang)) {
            boolean appliedOverlay = loadOverlayScenarioTitles(base, parent, overlayDir, lang, encoding,
                    "dc4ph".equals(profileId) ? baseMesTitles : null);
            // If Dal Segno runs in English with an overlay that lacks sce_*.mes/INI/EXE
            // titles on top of Japanese AdvData, keep bundled English titles as fallback.
            if (!appliedOverlay && "en".equalsIgnoreCase(lang) && DalSegnoProfile.isBaseEdition(profileId)) {
                loadBundledScenarioTitles(profileId);
            }
        }

        if (game.remote || !scriptTitles.isEmpty()) return;

        // 2. Scan for game executable (*.exe)
        List<File> exeCandidates = collectExeCandidates(base, parent);
        for (File exe : exeCandidates) {
            if (extractTitlesFromExe(exe)) break;
        }
    }

    private static boolean usesBundledOriginalTitles(String profileId) {
        return "dc2dm".equals(profileId) || Dc3Profile.isFamily(profileId);
    }

    private void loadLocalizedScenarioTitles(GameLibrary.Entry game, String lang, String overlay,
                                             String encoding, String script) {
        loadBundledScenarioTitles(game.profile().getId());
        File base = new File(game.path);
        File overlayDir = overlay.isEmpty() ? null : new File(overlay);
        if (!game.remote) {
            // Installed patches can replace the base MES as well as the executable.
            extractMesScenarioTitles(base, "windows-31j").forEach(scriptTitles::putIfAbsent);
            if (!"jp".equalsIgnoreCase(lang)) {
                loadLocalizedTitleFiles(base, overlayDir, lang);
            }
        }
        Map<String, String> activeMes = extractMesScenarioTitles(overlayDir, encoding);
        if ("jp".equalsIgnoreCase(lang)) scriptTitles.putAll(activeMes);
        else jpToIdTitles.putAll(activeMes);
        if (game.remote) {
            remoteBasePending = true;
            fillMissingRemoteTitle(game, script);
        }
    }

    private void loadLocalizedTitleFiles(File base, File overlayDir, String lang) {
        for (File ini : org.dc4engine.profile.ScenarioTitles.collectIniCandidates(
                base, base.getParentFile(), overlayDir, lang)) {
            org.dc4engine.profile.ScenarioTitles.parseScenarioIni(ini, lang, jpToIdTitles);
            if (!jpToIdTitles.isEmpty()) break;
        }
        if (overlayDir == null) return;
        File[] exes = overlayDir.listFiles((dir, name) -> name.toLowerCase(Locale.ROOT).endsWith(".exe"));
        if (exes == null) return;
        for (File exe : exes) {
            try {
                Map<String, String> titles = org.dc4engine.profile.ScenarioTitles.readExe(exe);
                for (Map.Entry<String, String> title : titles.entrySet()) {
                    if (!jpToIdTitles.containsKey(scriptTitles.get(title.getKey())))
                        jpToIdTitles.putIfAbsent(title.getKey(), title.getValue());
                }
                if (!titles.isEmpty()) break;
            } catch (IOException ignored) {}
        }
    }

    // Avoid a second set of PC reads when the patch covers all displayed slots.
    private void fillMissingRemoteTitle(GameLibrary.Entry game, String script) {
        String key = script.toLowerCase(Locale.ROOT);
        if (scriptTitles.containsKey(key) || jpToIdTitles.containsKey(key)) return;
        remoteBasePending = false;
        Map<String, String> patch = new HashMap<>(scriptTitles);
        loadBundledScenarioTitles(game.profile().getId());
        Map<String, String> base = extractMesScenarioTitles(new File(game.path), "windows-31j");
        if (usesBundledOriginalTitles(game.profile().getId())) base.forEach(scriptTitles::putIfAbsent);
        else scriptTitles.putAll(base);
        scriptTitles.putAll(patch);
    }

    private void loadBundledScenarioTitles(String profileId) {
        String titleTable = DalSegnoProfile.isBaseEdition(profileId) ? DalSegnoProfile.ID : profileId;
        try (BufferedReader reader = new BufferedReader(new InputStreamReader(
                getAssets().open("scenario-titles/" + titleTable + ".tsv"), StandardCharsets.UTF_8))) {
            String line;
            while ((line = reader.readLine()) != null) {
                int tab = line.indexOf('\t');
                if (tab > 0) scriptTitles.put(line.substring(0, tab), line.substring(tab + 1));
            }
        } catch (IOException ignored) {}
    }

    private boolean loadOverlayScenarioTitles(File base, File parent, File overlayDir, String lang, String encoding,
                                               Map<String, String> activeBaseTitles) {
        Map<String, String> overlayMes = extractMesScenarioTitles(overlayDir, encoding);
        scriptTitles.putAll(overlayMes);
        boolean applied = !overlayMes.isEmpty();
        if ("jp".equalsIgnoreCase(lang) || !base.isDirectory()) return applied;
        List<File> iniCandidates = org.dc4engine.profile.ScenarioTitles.collectIniCandidates(base, parent, overlayDir, lang);
        for (File iniFile : iniCandidates) {
            if (!iniFile.isFile()) continue;
            org.dc4engine.profile.ScenarioTitles.parseScenarioIni(iniFile, lang, jpToIdTitles);
            if (!jpToIdTitles.isEmpty()) {
                applied = true;
                break;
            }
        }
        if (overlayDir != null && jpToIdTitles.isEmpty()) {
            applied |= loadOverlayExecutableTitles(overlayDir);
        }
        // Plus Harmony's active MES captions override optional INI/EXE title tables.
        if (activeBaseTitles != null) {
            Map<String, String> active = overlayDir == null ? activeBaseTitles : overlayMes;
            scriptTitles.putAll(active);
            jpToIdTitles.putAll(active);
        }
        return applied;
    }

    private boolean loadOverlayExecutableTitles(File overlayDir) {
        File[] exes = overlayDir.listFiles((dir, name) -> name.toLowerCase(Locale.ROOT).endsWith(".exe"));
        if (exes == null) return false;
        for (File exe : exes) {
            if (extractTitlesFromExe(exe)) return true;
        }
        return false;
    }

    private Map<String, String> extractMesScenarioTitles(File dataDir, String encoding) {
        Map<String, String> out = new HashMap<>();
        if (dataDir == null) return out;
        try {
            byte[][] pairs = dc4ExtractOverlayScenarioTitles(dataDir.getAbsolutePath());
            if (pairs == null || pairs.length < 2) return out;
            java.nio.charset.Charset charset;
            try { charset = java.nio.charset.Charset.forName(encoding == null || encoding.isEmpty() ? "windows-31j" : encoding); }
            catch (Exception ignored) { charset = java.nio.charset.Charset.forName("windows-31j"); }
            for (int i = 0; i + 1 < pairs.length; i += 2) {
                if (pairs[i] == null || pairs[i + 1] == null) continue;
                String key = new String(pairs[i], StandardCharsets.US_ASCII);
                String title = org.dc4engine.profile.ScenarioTitles.cleanDecodedCaption(
                        new String(pairs[i + 1], charset));
                if (!key.isEmpty() && !title.isEmpty()) out.put(key, title);
            }
        } catch (UnsatisfiedLinkError | RuntimeException ignored) {}
        return out;
    }

    private static List<File> collectExeCandidates(File base, File parent) {
        List<File> exeCandidates = new ArrayList<>();
        String[] knownExes = new String[]{"DC2DM.EXE", "dc2dm.exe", "DC4.EXE", "dc4.exe", "DC4PHDL.exe", "dc4phdl.exe", "DC4Launcher.exe", "DC4PHLauncher.exe"};
        for (String kn : knownExes) {
            if (parent != null) {
                File pe = new File(parent, kn);
                if (pe.isFile() && !exeCandidates.contains(pe)) exeCandidates.add(pe);
            }
            File be = new File(base, kn);
            if (be.isFile() && !exeCandidates.contains(be)) exeCandidates.add(be);
        }
        if (parent != null) {
            File[] list = parent.listFiles((dir, name) -> name.toLowerCase(Locale.ROOT).endsWith(".exe"));
            if (list != null) for (File f : list) if (!exeCandidates.contains(f)) exeCandidates.add(f);
        }
        File[] listBase = base.listFiles((dir, name) -> name.toLowerCase(Locale.ROOT).endsWith(".exe"));
        if (listBase != null) for (File f : listBase) if (!exeCandidates.contains(f)) exeCandidates.add(f);
        return exeCandidates;
    }

    private boolean extractTitlesFromExe(File exe) {
        try {
            java.util.Map<String,String> titles = org.dc4engine.profile.ScenarioTitles.readExe(exe);
            scriptTitles.putAll(titles);
            return !titles.isEmpty();
        } catch (IOException error) { return false; }
    }

    private String resolveSlotExcerpt(File saveFile, int slotNum) {
        String script = SaveMetadata.script(saveFile, "dc2pc".equals(currentProfile().getId()));
        if (script.isEmpty()) return "";
        loadScenarioTitles(selected, script);
        return currentProfile().resolveScenarioTitle(script,
                selected != null ? selected.language : "jp", scriptTitles, jpToIdTitles);
    }

    private void persistState(boolean load, int slot) {
        persistState(load,slot,-1);
    }

    private void persistState(boolean load, int slot, int characterIcon) {
        if (!dc4SaveLoadAllowed()) return;
        if (slot < -3 || slot >= SLOT_COUNT || (slot <= -2 && !load)) return;
        autoMode = false;
        skipMode = false;
        final File dir = activeSaveDir;
        if (dir == null) return;
        final File file = load ? (slot == -3 ? currentProfile().resolveAutoSaveFile(dir) : slot == -2 ? pickerLatestFile : slot == -1 ? resolveQuickSaveFile(dir) : resolveSlotSaveFile(dir, slot))
                : currentProfile().saveTarget(dir, slot);
        final String what = slot == -3 ? tr("Auto load", "Muat otomatis", "オートロード") : slot == -2 ? tr("Latest load", "Muat terbaru", "最新ロード") : slot == -1 ? (load ? tr("Quick load", "Muat cepat", "クイックロード") : tr("Quick save", "Simpan cepat", "クイックセーブ"))
                : (load ? tr("Load", "Muat", "ロード") : tr("Save", "Simpan", "セーブ")) + " · " + (slot + 1);
        if (load) {
            if (file == null || !file.isFile()) { notifyUser(what + tr(": empty slot", ": slot kosong", "：空きスロット")); return; }
            final String error = dc4LoadSlot(file.getAbsolutePath(), slot == -1);
            if (!error.isEmpty()) { notifyUser(error); return; }
            dc4LogClear();
            lastLineSerial = -1;
            closeMenus();
            notifyUser(what + tr(" restored", " dipulihkan", "を読み込みました"));
        } else {
            final String error = dc4SaveWithIcon(file.getAbsolutePath(), characterIcon);
            if (!error.isEmpty()) { notifyUser(error); return; }
            try (FileOutputStream out = new FileOutputStream(file.getAbsolutePath() + ".icon")) {
                final int iconCount = isDcpc() ? 18 : 16;
                final int icon = characterIcon >= 0 && characterIcon < iconCount ? characterIcon : -1;
                out.write(Integer.toString(icon).getBytes(StandardCharsets.UTF_8));
            } catch (IOException errorWritingIcon) { Log.w(TAG,"save icon unavailable",errorWritingIcon); }
            writePreview(file);
            if (slotMenuOpen) {
                updateWrittenSlot(dir, slot, file);
                File quick = pickerSaveFiles[0];
                notifyUser(dc4SlotsOpen(false, pickerLatestFile != null,
                        quick != null && quick.isFile()));
            } else closeMenus();
            notifyUser(what + tr(" written", " tersimpan", "を保存しました"));
        }
    }

    /** Optional 128x72 thumbnail and scenario-title sidecars for the picker. */
    private void writePreview(File save) {
        try {
            Bitmap preview = Bitmap.createBitmap(W, H, Bitmap.Config.ARGB_8888);
            final Bitmap thumb;
            try {
                dc4RenderPreview(preview);
                thumb = Bitmap.createScaledBitmap(preview, 128, 72, true);
            } finally { preview.recycle(); }
            String previewPath = save.getAbsolutePath();
            if (previewPath.toLowerCase(Locale.ROOT).endsWith(".dat"))
                previewPath = previewPath.substring(0, previewPath.length()-4);
            try (FileOutputStream out = new FileOutputStream(previewPath + ".png")) {
                thumb.compress(Bitmap.CompressFormat.PNG, 90, out);
            } finally { thumb.recycle(); }
            final String excerpt = resolveSlotExcerpt(save, 0);
            try (FileOutputStream out = new FileOutputStream(save.getAbsolutePath() + ".txt")) {
                out.write(excerpt.getBytes(StandardCharsets.UTF_8));
            }
        } catch (RuntimeException | IOException error) {
            Log.w(TAG, "save preview unavailable", error);
        }
    }

    private void refreshSlots() {
        if (dateFormat == null) dateFormat = new SimpleDateFormat("yyyy MM/dd HH:mm:ss", Locale.US);
        final File dir = activeSaveDir;
        pickerSaveDir = dir;
        pickerSaveFiles = currentProfile().resolveSaveFiles(dir, SLOT_COUNT);
        pickerLatestCopy = currentProfile().resolveLatestSaveCopy(dir);
        updateLatestSlot();
        for (int i = 0; i < SLOT_COUNT; ++i) publishSlotInfo(i,pickerSaveFiles[i + 1]);
        publishSlotInfo(-1,pickerSaveFiles[0]);
        publishSlotInfo(-2,pickerLatestFile);
        publishSlotInfo(-3,currentProfile().resolveAutoSaveFile(dir));
    }

    private void updateLatestSlot() {
        if (isDcpc() && pickerLatestCopy != null && pickerLatestCopy.isFile()) {
            pickerLatestFile = pickerLatestCopy;
            return;
        }
        pickerLatestFile = null;
        boolean minutePrecision = "dc2ty".equals(currentProfile().getId()) || "dc2fl".equals(currentProfile().getId())
                || "dc2sc".equals(currentProfile().getId());
        for (int i = 0; i < SLOT_COUNT; ++i) {
            final File file = pickerSaveFiles[i + 1];
            final boolean occupied = file != null && file.isFile();
            if (occupied) {
                if (SaveMetadata.isNewer(file, pickerLatestFile, minutePrecision)) pickerLatestFile = file;
            }
        }
        if (pickerLatestCopy != null && pickerLatestCopy.isFile()
                && SaveMetadata.isNewer(pickerLatestCopy, pickerLatestFile, minutePrecision)) pickerLatestFile = pickerLatestCopy;
    }

    private void updateWrittenSlot(File dir, int slot, File file) {
        if (pickerSaveFiles == null || !dir.equals(pickerSaveDir)) {
            refreshSlots();
            return;
        }
        pickerSaveFiles[slot + 1] = file;
        publishSlotInfo(slot,file);
        pickerLatestCopy = currentProfile().resolveLatestSaveCopy(dir);
        updateLatestSlot();
        publishSlotInfo(-2,pickerLatestFile);
    }

    private void publishSlotInfo(int index, File file) {
        final boolean occupied=file!=null && file.isFile();
        String timestamp="",excerpt=""; Bitmap thumbnail=null; int icon=-1;
        if(occupied) {
            timestamp=dateFormat.format(new Date(SaveMetadata.timestamp(file)));
            excerpt=resolveSlotExcerpt(file,index+1);
            thumbnail=resolveSlotThumbnail(file);
            if (("dc2pc".equals(currentProfile().getId()) || "dc2ty".equals(currentProfile().getId())
                    || "dc2fl".equals(currentProfile().getId()) || "dc2sc".equals(currentProfile().getId()))
                    && file.getName().toLowerCase(Locale.ROOT).endsWith(".dat")) {
                icon = SaveMetadata.characterIcon(file);
            }
            if (icon < 0) {
                try { icon=Integer.parseInt(readSmallFile(file.getAbsolutePath()+".icon").trim()); }
                catch(NumberFormatException ignored) {}
            }
        }
        final String dcpcPath = occupied && isDcpc()
                ? file.getAbsolutePath() : null;
        dc4SlotInfo(index, occupied, timestamp, excerpt, thumbnail, icon, dcpcPath);
        if(thumbnail!=null)thumbnail.recycle();
    }

    private static String readSmallFile(String path) {
        try (InputStream in = new FileInputStream(path)) {
            final byte[] data = new byte[512];
            final int n = in.read(data);
            return n <= 0 ? "" : new String(data, 0, n, StandardCharsets.UTF_8);
        } catch (IOException error) {
            return "";
        }
    }

    // -------------------------------------------------------- backlog + modes

    private boolean quitAfterMenuVoice;

    private void pollStatus() {
        if (quitAfterMenuVoice) {
            if ("quit".equals(dc4OpenMenu("quit-poll"))) {
                handleOriginalAction("quit");
            }
            return;
        }
        String playback = dc4PlaybackSettings();
        if (playback != null) {
            String[] settings = playback.split(";", 6);
            if (settings.length >= 5) {
                try { autoDelayMs = Math.max(0, Math.min(30000, Integer.parseInt(settings[0]))); } catch (NumberFormatException ignored) { }
                waitVoice = "1".equals(settings[1]); stopAutoChoice = "1".equals(settings[2]);
                stopSkipChoice = "1".equals(settings[3]); skipAllowed = "1".equals(settings[4]);
                skipFast = settings.length >= 6 && "1".equals(settings[5]);
            }
        }
        final String status = dc4Status();
        if (status == null || status.isEmpty()) return;
        final String[] parts = status.split(";", 10);
        if (parts.length < 7) return;
        if (parts.length > 9 && "1".equals(parts[9])) {
            handleOriginalAction("quit");
            return;
        }
        try {
            stLine = Integer.parseInt(parts[0]);
        } catch (NumberFormatException error) {
            return;
        }
        stChoice = "1".equals(parts[1]);
        stVoice = "1".equals(parts[2]);
        stAnim = "1".equals(parts[3]);
        stRevealed = "1".equals(parts[4]);
        stVisible = "1".equals(parts[5]);
        stEnded = "1".equals(parts[6]);
        stReviewing = parts.length > 7 && "1".equals(parts[7]);
        stSidebar = parts.length > 8 && "1".equals(parts[8]);
        if (stLine != lastLineSerial) {
            lastLineSerial = stLine;
            wasRevealed = false;
        }
        if (stRevealed && !wasRevealed) revealedAt = SystemClock.uptimeMillis();
        wasRevealed = stRevealed;
    }

    /** Auto/skip drivers, mirroring the desktop shell's timings. */
    private void driveModes(long now) {
        if (!autoMode && !skipMode) return;
        if (stReviewing || stSidebar) { autoMode = skipMode = false; return; }
        if (backlogOpen || slotMenuOpen || dc4MenuActive() || dc4ConfirmActive()) return;
        if (stEnded) {
            if (!wasEnded) {
                autoMode = false;
                skipMode = false;
                notifyUser(tr("End of scenario", "Akhir skenario", "シナリオ終了"));
            }
            wasEnded = true;
            return;
        }
        wasEnded = false;
        if (stChoice) {
            if (!choiceNotified) {
                if (stopAutoChoice) autoMode = false;
                if (stopSkipChoice) skipMode = false;
                notifyUser(tr("Choose an option", "Pilih opsi", "選択肢を選んでください"));
                choiceNotified = true;
            }
            return;
        }
        choiceNotified = false;
        if (skipMode && !skipAllowed) {
            skipMode = false;
            notifyUser(tr("Unread line (Skip: Read only)", "Baris belum dibaca (Skip: Terbaca)", "未読のためスキップ停止"));
        }
        if (skipMode) {
            final long skipIntervalMs = skipFast ? 30L : 100L;
            if (now - lastSkipTick >= skipIntervalMs) {
                lastSkipTick = now;
                if (!dc4SkipAdvance()) {
                    autoMode = false;
                    skipMode = false;
                    notifyUser("Scene stopped (see logcat dc4)");
                }
            }
        } else if (autoMode && stRevealed && (!waitVoice || !stVoice) && !stAnim
                && now - revealedAt >= autoDelayMs) {
            if (!dc4Advance()) {
                autoMode = false;
                notifyUser("Scene stopped (see logcat dc4)");
            }
            // Re-armed when the next line's reveal completes.
            revealedAt = Long.MAX_VALUE / 2;
        }
    }

    // ---------------------------------------------------------------- drawing

    private RectF getActiveFrameInVp(boolean fitted, RectF dest, RectF vp) {
        if (fitted && dest != null && vp != null && vp.width() > 0 && vp.height() > 0) {
            return ScreenViewport.toGame(vp, dest);
        }
        GameProfile profile = currentProfile();
        if (profile != null) {
            return profile.getActiveFrameRect();
        }
        return new RectF(0, 0, W, H);
    }

    private void drawOverlays(Canvas canvas, RectF vp, RectF activeFrame) {
        if (!autoMode && !skipMode && !showFps) return;
        ensurePaints();
        canvas.save();
        canvas.translate(vp.left, vp.top);
        canvas.scale(vp.width() / W, vp.height() / H);
        drawModeBadge(canvas, activeFrame);
        if (showFps) drawFpsMeter(canvas, activeFrame);
        canvas.restore();
    }

    private void ensurePaints() {
        if (badgePaint == null) {
            badgePaint = new Paint(Paint.ANTI_ALIAS_FLAG);
            badgePaint.setColor(Color.WHITE);
            badgePaint.setTextSize(20);
            badgePaint.setTypeface(Typeface.create(Typeface.DEFAULT, Typeface.BOLD));
            badgeBgPaint = new Paint();
            badgeBgPaint.setColor(0x90101820);
        }
        if (fpsPaint == null) {
            fpsPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
            fpsPaint.setColor(0xff38bdf8);
            fpsPaint.setTextSize(18);
            fpsPaint.setTypeface(Typeface.create(Typeface.MONOSPACE, Typeface.BOLD));
            fpsBgPaint = new Paint();
            fpsBgPaint.setColor(0xb00c121c);
        }
    }

    private void drawFpsMeter(Canvas canvas, RectF activeFrame) {
        final String label = String.format(Locale.US, "%.1f FPS", currentFps);
        final float textWidth = fpsPaint.measureText(label);
        final float padH = 12;
        final float width = textWidth + padH * 2;
        final float height = 32;
        final float margin = 14;
        final float right = activeFrame != null ? activeFrame.right : W;
        final float top = activeFrame != null ? activeFrame.top : 0;
        final float x = right - width - margin;
        final float y = top + margin;
        RectF rect = new RectF(x, y, x + width, y + height);
        canvas.drawRoundRect(rect, 6, 6, fpsBgPaint);
        canvas.drawText(label, x + padH, y + 23, fpsPaint);
    }

    private void drawModeBadge(Canvas canvas, RectF activeFrame) {
        if (!autoMode && !skipMode) return;
        final String label = skipMode ? "SKIP" : "AUTO";
        final float width = badgePaint.measureText(label) + 28;
        final float left = activeFrame != null ? activeFrame.left : 0;
        final float top = activeFrame != null ? activeFrame.top : 0;
        final float x = left + 16;
        final float y = top + 14;
        canvas.drawRect(x, y, x + width, y + 36, badgeBgPaint);
        canvas.drawText(label, x + 14, y + 25, badgePaint);
    }

    // ------------------------------------------------------- Android library

    private TextView text(String label, int size, int color) {
        return ArisaUi.text(this, label, size, color);
    }
    private Button button(String label, Runnable action) {
        return ArisaUi.button(this, label, false, () -> { if (!ioBusy) action.run(); });
    }
    private Button primary(String label, Runnable action) {
        return ArisaUi.button(this, label, true, () -> { if (!ioBusy) action.run(); });
    }
    private Button danger(String label, Runnable action) {
        return ArisaUi.dangerButton(this, label, () -> { if (!ioBusy) action.run(); });
    }
    private AlertDialog.Builder dialog() { return new ArisaUi.DialogBuilder(this); }
    private String settingsTitle() { return tr("Arisa32 · adv32 Settings", "Pengaturan Arisa32 (adv32)", "Arisa32 (adv32) 設定"); }
    private LinearLayout panel() {
        LinearLayout card = ArisaUi.column(this); card.setBackground(ArisaUi.surface(this, ArisaUi.PANEL, 10));
        card.setPadding(dp(18), dp(16), dp(18), dp(16)); return card;
    }
    private void section(LinearLayout body, String label) {
        ArisaUi.gap(body, 14); body.addView(ArisaUi.eyebrow(this, label)); ArisaUi.gap(body, 6);
    }
    private void setting(LinearLayout body, String label, String detail, Runnable action) {
        LinearLayout row = new LinearLayout(this); row.setGravity(Gravity.CENTER_VERTICAL);
        row.setPadding(dp(14), dp(12), dp(12), dp(12)); row.setMinimumHeight(dp(56));
        row.setBackground(ArisaUi.ripple(this, 0x441c2738, 8));
        LinearLayout words = ArisaUi.column(this); words.addView(text(label, 15, TEXT));
        if (detail != null && !detail.isEmpty()) { ArisaUi.gap(words, 4); words.addView(text(detail, 12, MUTED)); }
        row.addView(words, new LinearLayout.LayoutParams(0, -2, 1));
        TextView arrow = text("›", 22, ArisaUi.CYAN); arrow.setPadding(dp(12), 0, 0, 0);
        arrow.setImportantForAccessibility(View.IMPORTANT_FOR_ACCESSIBILITY_NO); row.addView(arrow);
        row.setFocusable(true); row.setContentDescription(label + (detail == null ? "" : ". " + detail));
        words.setImportantForAccessibility(View.IMPORTANT_FOR_ACCESSIBILITY_NO_HIDE_DESCENDANTS);
        row.setOnClickListener(v -> { if (!ioBusy) { if (settingsDialog != null) settingsDialog.dismiss(); action.run(); } });
        body.addView(row, new LinearLayout.LayoutParams(-1, -2)); ArisaUi.gap(body, 6);
    }
    private void sheet(String title, LinearLayout content) {
        content.setPadding(dp(20), 0, dp(20), dp(12));
        ArisaUi.LimitedScroll scroll = new ArisaUi.LimitedScroll(this); scroll.addView(content);
        settingsDialog = dialog().setTitle(title).setView(scroll)
                .setNegativeButton(tr("Close", "Tutup", "閉じる"), null).show();
    }
    private void showLibrary() {
        if (destroyed || library == null) return;
        inLibrary = true;
        if (library.pcConnected() && (bridge == null || !bridge.accountCurrent())) closeBridge();
        List<GameLibrary.Entry> visible = library.visibleEntries();
        applyFullscreen();
        FrameLayout root = ArisaUi.backdrop(this);
        LinearLayout shell = ArisaUi.column(this); shell.setPadding(dp(24), dp(14), dp(24), dp(12));
        root.addView(shell, new FrameLayout.LayoutParams(-1, -1));
        root.setOnApplyWindowInsetsListener((v, insets) -> {
            shell.setPadding(dp(24) + insets.getSystemWindowInsetLeft(), dp(14) + insets.getSystemWindowInsetTop(),
                    dp(24) + insets.getSystemWindowInsetRight(), dp(12) + insets.getSystemWindowInsetBottom()); return insets;
        });
        LinearLayout header = new LinearLayout(this); header.setGravity(Gravity.CENTER_VERTICAL);
        header.addView(ArisaUi.logo(this), new LinearLayout.LayoutParams(dp(40), dp(40)));
        LinearLayout brand = ArisaUi.column(this); brand.setPadding(dp(12), 0, 0, 0);
        TextView wordmark = text("Arisa32", 22, TEXT); wordmark.setTypeface(Typeface.create("sans-serif-black", Typeface.BOLD)); brand.addView(wordmark);
        ArisaUi.gap(brand, 2); brand.addView(ArisaUi.eyebrow(this, "ADV32 · CIRCUS ENGINE RUNTIME"));
        header.addView(brand, new LinearLayout.LayoutParams(0, -2, 1));
        header.addView(button(tr("Settings", "Pengaturan", "設定"), this::showAppSettings)); shell.addView(header);
        ArisaUi.gap(shell, 16);
        ScrollView scroll = new ScrollView(this); scroll.setClipToPadding(false); scroll.setPadding(0, 0, dp(4), dp(8));
        scroll.setOverScrollMode(View.OVER_SCROLL_IF_CONTENT_SCROLLS); scroll.setVerticalScrollBarEnabled(false);
        LinearLayout body = ArisaUi.column(this); scroll.addView(body);
        LinearLayout.LayoutParams scrollParams = new LinearLayout.LayoutParams(-1, 0, 1); shell.addView(scroll, scrollParams);
        shell.addOnLayoutChangeListener((v,l,t,r,b,ol,ot,or,ob) -> {
            int available = r-l-shell.getPaddingLeft()-shell.getPaddingRight();
            int width = available < dp(600) ? available : Math.min(dp(640), (int)(available * .64f));
            if (scroll.getLayoutParams().width != width) { scroll.getLayoutParams().width = width; scroll.requestLayout(); }
        });
        LinearLayout heading = new LinearLayout(this); heading.setGravity(Gravity.CENTER_VERTICAL);
        TextView title = text(tr("Game Library", "Daftar Game", "ゲーム一覧"), 24, TEXT);
        title.setTypeface(Typeface.create("sans-serif-bold", Typeface.BOLD));
        heading.addView(title, new LinearLayout.LayoutParams(0, -2, 1));
        LinearLayout headerActions = new LinearLayout(this);
        headerActions.setOrientation(LinearLayout.HORIZONTAL);
        headerActions.setGravity(Gravity.CENTER_VERTICAL);
        Button cloudBtn = cloudSaveUi != null ? cloudSaveUi.createLibraryButton() : null;
        Button addBtn = !visible.isEmpty()
                ? button(tr("+ Add game", "+ Tambah game", "＋ 追加"), this::chooseAddMethod) : null;
        if (cloudBtn != null) headerActions.addView(cloudBtn);
        if (addBtn != null) {
            LinearLayout.LayoutParams addLp = new LinearLayout.LayoutParams(-2, -2);
            if (cloudBtn != null) addLp.leftMargin = dp(8);
            headerActions.addView(addBtn, addLp);
        }
        heading.addView(headerActions);
        body.addView(heading); ArisaUi.gap(body, 4);
        body.addView(text(tr("CIRCUS Visual Novel Runtime & Script VM", "Runtime Skrip & Visual Novel CIRCUS", "CIRCUS ビジュアルノベル スクリプト実行環境"), 12, MUTED));
        LinearLayout narrowActions = new LinearLayout(this);
        narrowActions.setOrientation(LinearLayout.HORIZONTAL);
        narrowActions.setVisibility(View.GONE);
        narrowActions.setPadding(0, dp(10), 0, 0);
        body.addView(narrowActions, new LinearLayout.LayoutParams(-1, -2));
        shell.addOnLayoutChangeListener((v, l, t, r, b, ol, ot, or, ob) -> {
            int avail = r - l - shell.getPaddingLeft() - shell.getPaddingRight();
            int colWidth = avail < dp(600) ? avail : Math.min(dp(640), (int)(avail * .64f));
            boolean compact = colWidth < dp(430) && cloudBtn != null && addBtn != null;
            if (compact && headerActions.getChildCount() > 0) {
                headerActions.removeAllViews();
                narrowActions.removeAllViews();
                LinearLayout.LayoutParams lpLeft = new LinearLayout.LayoutParams(0, -2, 1f);
                lpLeft.rightMargin = dp(8);
                narrowActions.addView(cloudBtn, lpLeft);
                narrowActions.addView(addBtn, new LinearLayout.LayoutParams(0, -2, 1f));
                narrowActions.setVisibility(View.VISIBLE);
            } else if (!compact && narrowActions.getChildCount() > 0) {
                narrowActions.removeAllViews();
                narrowActions.setVisibility(View.GONE);
                headerActions.removeAllViews();
                headerActions.addView(cloudBtn, new LinearLayout.LayoutParams(-2, -2));
                LinearLayout.LayoutParams addLp = new LinearLayout.LayoutParams(-2, -2);
                addLp.leftMargin = dp(8);
                headerActions.addView(addBtn, addLp);
            }
        });
        ArisaUi.gap(body, 14);
        pcStatus = null;
        if (library.pcConnected()) {
            ArisaUi.LibraryRow connection = new ArisaUi.LibraryRow(this, 8);
            pcStatus = text("", 14, ArisaUi.CYAN);
            updatePcStatus(bridge);
            connection.add(pcStatus, true);
            connection.add(button(tr("Disconnect PC", "Putuskan koneksi", "PCとの接続を切る"), () -> {
                closeBridge();
                showLibrary();
            }), false);
            body.addView(connection);
            ArisaUi.gap(body, 10);
            if (!library.hasPcGames()) {
                body.addView(text(tr("To share a game, select Manage games in Bridge on your PC.",
                        "Untuk membagikan game, pilih Kelola game di Bridge pada PC.",
                        "PCのBridgeで「Manage games」を選んでゲームを追加してください。"), 14, MUTED));
                ArisaUi.gap(body, 10);
            }
        }
        if (visible.isEmpty() && !library.pcConnected()) {
            LinearLayout empty = panel();
            empty.addView(ArisaUi.eyebrow(this, tr("NO GAMES FOUND", "DATA GAME BELUM ADA", "ゲームデータが見つかりません")));
            ArisaUi.gap(empty, 8);
            empty.addView(text(tr("No AdvData directory detected.", "Folder AdvData belum ditambahkan.", "AdvData フォルダーが設定されていません。"), 18, TEXT));
            ArisaUi.gap(empty, 6);
            empty.addView(text(tr("Select an installed game folder containing AdvData or MES scripts to begin.",
                    "Pilih folder game yang memuat direktori AdvData atau skrip MES untuk mulai bermain.",
                    "AdvData または MES スクリプトを含むフォルダーを選択してください。"), 13, MUTED));
            ArisaUi.gap(empty, 14);
            empty.addView(primary(tr("+ Select Game Folder", "+ Pilih Folder Game", "＋ ゲームフォルダーを選択"), this::chooseAddMethod));
            body.addView(empty);
        }
        for (GameLibrary.Entry game : visible) {
            body.addView(libraryCard(game));
            ArisaUi.gap(body, 10);
        }
        ArisaUi.gap(shell, 6);
        TextView footer = text("Arisa32 · adv32 Runtime v" + BuildConfig.VERSION_NAME + " (CIRCUS Engine)", 11, MUTED); shell.addView(footer);
        setContentView(root); root.requestApplyInsets();
    }
    private LinearLayout libraryCard(GameLibrary.Entry game) {
        LinearLayout card = panel();
        ArisaUi.LibraryRow meta = new ArisaUi.LibraryRow(this, 6);
        meta.add(ArisaUi.eyebrow(this, "ADV32 · CIRCUS"), true);
        ArisaUi.LibraryRow tags = new ArisaUi.LibraryRow(this, 6);
        if (game.remote) tags.add(ArisaUi.goldBadge(this, "Remote Play"), false);
        tags.add(ArisaUi.badge(this, game.languageBadge()), false);
        meta.add(tags, false);
        card.addView(meta);
        ArisaUi.gap(card, 8);
        TextView name = text(displayTitle(game), 20, TEXT);
        name.setTypeface(Typeface.create("sans-serif-bold", 0));
        name.setMaxLines(2);
        name.setEllipsize(android.text.TextUtils.TruncateAt.END);
        card.addView(name);
        if (!game.remote) {
            ArisaUi.gap(card, 4);
            card.addView(text(game.path, 11, MUTED));
        }
        ArisaUi.gap(card, 14);
        ArisaUi.LibraryRow actions = new ArisaUi.LibraryRow(this, 8);
        String play = tr("LAUNCH", "JALANKAN", "起動");
        actions.add(primary(play, () -> {
            if (game.remote) selectRemote(game, true);
            else launchGame(game);
        }), true);
        actions.add(button(tr("MANAGE", "KELOLA", "管理"), () -> showGameSettings(game)), true);
        if (!game.remote) {
            actions.add(danger(tr("REMOVE", "HAPUS", "削除"), () -> removeGame(game)), true);
        } else {
            actions.add(button(tr("LANGUAGE", "BAHASA", "言語"), () -> selectRemote(game, false)), true);
        }
        card.setOnLongClickListener(v -> { showGameSettings(game); return true; });
        card.addView(actions);
        return card;
    }
    private void showAppSettings() {
        LinearLayout body = ArisaUi.column(this);
        section(body, tr("PREFERENCES", "PREFERENSI", "環境設定"));
        addSessionSetting(body);
        addTextureFilterSetting(body);
        setting(body, tr("App language", "Bahasa aplikasi", "アプリ言語"), uiLanguage.equals("jp") ? "日本語" : uiLanguage.equals("id") ? "Bahasa Indonesia" : "English", this::chooseUiLanguage);
        section(body, tr("APPEARANCE", "TAMPILAN", "外観"));
        addNavigationSetting(body);
        setting(body, tr("FPS Meter", "FPS Meter", "FPS メーター"),
                showFps
                        ? tr("On · display framerate in top-right corner", "Aktif · tampilkan frame rate di pojok kanan atas", "オン · 右上に表示")
                        : tr("Off · hidden", "Nonaktif · disembunyikan", "オフ · 非表示"),
                () -> {
                    settingsDialog = dialog().setTitle(tr("FPS Meter", "FPS Meter", "FPS メーター"))
                            .setSingleChoiceItems(new String[]{tr("On", "Aktif", "オン"), tr("Off", "Nonaktif", "オフ")}, showFps ? 0 : 1, (d, which) -> {
                                showFps = which == 0;
                                preferences.edit().putBoolean("showFps", showFps).apply();
                                d.dismiss();
                                showAppSettings();
                            }).setNegativeButton(tr("Cancel", "Batal", "キャンセル"), null).show();
                });
        setting(body, tr("Custom wallpaper", "Wallpaper latar belakang", "カスタム壁紙"),
                ArisaUi.hasCustomWallpaper(this)
                        ? tr("Custom image active (tap to change)", "Gambar kustom aktif (ketuk untuk ganti)", "カスタム画像設定中（タップで変更）")
                        : tr("Default anime wallpaper (tap to choose)", "Wallpaper anime bawaan (ketuk untuk memilih)", "デフォルト壁紙（タップで選択）"),
                () -> pickDocument(PICK_WALLPAPER, "image/*", null));
        if (ArisaUi.hasCustomWallpaper(this)) {
            setting(body, tr("Reset wallpaper", "Kembalikan wallpaper bawaan", "壁紙をリセット"),
                    tr("Revert to default Arisa theme", "Kembali ke tema Arisa bawaan", "デフォルト壁紙に戻す"),
                    () -> {
                        ArisaUi.clearCustomWallpaper(this);
                        notifyUser(tr("Default wallpaper restored.", "Wallpaper bawaan dipulihkan.", "デフォルト壁紙に戻しました。"));
                        if (inLibrary) showLibrary();
                    });
        }
        section(body, tr("GAME STORAGE", "PENYIMPANAN GAME", "ゲームストレージ"));
        setting(body, tr("Add game", "Tambah game", "ゲーム追加"), tr("Select AdvData or game directory", "Pilih folder AdvData atau direktori game", "AdvData またはゲームディレクトリを選択"), this::chooseAddMethod);
        setting(body, tr("Storage access", "Akses penyimpanan", "ストレージ権限"), tr("Required for reading external AdvData folders", "Diperlukan untuk membaca folder AdvData eksternal", "外部 AdvData 読み取りに必要"), () -> {
            if (ensureStorageAccess()) notifyUser(tr("Storage access is already enabled.", "Akses penyimpanan sudah aktif.", "ストレージへのアクセスは許可されています。"));
        });
        setting(body, tr("Clear game library", "Hapus semua game dari koleksi", "ライブラリ一覧をクリア"),
                tr("Remove all games from Arisa32's list only (keeps game files & saves on storage)",
                   "Hapus daftar game di menu utama Arisa32 saja (folder game & save di penyimpanan tetap utuh)",
                   "Arisa32の一覧からのみ全ゲームを削除（ストレージ上の本体とセーブは保持）"),
                this::confirmClearGameLibrary);
        setting(body, tr("Delete all local saves", "Hapus semua save lokal", "端末のセーブをすべて削除"),
                tr("Cleanly wipe all local save files on this device (keeps games & Cloud Save)",
                   "Hapus bersih semua save lokal di HP ini (game & Cloud Save tetap aman)",
                   "端末内のローカルセーブをすべて削除（ゲーム本体とクラウドセーブは保持）"),
                this::confirmDeleteAllLocalSaves);
        section(body, tr("UPDATES", "PEMBARUAN", "アップデート"));
        setting(body, tr("Auto check updates", "Cek pembaruan otomatis", "自動アップデート確認"),
                autoCheckUpdate
                        ? tr("On · check repository releases on startup", "Aktif · cek rilis repository saat dibuka", "オン · 起動時に確認")
                        : tr("Off · check manually", "Nonaktif · cek secara manual", "オフ · 手動で確認"),
                () -> {
                    settingsDialog = dialog().setTitle(tr("Auto check updates", "Cek pembaruan otomatis", "自動アップデート確認"))
                            .setSingleChoiceItems(new String[]{tr("On", "Aktif", "オン"), tr("Off", "Nonaktif", "オフ")}, autoCheckUpdate ? 0 : 1, (d, which) -> {
                                autoCheckUpdate = which == 0;
                                preferences.edit().putBoolean("autoCheckUpdate", autoCheckUpdate).apply();
                                d.dismiss();
                                showAppSettings();
                            }).setNegativeButton(tr("Cancel", "Batal", "キャンセル"), null).show();
                });
        setting(body, tr("Check for updates now", "Periksa pembaruan sekarang", "今すぐ更新を確認"),
                tr("Check GitHub repository releases", "Periksa rilis di repository GitHub", "GitHubリポジトリの最新リリースを確認"),
                () -> checkForUpdates(true));
        section(body, tr("ENGINE SPECIFICATION", "SPESIFIKASI ENGINE", "エンジン仕様"));
        body.addView(text("Arisa32 · adv32 Runtime v" + BuildConfig.VERSION_NAME, 16, TEXT)); ArisaUi.gap(body, 6);
        body.addView(text(tr("CIRCUS Visual Novel Engine runtime for Android. Executes native MES scripts, CRM/CRX graphics, and XPCM audio.",
                "Runtime engine visual novel CIRCUS untuk Android. Menjalankan skrip MES asli, grafis CRM/CRX, dan audio XPCM.",
                "Android向け CIRCUS adv32 ビジュアルノベルエンジン。MESスクリプト、CRM/CRX画像、XPCM音声をネイティブ再生。"), 13, MUTED));
        sheet(settingsTitle(), body);
    }
    private void addSessionSetting(LinearLayout body) {
        setting(body, tr("Resume after switching apps", "Lanjutkan saat kembali ke aplikasi", "アプリに戻ったら続きから再開"),
                retainSession
                        ? tr("On · pause game and audio, keep your place", "Aktif · jeda game dan suara, simpan posisi", "オン · ゲームと音声を一時停止して位置を保持")
                        : tr("Off · keep session only while Android keeps the app open", "Nonaktif · sesi hanya bertahan selama aplikasi masih di memori", "オフ · アプリがメモリにある間のみ保持"),
                () -> {
                    settingsDialog = dialog().setTitle(tr("Resume after switching apps", "Lanjutkan saat kembali ke aplikasi", "アプリに戻ったら続きから再開"))
                            .setSingleChoiceItems(new String[]{tr("On", "Aktif", "オン"), tr("Off", "Nonaktif", "オフ")}, retainSession ? 0 : 1, (d, which) -> {
                                retainSession = which == 0;
                                SharedPreferences.Editor edit = preferences.edit().putBoolean("retainSession", retainSession);
                                if (!retainSession) {
                                    edit.remove("pausedGame").remove("pausedLanguage");
                                    if (pauseCheckpoint != null) new File(pauseCheckpoint).delete();
                                }
                                edit.apply(); d.dismiss();
                            }).setNegativeButton(tr("Cancel", "Batal", "キャンセル"), null).show();
                });
    }
    private String textureFilterTitle() {
        return tr("Texture smoothing", "Penghalusan gambar", "画像のスムージング");
    }
    private String textureFilterName(int mode) {
        if (mode == FrameFilter.OFF) return tr("Off", "Nonaktif", "オフ");
        if (mode == FrameFilter.FXAA) return "FXAA";
        return "Bilinear";
    }
    private void addTextureFilterSetting(LinearLayout body) {
        setting(body, textureFilterTitle(), textureFilterName(textureFilter) + " · "
                + tr("All games", "Semua game", "すべてのゲーム"), this::showTextureFilterSettings);
    }
    private void showTextureFilterSettings() {
        LinearLayout body = ArisaUi.column(this);
        body.setPadding(dp(20), dp(16), dp(20), dp(16));
        TextView title = text(textureFilterTitle(), 20, TEXT);
        title.setTypeface(Typeface.create("sans-serif-bold", Typeface.BOLD));
        title.setPadding(0, 0, 0, dp(12));
        body.addView(title);
        body.addView(text(tr("Applies immediately to graphics and text in all games.",
                "Langsung berlaku untuk gambar dan teks di semua game.",
                "すべてのゲームの画像と文字にすぐ適用されます。"), 14, TEXT));
        ArisaUi.gap(body, 10);
        android.widget.RadioGroup choices = new android.widget.RadioGroup(this);
        String[] descriptions = {
                tr("Nearest pixels, no smoothing", "Piksel terdekat, tanpa penghalusan", "最近傍補間・スムージングなし"),
                tr("Default · smooths image scaling", "Default · haluskan perubahan ukuran gambar", "標準・拡大縮小時に補間"),
                tr("Smooths image edges", "Menghaluskan tepi gambar", "画像の輪郭をなめらかに補正")
        };
        int count = FrameFilter.supportsFxaa() ? 3 : 2;
        for (int mode = 0; mode < count; mode++) {
            android.widget.RadioButton option = new android.widget.RadioButton(this);
            option.setId(View.generateViewId());
            option.setTag(mode);
            option.setText(textureFilterName(mode) + "\n" + descriptions[mode]);
            option.setTextColor(TEXT);
            option.setTextSize(14);
            option.setButtonTintList(ColorStateList.valueOf(ArisaUi.CYAN));
            GradientDrawable focused = new GradientDrawable();
            focused.setColor(Color.TRANSPARENT);
            focused.setCornerRadius(dp(6));
            focused.setStroke(dp(2), ArisaUi.CYAN);
            StateListDrawable states = new StateListDrawable();
            states.addState(new int[]{android.R.attr.state_focused}, focused);
            states.addState(new int[]{}, new android.graphics.drawable.ColorDrawable(Color.TRANSPARENT));
            option.setBackground(new RippleDrawable(ColorStateList.valueOf(0x2238bdf8), states, null));
            option.setPadding(dp(8), dp(12), dp(8), dp(12));
            option.setMinHeight(dp(64));
            choices.addView(option, new android.widget.RadioGroup.LayoutParams(-1, -2));
            int checkedMode = textureFilter == FrameFilter.FXAA && !FrameFilter.supportsFxaa()
                    ? FrameFilter.BILINEAR : textureFilter;
            option.setChecked(mode == checkedMode);
        }
        choices.setOnCheckedChangeListener((group, checkedId) -> {
            View choice = group.findViewById(checkedId);
            if (choice == null) return;
            textureFilter = (Integer) choice.getTag();
            preferences.edit().putInt(FrameFilter.PREFERENCE, textureFilter).apply();
        });
        body.addView(choices);
        ArisaUi.gap(body, 8);
        body.addView(text(tr("FXAA uses bilinear when unavailable. Video played by Android keeps its own scaling.",
                "Jika FXAA tidak tersedia, bilinear digunakan. Video yang diputar Android memakai penghalusannya sendiri.",
                "FXAAを使えない場合はバイリニア補間を使用します。Androidで再生する動画の補間は変更されません。"), 12, MUTED));
        ScrollView scroll = new ScrollView(this);
        scroll.addView(body);
        settingsDialog = new AlertDialog.Builder(this, R.style.ArisaDialog).setView(scroll)
                .setNegativeButton(tr("Close", "Tutup", "閉じる"), null).show();
        Window window = settingsDialog.getWindow();
        window.setBackgroundDrawable(ArisaUi.surface(this, 0xff131b26, 12));
        window.setLayout(Math.min(dp(540), getResources().getDisplayMetrics().widthPixels - dp(40)),
                getResources().getDisplayMetrics().heightPixels - dp(32));
        window.setDimAmount(.55f);
        settingsDialog.getButton(AlertDialog.BUTTON_NEGATIVE).setMinHeight(dp(48));
        settingsDialog.setOnKeyListener((dialog, keyCode, event) -> {
            if (keyCode != KeyEvent.KEYCODE_ESCAPE) return false;
            if (event.getAction() == KeyEvent.ACTION_UP) dialog.dismiss();
            return true;
        });
    }

    String contentName(GameLibrary.Entry game, String code) {
        if (code.equals("jp") && !game.japanese.isEmpty()) return tr("Japanese (patch)", "Jepang (patch)", "日本語（パッチ）");
        if (code.equals("en") && GameLibrary.isNativeEnglish(game)) return tr("English (official)", "Inggris (resmi)", "英語（公式）");
        return contentName(code);
    }

    String contentName(String code) {
        return code.equals("en") ? "English" : code.equals("id") ? "Bahasa Indonesia" : tr("Original (Japanese)", "Asli (Jepang)", "オリジナル（日本語）");
    }
    private void chooseUiLanguage() {
        settingsDialog = dialog().setTitle(tr("App language", "Bahasa aplikasi", "アプリ言語"))
                .setSingleChoiceItems(new String[]{"English", "Bahasa Indonesia", "日本語"}, uiLanguage.equals("id") ? 1 : uiLanguage.equals("jp") ? 2 : 0, (d, which) -> {
                    d.dismiss();
                    uiLanguage = new String[]{"en", "id", "jp"}[which];
                    preferences.edit().putString("uiLanguage", uiLanguage).apply();
                    if (inLibrary) showLibrary(); else if (bubble != null) {
                        bubble.setContentDescription(settingsTitle());
                        if (galleryBack != null) galleryBack.setText(galleryBackLabel());
                        if (navigation != null) navigation.setDescription(navigationDescription());
                    }
                }).setNegativeButton(tr("Cancel", "Batal", "キャンセル"), null).show();
    }
    private void chooseAddMethod() {
        LinearLayout body = ArisaUi.column(this);
        body.addView(text(tr("Select a game to add, browse external storage, or scan:",
                "Pilih game yang ingin ditambahkan, jelajahi penyimpanan eksternal, atau pindai:",
                "追加するゲームを選択、外部ストレージを参照、または検索："), 13, MUTED));
        ArisaUi.gap(body, 14);

        setting(body, tr("Play from PC", "Main dari PC", "PCからプレイ"),
                library.pcConnected() ? tr("View PC games in your library", "Lihat game PC di Daftar Game", "ゲーム一覧でPCのゲームを表示")
                : cloudSaveUi.manager().drive().isSignedIn()
                        ? tr("Scan a QR code or enter a code with your Cloud Save account", "Pindai QR atau ketik kode dengan akun Cloud Save", "クラウドセーブのアカウントでQR読み取りまたはコード入力")
                        : tr("Connect your Google account in Cloud Save first", "Hubungkan akun Google di Cloud Save dulu", "先にクラウドセーブでGoogleアカウントを接続してください"), this::showBridge);
        section(body, tr("EXTERNAL STORAGE & TOOLS", "PENYIMPANAN EKSTERNAL & ALAT", "外部ストレージ・ツール"));
        setting(body, tr("External Storage (MicroSD / USB OTG)", "Penyimpanan Eksternal (MicroSD / USB OTG)", "外部ストレージ（MicroSD / USB OTG）"),
                tr("Directly browse, scan, or link games from MicroSD & USB OTG drives",
                   "Jelajahi, pindai, atau tautkan game dari drive MicroSD & USB OTG langsung",
                   "MicroSD や USB ドライブから直接スキャン・選択"),
                this::showExternalStorageMenu);

        setting(body, tr("Scan device for installed games", "Pindai memori untuk game terpasang", "端末内のゲームを自動スキャン"),
                tr("Detects Da Capo & Dal Segno ADV32 games automatically across all storage",
                   "Mendeteksi game ADV32 Da Capo & Dal Segno secara otomatis di semua penyimpanan",
                   "端末内の対応ゲームを自動検出して登録"),
                this::scanStorageForGames);

        setting(body, tr("Custom / Other ADV32 Game", "Game ADV32 Lainnya (Folder Kustom)", "その他の ADV32 ゲーム"),
                tr("Select any Circus ADV32 folder with AdvData or MES scripts",
                   "Pilih folder game Circus ADV32 apa saja yang memiliki AdvData atau skrip MES",
                   "任意の AdvData / MES フォルダー"),
                () -> showGameAddOptions(null, "/storage/emulated/0/AdvData", "custom"));

        section(body, "D.C.4 SERIES");
        addGamePreset(body, "dc4ph", "/storage/emulated/0/DC4PH/AdvData");
        addGamePreset(body, "dc4", "/storage/emulated/0/DC4/AdvData");

        section(body, "D.C. III SERIES");
        addGamePreset(body, "dc3", "/storage/emulated/0/DC3/AdvData");
        addGamePreset(body, "dc3r", "/storage/emulated/0/DC3R/AdvData");
        addGamePreset(body, "dc3pp", "/storage/emulated/0/DC3PP/AdvData");
        addGamePreset(body, "dc3wy", "/storage/emulated/0/DC3WY/AdvData");
        addGamePreset(body, "dc3dd", "/storage/emulated/0/DC3DD/AdvData");

        section(body, "D.C. II SERIES");
        addGamePreset(body, "dc2", "/storage/emulated/0/DC2/AdvData");
        addGamePreset(body, "dc2sc", "/storage/emulated/0/DC2SC/AdvData");
        addGamePreset(body, "dc2pc", "/storage/emulated/0/DC2PC/AdvData");
        addGamePreset(body, "dc2ty", "/storage/emulated/0/DC2TY/AdvData");
        addGamePreset(body, "dc2fl", "/storage/emulated/0/DC2FL/AdvData");
        addGamePreset(body, "dc2dm", "/storage/emulated/0/DC2DM/AdvData");
        addGamePreset(body, "dc2fy", "/storage/emulated/0/DC2FY/AdvData");

        section(body, "D.C. SERIES");
        addGamePreset(body, "dc", "/storage/emulated/0/DC/AdvData");
        addGamePreset(body, "dcpc", "/storage/emulated/0/DCPC/AdvData");
        addGamePreset(body, "dcws", "/storage/emulated/0/DCWS/AdvData");
        addGamePreset(body, "dcsv", "/storage/emulated/0/DCSV/AdvData");
        addGamePreset(body, "dcas", "/storage/emulated/0/DCAS/AdvData");
        addGamePreset(body, "dcdx", "/storage/emulated/0/DCDX/AdvData");
        addGamePreset(body, "dconsen", "/storage/emulated/0/DCOnsen/AdvData");

        section(body, "DAL SEGNO SERIES");
        addGamePreset(body, DalSegnoProfile.ALL_AGE_ID, "/storage/emulated/0/Gamehub/Dal Segno All Age Edition/AdvData");
        addGamePreset(body, DalSegnoProfile.STEAM_ADULT_ID, "/storage/emulated/0/Gamehub/D.S. -Dal Segno- Steam Adult/AdvData");
        addGamePreset(body, DalSegnoProfile.ID, "/storage/emulated/0/Gamehub/D.S. -Dal Segno Uncensored Edition/AdvData");
        addGamePreset(body, "dsif", "/storage/emulated/0/DSIF/AdvData");

        section(body, "COLLAB / ALT SERIES");
        addGamePreset(body, "cdcd", "/storage/emulated/0/CDCD/AdvData");
        addGamePreset(body, "cdcd2", "/storage/emulated/0/CDCD2/AdvData");
        addGamePreset(body, "tpsakura", "/storage/emulated/0/TPSakura/AdvData");

        sheet(tr("Add Game", "Tambah Game", "ゲームを追加"), body);
    }

    private void showGameAddOptions(String defaultTitle, String defaultPath, String presetId) {
        pendingTitleHint = defaultTitle;
        LinearLayout body = ArisaUi.column(this);
        String label = defaultTitle != null ? displayTitle(defaultTitle, presetId) : tr("Custom ADV32 Game", "Game ADV32 Kustom", "カスタム ADV32");
        body.addView(text(label, 17, TEXT));
        ArisaUi.gap(body, 4);
        body.addView(text(tr("Choose import method for this game:", "Pilih metode penambahan untuk game ini:", "追加方法を選択してください："), 13, MUTED));
        ArisaUi.gap(body, 14);

        setting(body, tr("Choose folder (Document Picker / SAF)", "Pilih folder (Pengelola Berkas / SAF)", "フォルダーを選択（SAF）"),
                tr("Link a readable game folder without copying. Copying requires your choice.",
                   "Tautkan folder game yang dapat dibaca tanpa menyalin. Penyalinan hanya dilakukan jika dipilih.",
                   "読み取り可能なゲームフォルダーをコピーせず登録。コピーは選択した場合のみ行います。"),
                () -> pickTree(PICK_GAME));

        setting(body, tr("External Storage (MicroSD / USB OTG)", "Penyimpanan Eksternal (MicroSD / USB OTG)", "外部ストレージ（MicroSD / USB OTG）"),
                tr("Select or browse folders on external drives directly.",
                   "Pilih atau jelajahi folder pada drive eksternal secara langsung.",
                   "外部ドライブのフォルダーを直接参照して選択。"),
                this::showExternalStorageMenu);

        setting(body, tr("Link direct folder path", "Tautkan jalur folder langsung", "直接パスで登録"),
                tr("Direct filesystem path. Recommended path is pre-filled.",
                   "Jalur sistem berkas langsung. Jalur rekomendasi telah terisi.",
                   "端末上の AdvData フォルダーへの直接パス。"),
                () -> showPathEntryWithDefault(defaultPath, defaultTitle));

        setting(body, tr("Search all storage for this game", "Cari game ini di semua penyimpanan", "このゲームを全ストレージから探す"),
                tr("Scan internal storage, MicroSD, and USB OTG for this specific title.",
                   "Pindai memori internal, MicroSD, dan USB OTG untuk judul ini.",
                   "内蔵・MicroSD・USB ストレージ内から該当フォルダーを検索して登録します。"),
                () -> scanForSpecificGame(presetId, defaultTitle));

        sheet(tr("Add: ", "Tambah: ", "追加: ") + (defaultTitle != null ? displayTitle(defaultTitle, presetId) : tr("Game", "Game", "ゲーム")), body);
    }

    private void showExternalStorageMenu() {
        List<StorageLocation> locations = getStorageLocations();
        LinearLayout body = ArisaUi.column(this);
        body.addView(text(tr("Select a storage volume to scan or browse for games:",
                "Pilih volume penyimpanan untuk dipindai atau dijelajahi:",
                "スキャンまたは参照するストレージを選択してください："), 13, MUTED));
        ArisaUi.gap(body, 14);

        for (StorageLocation loc : locations) {
            String icon = loc.isRemovable ? "💾 " : "📱 ";
            String sub = loc.root.getAbsolutePath() + (loc.isRemovable ? " · " + tr("Removable (MicroSD / USB OTG)", "Eksternal (MicroSD / USB OTG)", "外部ストレージ") : " · " + tr("Internal shared storage", "Penyimpanan bersama internal", "本体ストレージ"));
            setting(body, icon + loc.label, sub, () -> showStorageVolumeOptions(loc));
        }

        section(body, tr("PERMISSIONS & PICKER", "IZIN & PEMILIH", "権限と選択"));
        setting(body, tr("Grant storage access (All Files Access)", "Beri akses penyimpanan (Akses Semua Berkas)", "全ファイルアクセス権限を付与"),
                tr("Allows direct reading from MicroSD and USB OTG drives without copying.",
                   "Mengizinkan pembacaan langsung dari MicroSD dan USB OTG tanpa perlu menyalin.",
                   "MicroSD や USB からコピーなしで直接読み取りを許可。"),
                this::ensureStorageAccess);

        setting(body, tr("Choose folder via Document Picker (SAF)", "Pilih folder via Pengelola Berkas (SAF)", "フォルダー選択（SAF）"),
                tr("Select any external folder via Android file picker.",
                   "Pilih folder eksternal melalui pemilih berkas Android.",
                   "システムファイル選択でフォルダーを指定。"),
                () -> pickTree(PICK_GAME));

        sheet(tr("External Storage (MicroSD / USB OTG)", "Penyimpanan Eksternal (MicroSD / USB OTG)", "外部ストレージ（MicroSD / USB OTG）"), body);
    }

    private void showStorageVolumeOptions(StorageLocation loc) {
        LinearLayout body = ArisaUi.column(this);
        body.addView(text(loc.label, 17, TEXT));
        ArisaUi.gap(body, 4);
        body.addView(text(loc.root.getAbsolutePath(), 13, MUTED));
        ArisaUi.gap(body, 14);

        setting(body, tr("Scan this drive for ADV32 games", "Pindai drive ini untuk game ADV32", "このドライブをスキャン"),
                tr("Automatically searches and adds all Circus ADV32 games found on this drive.",
                   "Mencari dan menambahkan semua game Circus ADV32 yang ditemukan di drive ini secara otomatis.",
                   "このドライブ内の ADV32 ゲームを自動検出して登録。"),
                () -> scanStorageVolume(loc));

        setting(body, tr("Browse folders on this drive", "Jelajahi folder di drive ini", "フォルダーを参照"),
                tr("Navigate folders and select game directory directly.",
                   "Navigasi folder dan pilih direktori game secara langsung.",
                   "フォルダーを閲覧して直接選択。"),
                () -> browseDirectory(loc.root, loc.root, null));

        setting(body, tr("Enter path on this drive", "Ketik jalur di drive ini", "パスを入力"),
                tr("Manually enter a subfolder path on this volume.",
                   "Masukkan jalur subfolder pada volume ini secara manual.",
                   "このボリュームのフォルダーパスを手動入力。"),
                () -> showPathEntryWithDefault(loc.root.getAbsolutePath() + "/DC4PH/AdvData", null));

        sheet(loc.label, body);
    }

    private void browseDirectory(File currentDir, File rootVolume, String titleHint) {
        if (!storageAccessGranted()) {
            ensureStorageAccess();
            return;
        }
        File[] files = currentDir.listFiles();
        ArrayList<File> dirs = new ArrayList<>();
        if (files != null) {
            for (File f : files) {
                if (f.isDirectory() && !f.getName().startsWith(".")) dirs.add(f);
            }
            Collections.sort(dirs, (a, b) -> a.getName().compareToIgnoreCase(b.getName()));
        }
        ArrayList<String> items = new ArrayList<>();
        final boolean canGoUp = !currentDir.equals(rootVolume) && currentDir.getParentFile() != null;
        if (canGoUp) items.add("📁 .. (" + tr("Up", "Naik", "上へ") + ")");
        for (File d : dirs) {
            items.add("📁 " + d.getName());
        }

        AlertDialog.Builder builder = dialog().setTitle(currentDir.getAbsolutePath());
        if (items.isEmpty()) {
            builder.setMessage(tr("No subdirectories found.", "Tidak ada subdirektori ditemukan.", "サブフォルダーがありません。"));
        } else {
            builder.setItems(items.toArray(new String[0]), (d, which) -> {
                if (canGoUp && which == 0) {
                    browseDirectory(currentDir.getParentFile(), rootVolume, titleHint);
                } else {
                    int dirIndex = canGoUp ? which - 1 : which;
                    browseDirectory(dirs.get(dirIndex), rootVolume, titleHint);
                }
            });
        }
        builder.setPositiveButton(tr("Select Current Folder", "Pilih Folder Ini", "このフォルダーを選択"), (d, w) -> {
            if (rejectKirikiriFolder(currentDir)) return;
            File hit = probeDir(currentDir);
            if (hit == null) hit = probeDir(new File(currentDir, "AdvData"));
            if (hit == null) hit = probeDir(new File(currentDir, "Advdata"));
            if (hit != null) {
                registerPath(hit, null, null, false, titleHint);
                notifyUser(tr("Added game: " + hit.getAbsolutePath(), "Game ditambahkan: " + hit.getAbsolutePath(), "追加しました: " + hit.getAbsolutePath()));
            } else {
                notifyUser(tr("No valid ADV32 game files (MES/start.mes) found in this folder.",
                        "Tidak ditemukan berkas game ADV32 (MES/start.mes) yang valid di folder ini.",
                        "このフォルダーに有効な ADV32 データが見つかりませんでした。"));
            }
        });
        builder.setNegativeButton(tr("Cancel", "Batal", "キャンセル"), null);
        builder.show();
    }

    private static void collectStorageCandidates(File root, ArrayList<File> candidates) {
        File[] list1 = root.listFiles();
        if (list1 != null) {
            for (File d1 : list1) {
                if (!d1.isDirectory()) continue;
                String n1 = d1.getName().toLowerCase(Locale.ROOT);
                if (n1.startsWith("android") || n1.startsWith(".")) continue;
                File hit = probeDir(d1);
                if (hit == null) hit = probeDir(new File(d1, "AdvData"));
                if (hit == null) hit = probeDir(new File(d1, "Advdata"));
                if (hit != null && !candidates.contains(hit)) candidates.add(hit);
                if (GameLibrary.kirikiriGame(d1) != null) continue;
                File[] list2 = d1.listFiles();
                if (list2 != null) {
                    for (File d2 : list2) {
                        if (!d2.isDirectory()) continue;
                        if (d2.getName().startsWith(".")) continue;
                        File hit2 = probeDir(d2);
                        if (hit2 == null) hit2 = probeDir(new File(d2, "AdvData"));
                        if (hit2 == null) hit2 = probeDir(new File(d2, "Advdata"));
                        if (hit2 != null && !candidates.contains(hit2)) candidates.add(hit2);
                    }
                }
            }
        }
    }

    private void scanStorageVolume(StorageLocation loc) {
        final File rootVolume = loc.root;
        final String volumeName = (loc.label != null && !loc.label.isEmpty())
                ? loc.label
                : tr("Internal Storage", "Penyimpanan Internal", "内部ストレージ");
        runFileTask(tr("Scanning " + volumeName + "…", "Memindai " + volumeName + "…", volumeName + "をスキャン中…"), () -> {
            ArrayList<File> candidates = new ArrayList<>();
            collectStorageCandidates(rootVolume, candidates);
            int added = 0;
            for (File c : candidates) {
                try {
                    registerGame(c, null, null, false);
                    added++;
                } catch (Throwable ignored) {}
            }
            final int finalAdded = added;
            final String enNoun = finalAdded == 1 ? " game" : " games";
            runOnUiThread(() -> {
                notifyUser(finalAdded > 0
                        ? tr("Found and linked " + finalAdded + enNoun + " on " + volumeName + ".",
                             "Ditemukan dan ditautkan " + finalAdded + " game di " + volumeName + ".",
                             volumeName + "で " + finalAdded + " 件のゲームが見つかりました。")
                        : tr("No ADV32 games found on " + volumeName + ".",
                             "Tidak ada game ADV32 ditemukan di " + volumeName + ".",
                             volumeName + "に ADV32 ゲームが見つかりませんでした。"));
            });
        }, () -> {});
    }

    private void showPathEntry() {
        showPathEntryWithDefault("/storage/emulated/0/DC4PH/AdvData", null);
    }

    private void showPathEntryWithDefault(String initialPath, String titleHint) {
        EditText path = ArisaUi.input(this, tr("Game folder path", "Jalur folder game", "ゲームフォルダーのパス"));
        path.setText(initialPath != null ? initialPath : "/storage/emulated/0/DC4PH/AdvData");
        path.setInputType(android.text.InputType.TYPE_CLASS_TEXT | android.text.InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS);
        FrameLayout box = new FrameLayout(this);
        box.setPadding(dp(20), dp(10), dp(20), dp(8));
        box.addView(path, new FrameLayout.LayoutParams(-1, -2));
        settingsDialog = dialog().setTitle(tr("Game folder path", "Jalur folder game", "ゲームフォルダーのパス"))
                .setMessage(tr("Specify filesystem path to AdvData. Folder picker is recommended and works without broad storage permissions.",
                        "Tentukan jalur sistem berkas ke AdvData. Pemilih folder disarankan karena tidak memerlukan izin akses semua berkas.",
                        "AdvData フォルダーへのパスを指定してください。フォルダー選択機能なら全ファイルアクセス権限は不要です。"))
                .setView(box).setPositiveButton(tr("Add", "Tambah", "追加"), (d, w) -> {
                    File f = new File(path.getText().toString().trim());
                    registerPath(f, null, null, false, titleHint);
                })
                .setNeutralButton(tr("Storage access", "Akses penyimpanan", "ストレージ権限"), (d, w) -> ensureStorageAccess())
                .setNegativeButton(tr("Cancel", "Batal", "キャンセル"), null).show();
    }

    private void scanStorageForGames() {
        runFileTask(tr("Scanning all storage for games…", "Memindai semua penyimpanan untuk game…", "全ストレージからゲームを検索中…"), () -> {
            ArrayList<File> candidates = new ArrayList<>();
            List<StorageLocation> locations = getStorageLocations();
            for (StorageLocation loc : locations) {
                File root = loc.root;
                if (root == null || !root.isDirectory()) continue;
                List<String> standardPaths = GameProfileRegistry.getAllStandardScanPaths();
                for (String sp : standardPaths) {
                    File hit = probeDir(new File(root, sp));
                    if (hit != null && !candidates.contains(hit)) candidates.add(hit);
                }
                collectStorageCandidates(root, candidates);
            }
            int added = 0;
            for (File c : candidates) {
                try {
                    registerGame(c, null, null, false);
                    added++;
                } catch (Throwable ignored) {}
            }
            final int finalAdded = added;
            runOnUiThread(() -> {
                notifyUser(finalAdded > 0
                        ? tr("Found and linked " + finalAdded + " game(s) across internal & external storage.",
                             "Ditemukan dan ditautkan " + finalAdded + " game di penyimpanan internal & eksternal.",
                             finalAdded + " 件のゲームが見つかりました。")
                        : tr("No games found in standard folders. Use folder picker or select external storage.",
                             "Tidak ada game ditemukan di folder standar. Gunakan pemilih folder atau pilih penyimpanan eksternal.",
                             "標準フォルダーにゲームが見つかりませんでした。"));
            });
        }, () -> {});
    }

    private void scanForSpecificGame(String presetId, String defaultTitle) {
        final String shownTitle = displayTitle(defaultTitle, presetId);
        runFileTask(tr("Searching for " + shownTitle + "…", "Mencari " + shownTitle + "…", shownTitle + "を検索中…"), () -> {
            File hit = null;
            for (StorageLocation location : getStorageLocations()) {
                hit = GameLibrary.findPreset(location.root, presetId);
                if (hit != null) break;
            }
            if (hit != null) {
                registerGame(hit, null, null, false, defaultTitle);
                final File finalHit = hit;
                runOnUiThread(() -> notifyUser(tr("Added game: " + finalHit.getAbsolutePath(),
                        "Game ditambahkan: " + finalHit.getAbsolutePath(),
                        "追加しました: " + finalHit.getAbsolutePath())));
            } else {
                runOnUiThread(() -> notifyUser(tr("Folder for " + shownTitle + " not found. Try 'Choose folder' or check external storage.",
                        "Folder untuk " + shownTitle + " tidak ditemukan. Coba 'Pilih folder' atau periksa penyimpanan eksternal.",
                        shownTitle + " のフォルダーが見つかりません。フォルダー選択をお試しください。")));
            }
        }, () -> {});
    }
    private void persistLibrary() {
        try { library.save(); } catch (IOException error) { notifyUser(error.getMessage()); }
    }
    private void persistGameSettings(GameLibrary.Entry game) {
        if (!game.remote) persistLibrary();
        else if (library.pcIndex(game) >= 0) {
            BridgePreferences.save(this, game);
            if (cloudSaveUi != null) cloudSaveUi.rememberRemoteGames(Collections.singletonList(game));
        }
    }
    void showBridge() {
        if (destroyed || !inLibrary || ioBusy || initialized || renderThread != null) return;
        if (library.pcConnected()) {
            if (bridge != null) bridge.checkConnection();
            showLibrary();
            return;
        }
        closeBridge();
        bridge = new BridgeUi(this, cloudSaveUi);
        bridge.show();
    }
    boolean canRefreshPcGames(BridgeUi source) {
        return !destroyed && bridge == source && inLibrary && !ioBusy && library.pcConnected()
                && (remoteSettings == null || !remoteSettings.isShowing())
                && (settingsDialog == null || !settingsDialog.isShowing())
                && (documentGame == null || !documentGame.remote);
    }
    void updatePcStatus(BridgeUi source) {
        if (destroyed || bridge != source || pcStatus == null || !inLibrary) return;
        boolean waiting = source != null && source.reconnecting();
        pcStatus.setText(waiting ? tr("Reconnecting to PC…", "Menghubungkan ulang ke PC…", "PCに再接続しています…")
                : tr("PC connected", "PC terhubung", "PCに接続中"));
        pcStatus.setTextColor(waiting ? ArisaUi.GOLD : ArisaUi.CYAN);
    }
    void bridgeConnected(BridgeUi source, List<GameLibrary.Entry> games) {
        if (destroyed || bridge != source) { source.close(); return; }
        for (GameLibrary.Entry game : games) BridgePreferences.restore(this, game);
        library.connectPc(games);
        if (cloudSaveUi != null) cloudSaveUi.rememberRemoteGames(games);
        Log.i("Arisa32Bridge", "Connected to PC, remote games=" + games.size());
        refreshRemoteLibrary();
    }
    void refreshRemoteLibrary() {
        if (destroyed || library == null) return;
        if (library.pcConnected() && bridge != null && !bridge.accountCurrent()) {
            bridgeDisconnected(bridge, true);
            return;
        }
        if (inLibrary) showLibrary();
    }
    private void selectRemote(GameLibrary.Entry game, boolean play) {
        if (bridge == null || !inLibrary || ioBusy || destroyed) return;
        bridge.select(game, library.pcIndex(game), play);
    }
    void launchRemote(GameLibrary.Entry game) {
        if (bridge == null || library.pcIndex(game) < 0) return;
        if (destroyed || !inLibrary || ioBusy || initialized || renderThread != null) {
            bridge.returnGame();
            return;
        }
        launchGame(game);
    }
    private void closeBridge() {
        if (remoteSettings != null) remoteSettings.dismiss();
        remoteSettings = null;
        if (documentGame != null && documentGame.remote) {
            documentGame = null;
            previousExport = null;
        }
        if (bridge != null) bridge.close();
        bridge = null;
        if (library != null && library.pcConnected()) {
            library.disconnectPc();
            Log.i("Arisa32Bridge", "PC disconnected, remote games removed");
        }
    }
    private void stopRemoteGame() {
        if (!inLibrary && selected != null && selected.remote) {
            if (settingsDialog != null) settingsDialog.dismiss();
            if (moviePlaying) stopMovie();
            leaveGame(false);
        }
    }
    void bridgeReadFailed(BridgeUi source) {
        if (destroyed || source != bridge || inLibrary || selected == null || !selected.remote) return;
        stopRemoteGame();
        showLibrary();
        notifyUser(tr("Couldn’t read game data from your PC. Try again from your library. Your saves are on this phone.",
                "Data game dari PC gagal dibaca. Coba lagi dari Daftar Game. Simpanan tetap di HP.",
                "PCからゲームデータを読み込めませんでした。ゲーム一覧から再試行してください。セーブはこの端末に残ります。"));
    }
    void bridgeDisconnected(BridgeUi source, boolean accountChanged) {
        if (destroyed || source != bridge) return;
        stopRemoteGame();
        closeBridge();
        if (inLibrary) showLibrary();
        if (accountChanged) {
            notifyUser(tr("PC disconnected. Check your Cloud Save account.", "Koneksi PC diputus. Periksa akun Cloud Save Anda.",
                    "PCとの接続を切りました。クラウドセーブのアカウントを確認してください。"));
            return;
        }
        notifyUser(tr("Connection lost. Reconnect through Add game. Your saves are on this phone.",
                "Koneksi terputus. Hubungkan lagi lewat Tambah game. Simpanan tetap di HP.",
                "接続が切れました。ゲーム追加から再接続してください。セーブはこの端末に残ります。"));
    }
    private void launchGame(GameLibrary.Entry game) {
        if (ioBusy) return;
        File root = new File(game.path);
        if (!game.remote && probeDir(root) == null) {
            if (rejectKirikiriFolder(root)) return;
            String dataError = GameLibrary.baseDataError(root);
            settingsDialog = dialog().setTitle(dataError != null
                    ? tr("Incomplete game folder", "Folder game tidak lengkap", "ゲームデータが不足しています")
                    : tr("Reconnect your game", "Hubungkan kembali game", "ゲームを再登録"))
                    .setMessage(dataError != null ? incompleteBaseMessage(dataError)
                            : tr("Game files are unavailable. Add the folder again to reconnect it. Your saves are kept.", "Berkas game tidak tersedia. Tambahkan ulang folder untuk menghubungkannya. Simpanan Anda tetap tersimpan.", "ゲームデータを読み取れません。フォルダーを再追加してください。セーブは保持されます。"))
                    .setPositiveButton(tr("Add folder", "Tambah folder", "フォルダーを追加"), (d,w) -> chooseAddMethod())
                    .setNegativeButton(tr("Cancel", "Batal", "キャンセル"), null).show(); return;
        }
        if (!game.remote && !game.overlay().isEmpty() && !new File(game.overlay(), "MES").isDirectory()) {
            notifyUser(tr("The selected language pack is unavailable.", "Paket bahasa yang dipilih tidak tersedia.", "選択された翻訳パックを読み取れません。")); return;
        }
        if (initialized || renderThread != null) leaveGame(false);
        Runnable proceed = () -> {
            try {
                if (!SaveFileAccess.beginGame(this, savesDir(game, game.language), privateSaveRoot(game))) {
                    notifyUser(tr("Wait for the save operation to finish, then launch again.",
                            "Tunggu proses simpanan selesai, lalu buka game kembali.",
                            "セーブ処理が完了してから、もう一度起動してください。"));
                    if (game.remote && bridge != null) bridge.returnGame();
                    return;
                }
            } catch (IOException error) {
                notifyUser(error.getMessage());
                return;
            }
            // Emulate Japanese system environment (Locale Emulator)
            Locale.setDefault(Locale.JAPAN);
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.N) {
                Locale.setDefault(Locale.Category.DISPLAY, Locale.JAPAN);
                Locale.setDefault(Locale.Category.FORMAT, Locale.JAPAN);
            }
            selected = game; inLibrary = false; initializationFailed = false; surfaceReady = false;
            currentTitleGamePath = null;
            stretchToScreen = game.stretchToScreen;
            lastLineSerial = -1; wasEnded = wasRevealed = choiceNotified = false; pickerLatestFile = pickerLatestCopy = null;
            createGameSurface();
        };
        if (cloudSaveUi != null) cloudSaveUi.checkBeforeLaunch(game, proceed);
        else proceed.run();
    }
    private void leaveGame(boolean show) {
        final GameLibrary.Entry closingGame = selected;
        quitAfterMenuVoice = false;
        if (navigation != null) { navigation.dispose(); navigation = null; }
        if (bridge != null && closingGame != null && closingGame.remote) bridge.endPlayback();
        stopRendering(!isDcpc());
        final File closingSaves = activeSaveDir;
        restorePausedSession = false;
        preferences.edit().remove("pausedGame").remove("pausedLanguage").apply();
        if (pauseCheckpoint != null) new File(pauseCheckpoint).delete();
        if (initialized) dc4Quit();
        SaveFileAccess.endGame(this);
        if (closingGame != null && closingGame.remote) {
            if (bridge != null) bridge.returnGame();
            selected = null;
        }
        activeSaveDir = null;
        initialized = false; initializationFailed = false;
        autoMode = skipMode = backlogOpen = slotMenuOpen = false;
        surfaceReady = false; inLibrary = true; launchOverlay = null;
        pingMeter = null;
        if (surface != null) { surface.setVisibility(View.GONE); surface = null; }
        if (gameLayout != null) { gameLayout.removeAllViews(); gameLayout = null; }
        if (show) showLibrary();
        if (cloudSaveUi != null && closingGame != null && closingSaves != null && (show || closingGame.remote)) {
            cloudSaveUi.onGameClosed(closingGame, closingSaves);
        }
    }
    private void showLaunchOverlay(String error) {
        if (gameLayout == null || inLibrary || destroyed) return;
        if (launchOverlay != null) gameLayout.removeView(launchOverlay);
        FrameLayout overlay = ArisaUi.backdrop(this); overlay.setClickable(true); overlay.setFocusable(true);
        ScrollView scroll = new ScrollView(this); LinearLayout card = panel();
        card.addView(ArisaUi.eyebrow(this, "ADV32 / CIRCUS ENGINE")); ArisaUi.gap(card, 8);
        card.addView(text(error == null ? displayTitle(selected) : tr("Unable to start", "Tidak dapat memulai", "起動できません"), 22, TEXT)); ArisaUi.gap(card, 8);
        TextView message = text(error == null ? tr("Starting engine & loading scripts…", "Memulai engine & memuat skrip…", "エンジン起動・スクリプト読込中…") : error, 14, MUTED);
        message.setAccessibilityLiveRegion(View.ACCESSIBILITY_LIVE_REGION_POLITE); card.addView(message);
        if (error != null) { ArisaUi.gap(card, 14); card.addView(primary(tr("Return to library", "Kembali ke koleksi", "ライブラリに戻る"), () -> leaveGame(true))); }
        scroll.addView(card); FrameLayout.LayoutParams p = new FrameLayout.LayoutParams(Math.min(dp(460), getResources().getDisplayMetrics().widthPixels-dp(64)), -2, Gravity.CENTER);
        p.topMargin = p.bottomMargin = dp(20); overlay.addView(scroll, p);
        gameLayout.addView(overlay, new FrameLayout.LayoutParams(-1, -1)); launchOverlay = overlay;
    }
    private Drawable navigationBackground() {
        GradientDrawable focused = ArisaUi.shape(this, 0xe514243b, 18);
        focused.setStroke(dp(2), ArisaUi.CYAN);
        StateListDrawable content = new StateListDrawable();
        content.addState(new int[]{android.R.attr.state_focused}, focused);
        content.addState(new int[0], ArisaUi.surface(this, 0xe514243b, 18));
        return new RippleDrawable(ColorStateList.valueOf(0x1838bdf8), content,
                ArisaUi.shape(this, Color.WHITE, 18));
    }
    private void addSettingsBubble() {
        bubble = text("⋮", 25, ArisaUi.CYAN); bubble.setGravity(Gravity.CENTER); bubble.setPadding(0, 0, 0, 0);
        bubble.setBackground(navigationBackground()); bubble.setElevation(dp(6)); bubble.setFocusable(true);
        bubble.setContentDescription(settingsTitle());
        FrameLayout.LayoutParams params = new FrameLayout.LayoutParams(dp(48), dp(48)); gameLayout.addView(bubble, params);
        backSidemenu = null;
        if (hasNativeSidebar()) {
            String profileId = currentProfile().getId();
            final boolean upperMenu = DalSegnoProfile.isFamily(profileId);
            backSidemenu = text(upperMenu ? "Back /\nUpper menu" : "Back /\nSidemenu", 10, ArisaUi.CYAN);
            backSidemenu.setGravity(Gravity.CENTER);
            backSidemenu.setPadding(0, 0, 0, 0);
            backSidemenu.setMaxLines(2);
            if (Build.VERSION.SDK_INT >= 26)
                backSidemenu.setAutoSizeTextTypeUniformWithConfiguration(8, 10, 1, android.util.TypedValue.COMPLEX_UNIT_SP);
            backSidemenu.setBackground(navigationBackground());
            backSidemenu.setElevation(dp(6)); backSidemenu.setFocusable(true);
            backSidemenu.setContentDescription(upperMenu ? "Back / Upper menu" : "Back / Sidemenu");
            gameLayout.addView(backSidemenu, new FrameLayout.LayoutParams(dp(64), dp(48)));
            backSidemenu.setOnClickListener(v -> {
                if (!ioBusy) menuCommands.add(this::backOrSidemenu);
            });
        }
        bubble.setOnClickListener(v -> { if (!ioBusy) showExtras(); });
        galleryPreviewActive = false;
        galleryBack = new Button(this);
        galleryBack.setText(galleryBackLabel());
        galleryBack.setTextSize(14);
        galleryBack.setTextColor(ArisaUi.CYAN);
        galleryBack.setAllCaps(false);
        galleryBack.setMinHeight(dp(48));
        galleryBack.setMinimumHeight(dp(48));
        galleryBack.setPadding(dp(16), dp(8), dp(16), dp(8));
        galleryBack.setBackground(navigationBackground());
        galleryBack.setVisibility(View.GONE);
        FrameLayout.LayoutParams galleryParams = new FrameLayout.LayoutParams(-2, -2, Gravity.BOTTOM | Gravity.RIGHT);
        galleryParams.rightMargin = galleryParams.bottomMargin = dp(12);
        gameLayout.addView(galleryBack, galleryParams);
        galleryBack.setOnClickListener(v -> {
            if (!ioBusy) menuCommands.add(this::closeGalleryPreview);
        });
        if (navigation != null) navigation.dispose();
        navigation = new FloatingNavigation(this, gameLayout, bubble, backSidemenu, galleryBack, this::clampBubble,
                preferences,
                () -> ioBusy || launchOverlay != null || settingsDialog != null && settingsDialog.isShowing(),
                navigationDescription());
        navigation.setAutoHide(preferences.getBoolean(FloatingNavigation.PREFERENCE, false));
        navigation.setActive(resumed && hasWindowFocus());
        gameLayout.addOnLayoutChangeListener((v, l, t, r, b, ol, ot, or, ob) -> clampBubble());
        gameLayout.post(this::clampBubble);
    }
    private void clampBubble() {
        if (bubble == null || gameLayout == null || navigation == null || gameLayout.getWidth() == 0) return;
        int safeLeft = gameLayout.getPaddingLeft(), safeRight = gameLayout.getPaddingRight();
        int safeTop = gameLayout.getPaddingTop(), safeBottom = gameLayout.getPaddingBottom();
        if (Build.VERSION.SDK_INT >= 28 && gameLayout.getRootWindowInsets() != null) {
            android.view.DisplayCutout cutout = gameLayout.getRootWindowInsets().getDisplayCutout();
            if (cutout != null) {
                safeLeft = Math.max(safeLeft, cutout.getSafeInsetLeft());
                safeRight = Math.max(safeRight, cutout.getSafeInsetRight());
                safeTop = Math.max(safeTop, cutout.getSafeInsetTop());
                safeBottom = Math.max(safeBottom, cutout.getSafeInsetBottom());
            }
        }
        if (galleryBack != null) {
            int maxWidth = Math.max(dp(48), gameLayout.getWidth()-safeLeft-safeRight-dp(24));
            if (galleryBack.getMaxWidth() != maxWidth) galleryBack.setMaxWidth(maxWidth);
            FrameLayout.LayoutParams params = (FrameLayout.LayoutParams) galleryBack.getLayoutParams();
            int right = dp(12) + safeRight-gameLayout.getPaddingRight();
            int bottom = dp(12) + safeBottom-gameLayout.getPaddingBottom();
            if (params.rightMargin != right || params.bottomMargin != bottom) {
                params.rightMargin = right; params.bottomMargin = bottom;
                galleryBack.setLayoutParams(params);
            }
            if (pingMeter != null) {
                int gap = galleryPreviewActive ? Math.max(dp(48), galleryBack.getHeight()) + dp(8) : 0;
                pingMeter.position(right, bottom + gap);
            }
        }
        float navWidth = dp(backSidemenu == null ? 48 : 64);
        float minX = safeLeft + dp(4);
        float maxX = gameLayout.getWidth() - safeRight - navWidth - dp(4);
        if (backSidemenu != null && ("dc2pc".equals(currentProfile().getId()) || "dc2sc".equals(currentProfile().getId())
                || "dc2ty".equals(currentProfile().getId()) || "dc2fl".equals(currentProfile().getId()))) {
            // Classic 4:3 games keep a native left margin inside the composed frame.
            float margin = (gameLayout.getWidth() - gameLayout.getHeight()*4f/3f)/2f;
            if (surface != null && surface.getWidth() > 0) {
                RectF vp = viewport(surface.getWidth(), surface.getHeight());
                margin = surface.getLeft() + vp.left + currentProfile().getActiveFrameRect().left * vp.width() / W;
            }
            if (margin >= safeLeft+navWidth+dp(8)) maxX = margin-navWidth-dp(4);
        }
        // The game's message-window buttons occupy the lower half of the viewport.
        float maxY = Math.min(gameLayout.getHeight()-safeBottom-dp(backSidemenu == null ? 52 : 108),
                gameLayout.getHeight()*.4f);
        navigation.positionControls(minX, safeTop+dp(4), maxX, maxY);
        navigation.positionEdge(safeLeft, safeTop, safeBottom);
    }
    private void backOrSidemenu() {
        autoMode = skipMode = false;
        final String action = dc4BackOrSidemenu(slotMenuOpen, backlogOpen);
        if ("close".equals(action)) {
            if (slotMenuOpen) returnFromSlots();
            else closeMenus();
        } else if (action != null && action.startsWith(":")) shellAction(action);
        else if (action != null && !action.isEmpty()) notifyUser(action);
    }
    private String galleryBackLabel() {
        return tr("Back to gallery", "Kembali ke galeri", "CG一覧に戻る");
    }
    private void updateGalleryBack(boolean visible) {
        if (galleryPreviewActive == visible) return;
        galleryPreviewActive = visible;
        final Button button = galleryBack;
        runOnUiThread(() -> {
            if (button != null && button == galleryBack) {
                if (navigation != null) navigation.setGalleryPreviewActive(galleryPreviewActive);
                else button.setVisibility(View.GONE);
                if (pingMeter != null) clampBubble();
                if (cursorOverlay != null && surface != null)
                    cursorOverlay.setViewport(inputViewport(surface.getWidth(), surface.getHeight()));
            }
        });
    }
    private boolean closeGalleryPreview() {
        if (!dc4GalleryPreviewActive()) return false;
        touches.clear();
        notifyUser(dc4OpenMenu("back"));
        updateGalleryBack(false);
        return true;
    }
    private void showExtras() {
        menuCommands.add(() -> {
            autoMode = skipMode = false;
            final boolean visible = dc4SidebarVisible();
            runOnUiThread(() -> showExtras(visible));
        });
    }
    private String navigationDescription() {
        return tr("Show game controls", "Tampilkan tombol game", "ゲーム操作を表示");
    }
    private void addNavigationSetting(LinearLayout body) {
        boolean enabled = preferences.getBoolean(FloatingNavigation.PREFERENCE, false);
        String title = tr("Auto-hide game controls", "Sembunyikan otomatis tombol game", "ゲーム操作の自動非表示");
        setting(body, title, (enabled
                        ? tr("On · hide after 4 seconds. ", "Aktif · sembunyikan setelah 4 detik. ", "オン · 4秒後に非表示。")
                        : tr("Off. ", "Nonaktif. ", "オフ。"))
                        + tr("Swipe ⋮ or Back / Sidemenu left to hide. Drag the left-edge handle up or down to move it. Tap or swipe it right to show controls.",
                        "Geser ⋮ atau Back / Sidemenu ke kiri untuk menyembunyikan. Tarik penanda tepi kiri ke atas atau bawah untuk memindahkannya. Ketuk atau geser ke kanan untuk menampilkan tombol.",
                        "⋮ または Back / Sidemenu を左にスワイプして隠します。左端の目印は上下にドラッグして移動できます。タップ、または右にスワイプすると表示します。"),
                () -> {
                    settingsDialog = dialog().setTitle(tr("Auto-hide controls", "Sembunyikan otomatis", "操作の自動非表示"))
                            .setSingleChoiceItems(new String[]{tr("On", "Aktif", "オン"), tr("Off", "Nonaktif", "オフ")},
                                    enabled ? 0 : 1, (d, which) -> {
                                        boolean value = which == 0;
                                        preferences.edit().putBoolean(FloatingNavigation.PREFERENCE, value).apply();
                                        if (navigation != null) navigation.setAutoHide(value);
                                        d.dismiss();
                                        if (inLibrary) showAppSettings(); else showExtras();
                                    })
                            .setNegativeButton(tr("Cancel", "Batal", "キャンセル"), null).show();
                });
    }
    private void updatePingMeter() {
        if (pingMeter == null) return;
        pingMeter.setActive(running && resumed && !inLibrary && launchOverlay == null
                && selected != null && selected.remote && preferences.getBoolean(BridgePingMeter.PREFERENCE, true));
    }

    private void addPingSetting(LinearLayout body) {
        String title = tr("Show ping", "Tampilkan ping", "Pingを表示");
        boolean enabled = preferences.getBoolean(BridgePingMeter.PREFERENCE, true);
        setting(body, title, fullscreenName(enabled) + " · " + tr("Round-trip time to your PC (ms)",
                "Waktu bolak-balik ke PC (ms)", "PCとの往復時間（ミリ秒）"), () -> {
            settingsDialog = dialog().setTitle(title)
                    .setSingleChoiceItems(new String[]{fullscreenName(true), fullscreenName(false)},
                            enabled ? 0 : 1, (d, which) -> {
                                preferences.edit().putBoolean(BridgePingMeter.PREFERENCE, which == 0).apply();
                                updatePingMeter();
                                d.dismiss();
                            })
                    .setNegativeButton(tr("Cancel", "Batal", "キャンセル"), null).show();
        });
    }

    private void showExtras(boolean sidebarVisible) {
        LinearLayout body = ArisaUi.column(this);
        section(body, tr("NOW PLAYING", "SEDANG DIMAINKAN", "プレイ中"));
        setting(body, tr("Game settings", "Pengaturan game", "ゲーム設定"), tr("Audio, text speed and playback", "Audio, kecepatan teks dan pemutaran", "音声・文字速度・再生設定"),
                () -> menuCommands.add(() -> { closeMenus(); dc4CloseSidebarImmediately(); notifyUser(dc4OpenMenu("config")); }));
        if (hasNativeSidebar()) {
            setting(body, sidebarVisible
                    ? tr("Hide sidebar", "Sembunyikan sidebar", "サイドバーを隠す")
                    : tr("Show sidebar", "Tampilkan sidebar", "サイドバーを表示"),
                    tr("Save, Load, Config and Title", "Save, Load, Config dan Title", "セーブ・ロード・設定・タイトル"),
                    () -> menuCommands.add(() -> {
                        closeMenus(); autoMode = skipMode = false;
                        if (!dc4SetSidebarVisible(!sidebarVisible))
                            notifyUser(tr("Sidebar unavailable", "Sidebar belum tersedia", "サイドバーを表示できません"));
                    }));
        }
        if (!selected.remote) {
            setting(body, tr("Manage game", "Kelola game", "ゲーム管理"), displayTitle(selected) + " · " + contentName(selected.language), () -> showGameSettings(selected));
        } else addPingSetting(body);
        setting(body, screenModeTitle(), screenModeName(selected.stretchToScreen), () -> chooseScreenMode(selected));
        setting(body, fullscreenTitle(), fullscreenName(selected.fullscreen), () -> chooseFullscreen(selected));
        setting(body, cursorTitle(), fullscreenName(selected.cursorEnabled) + ". " + cursorHelp(),
                () -> chooseCursorMode(selected));
        if (supportsDialogueFontSize(selected))
            setting(body, tr("Dialogue font size", "Ukuran font dialog", "台詞フォントサイズ"),
                    Integer.toString(selected.fontSize), () -> chooseDialogueFontSize(selected));
        if (supportsVisualEffects(currentProfile().getId()))
            setting(body, visualEffectTitle(), visualEffectLevelName(selected.visualEffectLevel), () -> chooseVisualEffect(selected));
        addSessionSetting(body);
        addTextureFilterSetting(body);
        setting(body, tr("App language", "Bahasa aplikasi", "アプリの言語"), null, this::chooseUiLanguage);
        addNavigationSetting(body);
        section(body, tr("NAVIGATION", "NAVIGASI", "移動"));
        setting(body, tr("Title screen", "Layar judul", "タイトル画面"), null, this::confirmTitle);
        setting(body, tr("Return to library", "Kembali ke koleksi", "ライブラリに戻る"), null, this::confirmLibrary);
        sheet(settingsTitle(), body);
    }
    private void confirmTitle() {
        settingsDialog = dialog().setTitle(tr("Return to title?", "Kembali ke judul?", "タイトルに戻りますか？"))
                .setMessage(tr("Save your progress first. Unsaved progress may be lost.", "Simpan progres terlebih dahulu. Progres yang belum disimpan bisa hilang.", "先に進行状況をセーブしてください。未保存の進行状況は失われる場合があります。"))
                .setPositiveButton(tr("Title", "Judul", "タイトル"), (d,w) -> menuCommands.add(() -> { closeMenus(); notifyUser(dc4OpenMenu("title")); }))
                .setNegativeButton(tr("Cancel", "Batal", "キャンセル"), null).show();
    }
    private void confirmLibrary() {
        settingsDialog = dialog().setTitle(tr("Return to library?", "Kembali ke koleksi?", "ライブラリに戻りますか？"))
                .setMessage(tr("Save your progress first. Unsaved progress will be lost.", "Simpan progres terlebih dahulu. Progres yang belum disimpan akan hilang.", "先に進行状況をセーブしてください。未保存の進行状況は失われます。"))
                .setPositiveButton(tr("Library", "Koleksi", "ライブラリ"), (d,w) -> leaveGame(true))
                .setNegativeButton(tr("Cancel", "Batal", "キャンセル"), null).show();
    }
    private void handleOriginalAction(String action) {
        if (action == null || action.isEmpty()) return;
        if (action.startsWith(":")) action = action.substring(1);
        switch (action) {
            case "save":
            case "aasave":
            case "ds":
                openSlots(false); break;
            case "load":
            case "aaload":
            case "dl":
                openSlots(true); break;
            case "backlog": openBacklog(); break;
            case "start": closeMenus(); lastLineSerial = -1; break;
            case "jump": closeMenus(); lastLineSerial = -1; break;
            case "quick-save-confirmed": persistState(false,-1); break;
            case "quick-load-confirmed": persistState(true,-1); break;
            case "title":
            case "title-confirmed": closeMenus(); notifyUser(dc4OpenMenu("title")); break;
            case "quit-confirmed": handleOriginalAction(dc4OpenMenu("quit-voice")); break;
            case "quit-wait": autoMode = skipMode = false; quitAfterMenuVoice = true; break;
            case "quit":
                runOnUiThread(() -> {
                    if (!inLibrary) leaveGame(true);
                });
                break;
            case "close": closeMenus(); break;
            default: notifyUser(action); break;
        }
    }
    private void showGameSettings(GameLibrary.Entry game) {
        if (game.remote && (ioBusy || !inLibrary || library.pcIndex(game) < 0)) return;
        String profileId = game.profile().getId();
        ArrayList<String> labels = new ArrayList<>();
        ArrayList<Runnable> actions = new ArrayList<>();
        addManageItem(labels, actions,
                tr("Game language: ", "Bahasa game: ", "ゲーム言語：") + contentName(game, game.language),
                () -> {
                    if (game.remote) selectRemote(game, false);
                    else chooseContent(game);
                });
        if (game.remote) {
            addManageItem(labels, actions, tr("Remote Play saves", "Simpanan Remote Play", "リモートプレイのセーブ"),
                    () -> showRemoteSaves(game));
            List<File> previous = SharedSaves.previous(privateSaveRoot(game), game.profile());
            if (!previous.isEmpty()) {
                String export = tr("Export v0.8.9 saves", "Ekspor simpanan v0.8.9", "v0.8.9のセーブを書き出す");
                addManageItem(labels, actions, export, () -> choosePreviousExport(game, previous, export));
            }
        } else {
            addManageItem(labels, actions,
                    tr("Import language pack", "Impor paket bahasa", "翻訳パックを追加"),
                    () -> chooseOverlayLanguage(game));
        }
        addManageItem(labels, actions,
                tr("Choose dialogue font", "Pilih font dialog", "台詞フォントを選択"),
                () -> chooseFont(game));
        if (!game.remote) {
            addManageItem(labels, actions,
                    tr("Import font (.ttf / .otf / .ttc)", "Impor font (.ttf / .otf / .ttc)", "フォントを追加（.ttf / .otf / .ttc）"),
                    () -> { documentGame = game; pickDocument(PICK_FONT, "*/*", null); });
        }
        if (supportsDialogueFontSize(game)) {
            addManageItem(labels, actions,
                    tr("Dialogue font size: ", "Ukuran font dialog: ", "台詞フォントサイズ：") + game.fontSize,
                    () -> chooseDialogueFontSize(game));
        }
        if (supportsVisualEffects(profileId)) {
            addManageItem(labels, actions,
                    visualEffectTitle() + ": " + visualEffectLevelName(game.visualEffectLevel),
                    () -> chooseVisualEffect(game));
        }
        addManageItem(labels, actions,
                fullscreenTitle() + ": " + fullscreenName(game.fullscreen),
                () -> chooseFullscreen(game));
        addManageItem(labels, actions,
                screenModeTitle() + ": " + screenModeName(game.stretchToScreen),
                () -> chooseScreenMode(game));
        addManageItem(labels, actions,
                cursorTitle() + ": " + fullscreenName(game.cursorEnabled),
                () -> chooseCursorMode(game));
        if (!game.remote) addLocalGameActions(game, labels, actions);

        settingsDialog = dialog().setTitle(displayTitle(game))
                .setItems(labels.toArray(new String[0]), (d, which) -> {
                    if (which < 0 || which >= actions.size()) return;
                    if (game.remote && library.pcIndex(game) < 0) return;
                    actions.get(which).run();
                    if (game.remote && settingsDialog != d) trackRemoteSettings(settingsDialog);
                }).show();
        if (game.remote) trackRemoteSettings(settingsDialog);
    }

    private void trackRemoteSettings(AlertDialog current) {
        if (current == null || !current.isShowing()) return;
        remoteSettings = current;
        current.setOnDismissListener(d -> {
            if (remoteSettings == current) remoteSettings = null;
            if (settingsDialog == current) settingsDialog = null;
        });
    }

    private void addLocalGameActions(GameLibrary.Entry game, ArrayList<String> labels, ArrayList<Runnable> actions) {
        if (cloudSaveUi != null) {
            addManageItem(labels, actions,
                    tr("Cloud Save (Google Drive)", "Cloud Save (Google Drive)", "クラウドセーブ（Googleドライブ）"),
                    () -> cloudSaveUi.showGameCloudDialog(game));
        }
        addManageItem(labels, actions,
                tr("Export saves", "Ekspor simpanan", "セーブをエクスポート"),
                () -> chooseSaveExport(game));
        addManageItem(labels, actions,
                tr("Import saves", "Impor simpanan", "セーブをインポート"),
                () -> confirmImport(game));
        addManageItem(labels, actions,
                tr("Delete local saves", "Hapus save lokal", "ローカルセーブを削除"),
                () -> confirmDeleteLocalSaves(game));
        addManageItem(labels, actions,
                tr("Remove from library", "Hapus dari koleksi", "ライブラリから削除"),
                () -> removeGame(game));
    }

    private static void addManageItem(ArrayList<String> labels, ArrayList<Runnable> actions,
                                      String label, Runnable action) {
        labels.add(label);
        actions.add(action);
    }

    private void confirmDeleteLocalSaves(GameLibrary.Entry game) {
        if (game == null) return;
        String title = displayTitle(game);
        settingsDialog = dialog()
                .setTitle(tr("Delete local saves?", "Hapus save lokal?", "ローカルセーブを削除しますか？"))
                .setMessage(tr(
                        "Cleanly delete all local save files for " + title + " on this device?\n\n"
                                + "Your game files and Google Drive Cloud Saves will NOT be deleted. "
                                + "You can start fresh or restore from Cloud Save anytime.",
                        "Hapus bersih semua berkas save lokal untuk " + title + " di HP ini?\n\n"
                                + "Berkas game utama dan Cloud Save di Google Drive TIDAK ikut terhapus. "
                                + "Kamu bisa mulai dari awal atau unduh ulang dari Cloud Save kapan saja.",
                        title + " の端末内ローカルセーブをすべて削除しますか？\n\n"
                                + "ゲーム本体や Google ドライブのクラウドセーブは削除されません。"))
                .setPositiveButton(tr("Delete", "Hapus", "削除"), (d, w) -> runDeleteLocalSaves(game))
                .setNegativeButton(tr("Cancel", "Batal", "キャンセル"), null)
                .show();
    }

    private void runDeleteLocalSaves(GameLibrary.Entry game) {
        final String title = displayTitle(game);
        final int[] removed = {0};
        runFileTask(tr("Deleting local saves…", "Menghapus save lokal…", "ローカルセーブを削除中…"), () -> {
            removed[0] = deleteLocalSavesForGame(game);
        }, () -> {
            notifyUser(removed[0] > 0
                    ? tr("Deleted " + removed[0] + " local save file(s) for " + title + ".",
                         removed[0] + " berkas save lokal untuk " + title + " berhasil dihapus bersih.",
                         title + " のローカルセーブ " + removed[0] + " 件を削除しました。")
                    : tr("No local save files found for " + title + ".",
                         "Tidak ada berkas save lokal ditemukan untuk " + title + ".",
                         title + " のローカルセーブは見つかりませんでした。"));
            if (inLibrary) showLibrary();
        });
    }

    private void confirmClearGameLibrary() {
        if (library == null || library.entries.isEmpty()) {
            notifyUser(tr("Game library is already empty.",
                    "Daftar koleksi game sudah kosong.", "ライブラリ一覧はすでに空です。"));
            return;
        }
        int count = library.entries.size();
        settingsDialog = dialog()
                .setTitle(tr("Clear game library?", "Hapus semua game dari koleksi?", "ライブラリ一覧をクリアしますか？"))
                .setMessage(tr(
                        "Remove all " + count + " game(s) from Arisa32's main list?\n\n"
                                + "Your game folders on storage, local saves, and Google Drive Cloud Saves will NOT be deleted — you can scan and add them back anytime.",
                        "Hapus semua " + count + " game dari daftar menu utama Arisa32?\n\n"
                                + "Folder game di penyimpanan lokal, save lokal, dan Cloud Save di Google Drive TIDAK ikut terhapus — kamu bisa scan ulang kapan saja.",
                        "Arisa32のメイン一覧から全 " + count + " タイトルを削除しますか？\n\n"
                                + "端末内のゲームデータ、ローカルセーブ、クラウドセーブは削除されず、いつでも再スキャンできます。"))
                .setPositiveButton(tr("Clear List", "Kosongkan Daftar", "一覧をクリア"), (d, w) -> clearGameLibraryOnly())
                .setNegativeButton(tr("Cancel", "Batal", "キャンセル"), null)
                .show();
    }

    private void clearGameLibraryOnly() {
        if (library == null || library.entries.isEmpty()) return;
        int count = library.entries.size();
        library.entries.clear();
        persistLibrary();
        preferences.edit().remove("pausedGame").remove("pausedLanguage").apply();
        notifyUser(tr(
                "Cleared " + count + " game(s) from library list. Game files and saves remain on storage.",
                count + " game dihapus dari daftar Arisa32. Berkas game & save di penyimpanan tetap aman.",
                "一覧から " + count + " タイトルをクリアしました。ゲーム本体とセーブは保持されています。"));
        if (inLibrary) showLibrary();
    }

    private void confirmDeleteAllLocalSaves() {
        int gameCount = library != null ? library.entries.size() : 0;
        settingsDialog = dialog()
                .setTitle(tr("Delete ALL local saves?", "Hapus SEMUA save lokal?", "すべてのローカルセーブを削除しますか？"))
                .setMessage(tr(
                        "Cleanly delete all local save files across all " + gameCount
                                + " game(s) and internal save folders on this device?\n\n"
                                + "This keeps your games, library list, Remote Play saves and Google Drive backups.",
                        "Hapus bersih seluruh berkas save lokal dari semua " + gameCount
                                + " game serta folder save internal di HP ini?\n\n"
                                + "Data game, daftar koleksi, simpanan Remote Play, dan cadangan di Google Drive tetap ada.",
                        "端末内にある全 " + gameCount + " タイトルと内部セーブフォルダのローカルセーブをすべて削除しますか？\n\n"
                                + "ゲーム本体、ライブラリ一覧、リモートプレイのセーブ、Googleドライブのバックアップは残ります。"))
                .setPositiveButton(tr("Delete All", "Hapus Semua", "すべて削除"), (d, w) -> runDeleteAllLocalSaves())
                .setNegativeButton(tr("Cancel", "Batal", "キャンセル"), null)
                .show();
    }

    private void runDeleteAllLocalSaves() {
        final int[] removed = {0};
        runFileTask(tr("Deleting all local saves…", "Menghapus semua save lokal…", "すべてのローカルセーブを削除中…"), () -> {
            removed[0] = deleteAllLocalSavesOnDevice();
        }, () -> {
            notifyUser(removed[0] > 0
                    ? tr("Deleted " + removed[0] + " local save file(s) from this device.",
                         removed[0] + " berkas save lokal berhasil dihapus bersih dari HP ini.",
                         "端末から " + removed[0] + " 件のローカルセーブを削除しました。")
                    : tr("No local save files found on this device.",
                         "Tidak ada berkas save lokal ditemukan di HP ini.",
                         "端末内にローカルセーブは見つかりませんでした。"));
            if (inLibrary) showLibrary();
        });
    }

    private int deleteLocalSavesForGame(GameLibrary.Entry game) throws IOException {
        if (game == null || game.remote) return 0;
        try (SaveFileAccess.Lease ignored = SaveFileAccess.acquireForPausedGame(privateSaveRoot(game), this)) {
            return deleteLocalSavesForGameLocked(game);
        }
    }

    private int deleteLocalSavesForGameLocked(GameLibrary.Entry game) throws IOException {
        GameProfile profile = game.profile();
        HashSet<String> cleanedDirs = new HashSet<>();
        int deleted = 0;
        String[] langs = {"jp", "en", "id"};
        for (String lang : langs) {
            File internalDir = new File(privateSaveRoot(game), lang);
            deleted += cleanSaveDirOnce(internalDir, profile, cleanedDirs);
            try {
                File activeDir = savesDir(game, lang);
                deleted += cleanSaveDirOnce(activeDir, profile, cleanedDirs);
                CloudSaveTarget target = new CloudSaveTarget(game.id, activeDir,
                        game.gameTitle != null ? game.gameTitle.id : profile.getId(), profile, lang);
                deleted += CloudSavePackager.deleteSafetyBackup(getFilesDir(), target);
                if (cloudSaveUi != null) cloudSaveUi.manager().clearSyncStateFor(target);
            } catch (IOException ignored) { }
            File pause = new File(getFilesDir(), "games/" + game.id + "/pause-" + lang + ".dc4save");
            if (pause.isFile() && pause.delete()) deleted++;
        }
        if (DalSegnoProfile.isDstEdition(profile.getId()) && !game.indonesian.isEmpty()) {
            File legacyPatchSaves = GameSaveDirectory.legacyDalSegnoAllAgePatchSaveDirectory(
                    gamePath(game), new File(game.indonesian));
            deleted += cleanSaveDirOnce(legacyPatchSaves, profile, cleanedDirs);
        }
        deleted += cleanSaveDirOnce(SharedSaves.directory(privateSaveRoot(game)), profile, cleanedDirs);
        String pausedId = preferences.getString("pausedGame", "");
        if (game.id != null && game.id.equals(pausedId)) {
            preferences.edit().remove("pausedGame").remove("pausedLanguage").apply();
        }
        String titleId = game.gameTitle != null ? game.gameTitle.id : profile.getId();
        deleteLegacyCloudBackupFiles(titleId);
        if (cloudSaveUi != null) {
            for (String lang : langs) {
                cloudSaveUi.manager().clearSyncStateFor(new CloudSaveTarget(game.id,
                        SharedSaves.directory(privateSaveRoot(game)), titleId, profile, lang));
            }
        }
        return deleted;
    }

    private int deleteAllLocalSavesOnDevice() throws IOException {
        int deleted = 0;
        if (library != null) {
            for (GameLibrary.Entry game : new ArrayList<>(library.entries)) {
                deleted += deleteLocalSavesForGame(game);
            }
        }
        File gamesRoot = new File(getFilesDir(), "games");
        File[] gameFolders = gamesRoot.isDirectory() ? gamesRoot.listFiles() : null;
        if (gameFolders != null) {
            HashSet<String> seen = new HashSet<>();
            for (File folder : gameFolders) {
                if (!folder.isDirectory() || GameLibrary.isRemoteId(folder.getName())) continue;
                File savesRoot = new File(folder, "saves");
                File[] langDirs = savesRoot.isDirectory() ? savesRoot.listFiles() : null;
                if (langDirs != null) {
                    for (File langDir : langDirs) {
                        deleted += cleanSaveDirOnce(langDir, null, seen);
                    }
                }
                File[] children = folder.listFiles();
                if (children != null) {
                    for (File child : children) {
                        if (child.isFile() && child.getName().startsWith("pause-") && child.getName().endsWith(".dc4save")) {
                            if (child.delete()) deleted++;
                        }
                    }
                }
            }
        }
        if (!GameLibrary.isRemoteId(preferences.getString("pausedGame", ""))) {
            preferences.edit().remove("pausedGame").remove("pausedLanguage").apply();
        }
        return deleted;
    }

    private int cleanSaveDirOnce(File dir, GameProfile profile, HashSet<String> seen) throws IOException {
        if (dir == null || !dir.isDirectory()) return 0;
        String key;
        try { key = dir.getCanonicalPath(); } catch (IOException e) { key = dir.getAbsolutePath(); }
        if (!seen.add(key)) return 0;
        try (SaveFileAccess.Lease ignored = SaveFileAccess.acquireForPausedGame(dir, this)) {
            return CloudSavePackager.deleteLocalSaveFiles(dir, profile);
        }
    }

    private void deleteLegacyCloudBackupFiles(String titleId) {
        if (titleId == null || titleId.isEmpty()) return;
        File root = new File(getFilesDir(), "cloud_backups");
        for (String language : new String[]{"jp", "en", "id"}) {
            String key = CloudSavePackager.sanitizeKey(titleId + "_" + language);
            for (String suffix : new String[]{"-pre-sync-backup.zip", "-pre-sync-backup.tmp"}) {
                File backup = new File(root, key + suffix);
                if (backup.isFile()) backup.delete();
            }
        }
    }

    private String cursorTitle() {
        return tr("Cursor mode", "Mode kursor", "カーソルモード");
    }
    private String cursorHelp() {
        return tr("Slide to move, tap to click. Hold, then slide to drag. Hides after 4 seconds of inactivity.",
                "Geser untuk bergerak, ketuk untuk klik. Tahan, lalu geser untuk menyeret. Menghilang setelah 4 detik tanpa input.",
                "スライドで移動、タップでクリック。長押し後にスライドでドラッグ。4秒間操作しないと隠れます。");
    }
    private void chooseCursorMode(GameLibrary.Entry game) {
        settingsDialog = dialog().setTitle(cursorTitle())
                .setSingleChoiceItems(new String[]{
                        tr("Off (touch directly)", "Nonaktif (sentuh langsung)", "オフ（直接タッチ）"),
                        tr("On (slide to move, tap to click)", "Aktif (geser untuk bergerak, ketuk untuk klik)",
                                "オン（スライドで移動、タップでクリック）")},
                        game.cursorEnabled ? 1 : 0, (d, which) -> {
                    setCursorEnabled(game, which == 1);
                    d.dismiss();
                    if (which == 1) notifyUser(tr("Cursor enabled. Hold, then slide to drag.",
                            "Kursor aktif. Tahan, lalu geser untuk menyeret.",
                            "カーソルを有効にしました。長押し後にスライドでドラッグできます。"));
                }).setNegativeButton(tr("Cancel", "Batal", "キャンセル"), null).show();
    }

    private String fullscreenTitle() {
        return tr("Full screen", "Layar penuh", "全画面表示");
    }
    private String fullscreenName(boolean enabled) {
        return enabled ? tr("On", "Aktif", "オン") : tr("Off", "Nonaktif", "オフ");
    }
    private void chooseFullscreen(GameLibrary.Entry game) {
        settingsDialog = dialog().setTitle(fullscreenTitle())
                .setSingleChoiceItems(new String[]{
                        tr("On (hide navigation bar)", "Aktif (sembunyikan bilah navigasi)", "オン（ナビゲーションバーを隠す）"),
                        tr("Off (show navigation bar)", "Nonaktif (tampilkan bilah navigasi)", "オフ（ナビゲーションバーを表示）")},
                        game.fullscreen ? 0 : 1, (d, which) -> {
                    setFullscreen(game, which == 0);
                    d.dismiss();
                    notifyUser(tr("Full screen setting saved.", "Pengaturan layar penuh tersimpan.", "全画面表示の設定を保存しました。"));
                }).setNegativeButton(tr("Cancel", "Batal", "キャンセル"), null).show();
    }

    private String screenModeTitle() {
        return tr("Screen mode", "Mode layar", "画面表示");
    }
    private String screenModeName(boolean stretch) {
        return stretch ? "Stretch" : "Fit to Screen";
    }
    private void chooseScreenMode(GameLibrary.Entry game) {
        settingsDialog = dialog().setTitle(screenModeTitle())
                .setSingleChoiceItems(new String[]{
                        tr("Fit to Screen (keep proportions)", "Fit to Screen (jaga proporsi)", "Fit to Screen（縦横比を維持）"),
                        tr("Stretch (fill screen)", "Stretch (penuhi layar)", "Stretch（画面全体に拡大）")},
                        game.stretchToScreen ? 1 : 0, (d, which) -> {
                    game.stretchToScreen = which == 1;
                    persistGameSettings(game);
                    if (selected == game) {
                        stretchToScreen = game.stretchToScreen;
                        updateViewport();
                    }
                    d.dismiss();
                    notifyUser(tr("Screen mode saved.", "Mode layar tersimpan.", "画面表示を保存しました。"));
                }).setNegativeButton(tr("Cancel", "Batal", "キャンセル"), null).show();
    }

    private boolean isDcpc() {
        return org.dc4engine.profile.DcPlusCommunicationProfile.isFamily(currentProfile().getId());
    }

    private boolean isDalSegno() {
        return DalSegnoProfile.isFamily(currentProfile().getId());
    }

    private boolean isDc4DisplaySettings(String id) {
        return "dc4".equals(id) || "dc4ph".equals(id);
    }
    private static boolean isDc1SeriesId(String id) {
        if (id == null) return false;
        switch (id) {
            case "dc":
            case "dcpc":
            case "dcws":
            case "dcsv":
            case "dcas":
            case "dcdx":
            case "dconsen":
                return true;
            default:
                return false;
        }
    }
    private boolean supportsDialogueFontSize(GameLibrary.Entry game) {
        if (game == null) return false;
        if (isDc1SeriesId(game.profile().getId())) return false;
        if (game.gameTitle != null && isDc1SeriesId(game.gameTitle.id)) return false;
        return true;
    }
    private boolean supportsVisualEffects(String id) {
        if (isDc4DisplaySettings(id)
                || org.dc4engine.profile.DcPlusCommunicationProfile.isFamily(id)
                || DalSegnoProfile.isFamily(id)
                || Dc3Profile.isFamily(id)) return true;
        return org.dc4engine.profile.Dc2PlusCommunicationProfile.ID.equals(id)
                || org.dc4engine.profile.Dc2ToYouProfile.ID.equals(id)
                || org.dc4engine.profile.Dc2SpringCelebrationProfile.ID.equals(id)
                || org.dc4engine.profile.Dc2FallInLoveProfile.ID.equals(id)
                || org.dc4engine.profile.Dc2DearestMarriageProfile.ID.equals(id);
    }
    private void chooseDialogueFontSize(GameLibrary.Entry game) {
        final boolean liveApply = !inLibrary && selected == game;
        settingsDialog = dialog().setTitle(tr("Dialogue font size", "Ukuran font dialog", "台詞フォントサイズ"))
                .setSingleChoiceItems(new String[]{"18", "19", "20", "21", "22"}, game.fontSize - 18, (d, which) -> {
                    game.fontSize = 18 + which;
                    persistGameSettings(game);
                    if (liveApply) {
                        final int size = game.fontSize;
                        final int level = game.visualEffectLevel;
                        menuCommands.add(() -> dc4ConfigureDisplay(size, level));
                    }
                    d.dismiss();
                    notifyUser(liveApply
                            ? tr("Font size updated.", "Ukuran font diperbarui.", "フォントサイズを更新しました。")
                            : tr("Dialogue font size saved (" + game.fontSize + ").",
                                 "Ukuran font dialog tersimpan (" + game.fontSize + ").",
                                 "台詞フォントサイズを保存しました（" + game.fontSize + "）。"));
                }).setNegativeButton(tr("Cancel", "Batal", "キャンセル"), null).show();
    }
    private String visualEffectTitle() {
        return tr("Visual effect", "Visual effect", "視覚効果");
    }
    private String visualEffectLevelName(int level) {
        switch (level) {
            case 3: return tr("High", "Tinggi", "高");
            case 2: return tr("Normal (Optimal)", "Normal (Optimal)", "標準（最適）");
            case 1: return tr("Low (Light)", "Rendah (Ringan)", "低（軽量）");
            default: return tr("Off", "Mati", "オフ");
        }
    }
    private void chooseVisualEffect(GameLibrary.Entry game) {
        final int[] levels = {3, 2, 1, 0};
        final String[] labels = {
                visualEffectLevelName(3),
                visualEffectLevelName(2),
                visualEffectLevelName(1),
                visualEffectLevelName(0)
        };
        int checked = 1;
        for (int i = 0; i < levels.length; ++i) {
            if (levels[i] == game.visualEffectLevel) { checked = i; break; }
        }
        settingsDialog = dialog().setTitle(visualEffectTitle())
                .setSingleChoiceItems(labels, checked, (d, which) -> {
                    final int level = levels[which];
                    game.visualEffectLevel = level;
                    game.visualEffectsEnabled = level > 0;
                    persistGameSettings(game);
                    if (!inLibrary && selected == game) {
                        menuCommands.add(() -> dc4ConfigureDisplay(game.fontSize, level));
                    }
                    d.dismiss();
                    notifyUser(tr("Visual effect saved.", "Pengaturan efek visual tersimpan.", "視覚効果の設定を保存しました。"));
                }).setNegativeButton(tr("Cancel", "Batal", "キャンセル"), null).show();
    }
    private void chooseContent(GameLibrary.Entry game) {
        List<String> codes = game.languages();
        String[] labels = new String[codes.size()]; for (int i=0;i<labels.length;i++) labels[i] = contentName(codes.get(i));
        settingsDialog = dialog().setTitle(tr("Game content language", "Bahasa konten game", "ゲーム内容の言語"))
                .setMessage(tr("Import a translation pack to add English or Indonesian. Changing the language returns to the library; save first. Save/Load titles automatically follow the selected language.",
                        "Impor paket terjemahan untuk menambah bahasa Inggris atau Indonesia. Mengubah bahasa kembali ke koleksi; simpan dulu. Judul Save/Load otomatis mengikuti bahasa yang dipilih.",
                        "英語・インドネシア語には翻訳パックが必要です。言語変更でライブラリに戻ります。先にセーブしてください。セーブ／ロード画面のタイトルは選択した言語に自動で合わせられます。"))
                .setPositiveButton(tr("Choose", "Pilih", "選択"), (d,w) -> {
                    settingsDialog = dialog().setTitle(tr("Game language", "Bahasa game", "ゲーム言語"))
                            .setSingleChoiceItems(labels, codes.indexOf(game.language), (dialog, which) -> {
                                String code = codes.get(which); dialog.dismiss();
                                if (!code.equals(game.language)) { if (!inLibrary) leaveGame(true); game.language = code; persistLibrary(); showLibrary(); }
                            }).setNegativeButton(tr("Cancel", "Batal", "キャンセル"), null).show();
                }).setNegativeButton(tr("Cancel", "Batal", "キャンセル"), null).show();
    }
    private void chooseOverlayLanguage(GameLibrary.Entry game) {
        if (game.remote) return;
        if (!inLibrary) {
            settingsDialog = dialog().setTitle(tr("Import language pack", "Impor paket bahasa", "翻訳パックを追加"))
                    .setMessage(tr("Importing a pack returns to the library. Save your progress before continuing.",
                            "Mengimpor paket akan kembali ke koleksi. Simpan progres sebelum melanjutkan.", "パックの追加ではライブラリに戻ります。続行する前に進行状況をセーブしてください。"))
                    .setPositiveButton(tr("Continue", "Lanjutkan", "続行"), (d,w) -> { leaveGame(true); chooseOverlayLanguage(game); })
                    .setNegativeButton(tr("Cancel", "Batal", "キャンセル"), null).show();
            return;
        }
        settingsDialog = dialog().setTitle(tr("Translation pack language", "Bahasa paket terjemahan", "翻訳パックの言語"))
                .setItems(new String[]{"English", "Bahasa Indonesia"}, (d, which) -> {
                    documentGame = game; pendingOverlayLanguage = which == 0 ? "en" : "id";
                    settingsDialog = dialog().setTitle(tr("Pack text encoding", "Enkode teks paket", "パックの文字コード"))
                            .setItems(new String[]{"Windows-31J / CP932", "UTF-8"}, (dialog, encoding) -> {
                                documentLanguage = encoding == 0 ? "windows-31j" : "UTF-8"; pickTree(PICK_OVERLAY);
                            }).show();
                }).show();
    }
    private void chooseFont(GameLibrary.Entry game) {
        File data = new File(game.path);
        GameProfile profile = game.profile();
        File nativeFont = profile.resolveDefaultFont(data);
        String defaultValue = nativeFont != null ? nativeFont.getAbsolutePath() : "";
        File root = new File(getFilesDir(), "fonts");
        File[] files = game.remote ? null : root.listFiles();
        ArrayList<String> fontValues = new ArrayList<>();
        ArrayList<String> labels = new ArrayList<>();
        labels.add(nativeFont != null ? tr("M+ 1c Heavy (Game default)", "M+ 1c Heavy (Bawaan game)", "M+ 1c Heavy（標準フォント）") :
                tr("MS Gothic (Game default)", "MS Gothic (Bawaan game / default)", "MS ゴシック（標準フォント）"));
        labels.add(tr("System default", "Bawaan sistem", "システム標準"));
        fontValues.add(GameFonts.BUNDLED_PRETENDARD);
        labels.add("Pretendard JP Bold");
        if (files != null) {
            for (File file : files) {
                if (!file.isFile()) continue;
                if (nativeFont == null && file.getName().equalsIgnoreCase("MSGOTHIC.TTC")) continue;
                fontValues.add(file.getAbsolutePath());
                labels.add(file.getName());
            }
        }
        int checked = 0;
        if ("SYSTEM_DEFAULT".equals(game.font)) {
            checked = 1;
        } else if (GameFonts.BUNDLED_PRETENDARD.equals(game.font)) {
            checked = 2;
        } else if (game.font == null || game.font.isEmpty() ||
                   GameFonts.BUNDLED_MS_GOTHIC.equals(game.font) ||
                   (!defaultValue.isEmpty() && game.font.equalsIgnoreCase(defaultValue))) {
            checked = 0;
        } else {
            for (int i = 0; i < fontValues.size(); i++) {
                if (fontValues.get(i).equals(game.font)) {
                    checked = i + 2;
                    break;
                }
            }
        }
        settingsDialog = dialog().setTitle(tr("Dialogue font (applies on next launch)", "Font dialog (berlaku saat game dibuka ulang)", "台詞フォント（次回起動時に適用）"))
                .setSingleChoiceItems(labels.toArray(new String[0]), checked, (d, which) -> {
                    if (which == 0) {
                        game.font = defaultValue;
                    } else if (which == 1) {
                        game.font = "SYSTEM_DEFAULT";
                    } else {
                        game.font = fontValues.get(which - 2);
                    }
                    persistGameSettings(game);
                    d.dismiss();
                    notifyUser(tr("Font saved. Reopen the game to apply it.", "Font tersimpan. Buka ulang game untuk menerapkannya.", "フォントを保存しました。ゲームを再起動すると適用されます。"));
                }).setNegativeButton(tr("Cancel", "Batal", "キャンセル"), null).show();
    }
    private void removeGame(GameLibrary.Entry game) {
        if (game == null || game.remote) return;
        File importRoot = importBase();
        boolean isImported = false;
        try {
            if (game.path != null && importRoot != null) {
                String cPath = new File(game.path).getCanonicalPath();
                String cImport = importRoot.getCanonicalPath();
                isImported = cPath.startsWith(cImport);
            }
        } catch (IOException ignored) {}

        String title = displayTitle(game);
        String pathStr = game.path == null ? "" : game.path;

        if (isImported) {
            String msg = tr(
                    "Remove \"" + title + "\" from the library?\n\nPath: " + pathStr + "\n\nThis game is stored in app internal storage. Do you also want to delete the copied files to free up disk space?",
                    "Hapus \"" + title + "\" dari koleksi?\n\nJalur: " + pathStr + "\n\nGame ini tersimpan di penyimpanan internal aplikasi. Apakah Anda juga ingin menghapus berkas salinan untuk mengosongkan ruang penyimpanan?",
                    "「" + title + "」をライブラリから削除しますか？\n\nパス: " + pathStr + "\n\nこのゲームはアプリ内部ストレージに保存されています。空き容量を確保するためファイルも削除しますか？"
            );
            settingsDialog = dialog().setTitle(tr("Remove from Library", "Hapus dari Koleksi", "ライブラリから削除"))
                    .setMessage(msg)
                    .setPositiveButton(tr("Remove & Delete Files", "Hapus & Bersihkan Berkas", "削除してファイル消去"), (d, w) -> {
                        doRemoveGame(game, true);
                    })
                    .setNeutralButton(tr("Remove Only", "Hapus dari Daftar Saja", "リストからのみ削除"), (d, w) -> {
                        doRemoveGame(game, false);
                    })
                    .setNegativeButton(tr("Cancel", "Batal", "キャンセル"), null)
                    .show();
        } else {
            String msg = tr(
                    "Remove \"" + title + "\" from the library?\n\nPath: " + pathStr + "\n\nYour original game files on storage and saved data will NOT be deleted.",
                    "Hapus \"" + title + "\" dari koleksi?\n\nJalur: " + pathStr + "\n\nBerkas asli game di penyimpanan dan data simpanan (saves) TIDAK akan dihapus.",
                    "「" + title + "」をライブラリから削除しますか？\n\nパス: " + pathStr + "\n\nストレージ上の元ファイルおよびセーブデータは保持されます。"
            );
            settingsDialog = dialog().setTitle(tr("Remove from Library", "Hapus dari Koleksi", "ライブラリから削除"))
                    .setMessage(msg)
                    .setPositiveButton(tr("Remove", "Hapus", "削除"), (d, w) -> {
                        doRemoveGame(game, false);
                    })
                    .setNegativeButton(tr("Cancel", "Batal", "キャンセル"), null)
                    .show();
        }
    }

    private void doRemoveGame(GameLibrary.Entry game, boolean deleteFiles) {
        if (!inLibrary) leaveGame(false);
        if (deleteFiles && game.path != null) {
            File p = new File(game.path);
            File importRoot = importBase();
            try {
                if (importRoot != null && p.getCanonicalPath().startsWith(importRoot.getCanonicalPath())) {
                    File parent = p.getParentFile();
                    if (parent != null && parent.getParentFile() != null &&
                            parent.getParentFile().getCanonicalPath().equals(importRoot.getCanonicalPath())) {
                        SaveArchive.removeTree(parent);
                    } else {
                        SaveArchive.removeTree(p);
                    }
                }
            } catch (IOException e) {
                SaveArchive.removeTree(p);
            }
        }
        library.entries.remove(game);
        if (selected == game) {
            selected = library.entries.isEmpty() ? null : library.entries.get(0);
        }
        persistLibrary();
        showLibrary();
        notifyUser(tr("Removed from library.", "Dihapus dari koleksi.", "ライブラリから削除しました。"));
    }
    private void showRemoteSaves(GameLibrary.Entry game) {
        String title = tr("Remote Play saves", "Simpanan Remote Play", "リモートプレイのセーブ");
        File root = privateSaveRoot(game);
        File shared = SharedSaves.directory(root);
        boolean available = SaveArchive.hasRemoteSaves(shared, game.profile())
                || (!shared.exists() && !SharedSaves.previous(root, game.profile()).isEmpty());
        String message = tr(
                "Arisa32 keeps these saves in its private storage on this phone, separate from local and PC saves. All languages share the same slots and quick save.\n\nExport a ZIP before uninstalling Arisa32 or clearing its data.",
                "Arisa32 menyimpan progres di ruang privat aplikasi di HP ini, terpisah dari game lokal dan PC. Semua bahasa memakai slot dan Quick Save yang sama.\n\nEkspor ZIP sebelum menghapus Arisa32 atau membersihkan data aplikasi.",
                "この端末のアプリ専用領域に、ローカルゲームやPCとは別に保存します。どの言語でも同じセーブスロットとクイックセーブを使えます。\n\nアプリの削除やデータの消去前にZIPに保存してください。");
        if (!available) message += "\n\n" + tr("No saves to export yet. Save in the game or restore a ZIP backup.",
                "Belum ada simpanan untuk diekspor. Simpan progres di dalam game atau pulihkan cadangan ZIP.",
                "保存できるデータがありません。ゲーム内でセーブするか、ZIPから復元してください。");
        LinearLayout body = ArisaUi.column(this);
        body.setPadding(dp(20), dp(8), dp(20), dp(8));
        body.addView(ArisaUi.text(this, message, 14, ArisaUi.TEXT));
        ArisaUi.gap(body, 12);
        if (cloudSaveUi != null) {
            body.addView(ArisaUi.button(this, "Cloud Save (Google Drive)", false, () -> {
                if (settingsDialog != null) settingsDialog.dismiss();
                cloudSaveUi.showGameCloudDialog(game);
            }));
            ArisaUi.gap(body, 8);
        }
        body.addView(ArisaUi.dangerButton(this,
                tr("Delete saves on this phone", "Hapus simpanan di HP ini", "この端末のセーブを削除"),
                () -> confirmDeleteRemoteSaves(game)));
        ScrollView scroll = new ScrollView(this);
        scroll.addView(body);
        AlertDialog.Builder menu = dialog().setTitle(title).setView(scroll)
                .setNeutralButton(tr("Restore ZIP", "Pulihkan ZIP", "ZIPから復元"), (d, w) -> confirmRemoteRestore(game))
                .setNegativeButton(android.R.string.cancel, null);
        if (available) menu.setPositiveButton(tr("Export ZIP", "Ekspor ZIP", "ZIPに保存"), (d, w) -> pickSaveExport(game, true));
        settingsDialog = menu.show();
    }

    private void confirmDeleteRemoteSaves(GameLibrary.Entry game) {
        if (game == null || !game.remote || !inLibrary) return;
        if (settingsDialog != null) settingsDialog.dismiss();
        settingsDialog = dialog()
                .setTitle(tr("Delete Remote Play saves?", "Hapus simpanan Remote Play?", "リモートプレイのセーブを削除しますか？"))
                .setMessage(tr(
                        "Delete all Remote Play saves for " + displayTitle(game) + " on this phone, including progress, slots, previews and previous language copies? PC saves, local collection saves and Google Drive backups will be kept.",
                        "Hapus semua simpanan Remote Play untuk " + displayTitle(game) + " di HP ini, termasuk progres, slot, pratinjau dan salinan bahasa lama? Simpanan di PC, koleksi game lokal dan cadangan Google Drive tetap ada.",
                        "この端末にある「" + displayTitle(game) + "」のリモートプレイの進行状況、スロット、プレビュー、旧言語別セーブを削除しますか？PC、ローカルゲーム、Googleドライブのセーブは保持されます。"))
                .setPositiveButton(tr("Delete", "Hapus", "削除"), (dialog, which) -> runDeleteRemoteSaves(game))
                .setNegativeButton(tr("Cancel", "Batal", "キャンセル"), null).show();
    }

    private void runDeleteRemoteSaves(GameLibrary.Entry game) {
        if (!inLibrary || ioBusy) return;
        if (cloudSaveUi != null && cloudSaveUi.isBusy()) {
            notifyUser(tr("Wait for Cloud Save to finish before deleting saves.",
                    "Tunggu Cloud Save selesai sebelum menghapus simpanan.", "クラウド同期が完了してから削除してください。"));
            return;
        }
        final int[] removed = {0};
        runFileTask(tr("Deleting Remote Play saves…", "Menghapus simpanan Remote Play…", "リモートプレイのセーブを削除中…"), () -> {
            try (SaveFileAccess.Lease ignored = SaveFileAccess.acquire(privateSaveRoot(game))) {
                removed[0] = deleteRemoteSavesAndState(game);
            }
        }, () -> {
            notifyUser(tr("Deleted " + removed[0] + " Remote Play save file(s) from this phone.",
                    removed[0] + " berkas simpanan Remote Play dihapus dari HP ini.",
                    "端末のリモートプレイ用セーブを" + removed[0] + "件削除しました。"));
            if (inLibrary) showLibrary();
        });
    }

    private int deleteRemoteSavesAndState(GameLibrary.Entry game) throws IOException {
        int removed = RemoteSaveFiles.deleteOnDevice(getFilesDir(), game);
        for (String language : new String[]{"jp", "en", "id"}) {
            if (cloudSaveUi == null) continue;
            for (String folder : new String[]{"shared", language}) {
                cloudSaveUi.manager().clearSyncStateFor(new CloudSaveTarget(game.id,
                        new File(privateSaveRoot(game), folder),
                        game.gameTitle != null ? game.gameTitle.id : game.profile().getId(), game.profile(), language));
            }
        }
        if (game.id.equals(preferences.getString("pausedGame", ""))) {
            preferences.edit().remove("pausedGame").remove("pausedLanguage").apply();
        }
        return removed;
    }

    private void choosePreviousExport(GameLibrary.Entry game, List<File> folders, String title) {
        String[] labels = new String[folders.size()];
        for (int i = 0; i < labels.length; i++) labels[i] = contentName(game, folders.get(i).getName());
        settingsDialog = dialog().setTitle(title).setItems(labels,
                (d, which) -> pickSaveExport(game, true, folders.get(which)))
                .setNegativeButton(android.R.string.cancel, null).show();
    }

    private void confirmRemoteRestore(GameLibrary.Entry game) {
        if (library.pcIndex(game) < 0) return;
        settingsDialog = dialog().setTitle(displayTitle(game))
                .setMessage(tr("Choose a Remote Play ZIP for this account and game, in any language. Restoring replaces the matching slots and their previews for all languages. Export your current saves first.",
                        "Pilih ZIP Remote Play untuk akun dan game ini dalam bahasa apa pun. Pemulihan mengganti slot yang sama beserta pratinjaunya untuk semua bahasa. Ekspor simpanan saat ini terlebih dahulu.",
                        "同じアカウントとゲームのリモートプレイ用ZIPを選択してください。言語を問わず同じスロットとプレビューを上書きします。先に現在のセーブをZIPに保存してください。"))
                .setPositiveButton(tr("Choose ZIP", "Pilih ZIP", "ZIPを選択"), (d, w) -> {
                    if (library.pcIndex(game) < 0) return;
                    documentGame = game;
                    documentLanguage = game.language;
                    pickDocument(IMPORT_SAVES, "application/zip", null);
                }).setNegativeButton(android.R.string.cancel, null).show();
        trackRemoteSettings(settingsDialog);
    }

    private void confirmImport(GameLibrary.Entry game) {
        if (game.remote) { confirmRemoteRestore(game); return; }
        String[] options = new String[]{
            tr("Choose Folder / Directory (Folder Picker)", "Pilih Folder / Direktori (Folder Picker)", "フォルダーを選択（SAF）"),
            tr("Choose ZIP Archive (.zip)", "Pilih Berkas Arsip ZIP (.zip)", "ZIPアーカイブを選択 (.zip)")
        };
        settingsDialog = dialog().setTitle(tr("Import saves", "Impor simpanan", "セーブをインポート"))
                .setItems(options, (d, which) -> {
                    if (!inLibrary) leaveGame(true);
                    documentGame = game;
                    documentLanguage = game.language;
                    if (which == 0) {
                        pickTree(IMPORT_SAVES_TREE);
                    } else {
                        pickDocument(IMPORT_SAVES, "application/zip", null);
                    }
                })
                .setNegativeButton(tr("Cancel", "Batal", "キャンセル"), null)
                .show();
    }
    private String exportModeName(boolean includeCompanions) {
        return includeCompanions
                ? tr("With .dat.arisa", "Dengan .dat.arisa", ".dat.arisa を含める")
                : tr("Without .dat.arisa", "Tanpa .dat.arisa", ".dat.arisa を含めない");
    }
    private void chooseSaveExport(GameLibrary.Entry game) {
        LinearLayout body = ArisaUi.column(this);
        body.setPadding(dp(20), dp(8), dp(20), dp(8));
        RadioGroup options = new RadioGroup(this);
        RadioButton full = new RadioButton(this), compact = new RadioButton(this);
        full.setId(View.generateViewId()); compact.setId(View.generateViewId());
        full.setText(tr("With .dat.arisa · Full backup\nKeeps extra Arisa32 state, including audio playback positions. Recommended for restoring in Arisa32.",
                "Dengan .dat.arisa · Backup lengkap\nMenyimpan keadaan tambahan Arisa32, termasuk posisi pemutaran audio. Disarankan untuk dipulihkan di Arisa32.",
                ".dat.arisa を含める · 完全バックアップ\n音声の再生位置など Arisa32 の追加状態を保存します。Arisa32 での復元に推奨。"));
        compact.setText(tr("Without .dat.arisa · Smaller archive\nKeeps native .dat saves for supported games. Arisa32 can load them, but music may restart and some extra state is lost. PC games ignore .dat.arisa.",
                "Tanpa .dat.arisa · Arsip lebih kecil\nTetap menyimpan .dat untuk game yang didukung. Bisa di-Load di Arisa32, tetapi musik dapat mulai ulang dan sebagian keadaan tambahan hilang. Game PC mengabaikan .dat.arisa.",
                ".dat.arisa を含めない · 小さいアーカイブ\n対応ゲームの .dat は保存され、Arisa32 でロードできますが、音楽が最初から再生されるなど追加状態は失われます。PC ゲームは .dat.arisa を使用しません。"));
        for (RadioButton option : new RadioButton[]{full, compact}) {
            option.setTextColor(TEXT); option.setTextSize(14);
            option.setButtonTintList(android.content.res.ColorStateList.valueOf(ArisaUi.CYAN));
            option.setPadding(dp(4), dp(12), dp(4), dp(12));
            options.addView(option, new RadioGroup.LayoutParams(-1, -2));
        }
        options.check(full.getId());
        body.addView(options);
        ArisaUi.gap(body, 8);
        body.addView(text(tr("Both options include other saves, previews, settings, unlocks and read history when present. Only .dat.arisa files are omitted by the second option.",
                "Keduanya menyertakan simpanan lain, preview, pengaturan, unlock, dan riwayat baca jika tersedia. Pilihan kedua hanya mengecualikan berkas .dat.arisa.",
                "どちらも他のセーブ、プレビュー、設定、解放情報、既読履歴があれば含めます。2 番目の選択肢では .dat.arisa のみ除外します。"), 13, MUTED));
        ArisaUi.LimitedScroll scroll = new ArisaUi.LimitedScroll(this); scroll.addView(body);
        settingsDialog = dialog().setTitle(tr("Export saves", "Ekspor simpanan", "セーブをエクスポート"))
                .setView(scroll)
                .setPositiveButton(tr("Export", "Ekspor", "エクスポート"),
                        (d, w) -> pickSaveExport(game, options.getCheckedRadioButtonId() == full.getId()))
                .setNegativeButton(tr("Cancel", "Batal", "キャンセル"), null).show();
    }
    private void pickSaveExport(GameLibrary.Entry game, boolean includeCompanions) {
        pickSaveExport(game, includeCompanions, null);
    }
    private void pickSaveExport(GameLibrary.Entry game, boolean includeCompanions, File previous) {
        if (game.remote && library.pcIndex(game) < 0) return;
        previousExport = previous;
        documentGame = game;
        documentLanguage = game.language;
        exportIncludeCompanions = includeCompanions;
        String safeTitle = (game.title != null && !game.title.isEmpty())
                ? game.title.replaceAll("[^a-zA-Z0-9_.-]", "_") : "Arisa32";
        String mode = includeCompanions ? "with_arisa" : "without_arisa";
        String suffix = game.language + "_saves_" + mode;
        if (game.remote) suffix = previous == null ? "saves_remote_play" : "v0.8.9_" + previous.getName() + "_saves_remote_play";
        pickDocument(EXPORT_SAVES, "application/zip", safeTitle + "_" + suffix + ".zip");
    }
    private void pickTree(int request) {
        Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE);
        intent.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION);
        try { startActivityForResult(intent, request); } catch (RuntimeException error) { notifyUser(error.getMessage()); }
    }
    private void pickDocument(int request, String mime, String filename) {
        Intent intent = new Intent(request == EXPORT_SAVES ? Intent.ACTION_CREATE_DOCUMENT : Intent.ACTION_OPEN_DOCUMENT);
        intent.setType(mime); intent.addCategory(Intent.CATEGORY_OPENABLE);
        if (filename != null) intent.putExtra(Intent.EXTRA_TITLE, filename);
        intent.addFlags(request == EXPORT_SAVES ? Intent.FLAG_GRANT_WRITE_URI_PERMISSION : Intent.FLAG_GRANT_READ_URI_PERMISSION);
        try { startActivityForResult(intent, request); } catch (RuntimeException error) { notifyUser(error.getMessage()); }
    }
    private interface FileTask { void run() throws Exception; }
    private void runFileTask(String label, FileTask task, Runnable success) {
        runFileTask(label, task, success, false);
    }
    private void runFileTask(String label, FileTask task, Runnable success, boolean cancellable) {
        runFileTask(label, task, success, cancellable, false);
    }
    private boolean rejectKirikiriFolder(File folder) {
        try {
            GameLibrary.rejectKirikiri(GameLibrary.kirikiriGame(folder));
            return false;
        } catch (GameLibrary.UnsupportedEngineException error) {
            showFileError(error);
            return true;
        }
    }
    private void showFileError(Exception error) {
        String title = tr("Operation failed", "Operasi gagal", "操作に失敗しました");
        String message = error.getMessage() == null ? error.toString() : error.getMessage();
        if (error instanceof SaveArchive.RemoteBackupMismatch mismatch) {
            message = mismatch.localTarget
                    ? tr(message, "Pulihkan cadangan ini lewat kartu Remote Play untuk game yang sama.",
                            "このゲームのリモートプレイのカードからバックアップを復元してください。")
                    : tr(message, "Pilih cadangan Remote Play yang lengkap untuk akun dan game ini.",
                    "このアカウントとゲームに一致するリモートプレイの完全なバックアップを選択してください。");
        }
        if (error instanceof GameLibrary.UnsupportedEngineException) {
            String game = ((GameLibrary.UnsupportedEngineException) error).title;
            title = tr("Unsupported game engine", "Engine game tidak didukung", "非対応のゲームエンジン");
            message = tr(message, (game.isEmpty() ? "Game ini" : game) + " menggunakan KiriKiri. Arisa32 mendukung game ADV32.",
                    (game.isEmpty() ? "このゲーム" : game) + " は吉里吉里を使用しています。Arisa32 は ADV32 のゲームに対応しています。");
        }
        dialog().setTitle(title).setMessage(message).setPositiveButton("OK", null).show();
    }
    private void runFileTask(String label, FileTask task, Runnable success, boolean cancellable, boolean determinate) {
        if (ioBusy || destroyed) return;
        stopRendering(); ioBusy = true; importCancelled = new AtomicBoolean();
        LinearLayout progBox = ArisaUi.column(this);
        progBox.setPadding(dp(24), dp(12), dp(24), dp(16));
        progressBar = determinate ? new ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal) : new ProgressBar(this);
        progressBar.setIndeterminate(!determinate);
        progressBar.setMax(100); progressBar.setProgress(0);
        progBox.addView(progressBar);
        ArisaUi.gap(progBox, 12);
        progressMessage = text(tr("Working…", "Memproses…", "処理中…"), 14, MUTED);
        progBox.addView(progressMessage);
        AlertDialog.Builder builder = dialog().setTitle(label).setView(progBox).setCancelable(false);
        if (cancellable) {
            builder.setNegativeButton(tr("Cancel", "Batal", "キャンセル"), (d, w) -> {
                importCancelled.set(true);
                if (progressMessage != null) progressMessage.setText(tr("Cancelling…", "Membatalkan…", "中止しています…"));
            });
        }
        progressDialog = builder.show();
        fileWorker.execute(() -> {
            Exception failure = null;
            try { task.run(); } catch (Exception error) { Log.e(TAG, "File operation failed", error); failure = error; }
            final Exception result = failure;
            runOnUiThread(() -> {
                ioBusy = false;
                if (destroyed) return;
                if (progressDialog != null) { progressDialog.dismiss(); progressDialog = null; progressMessage = null; progressBar = null; }
                if (result != null) showFileError(result);
                else success.run();
                if (inLibrary) showLibrary(); else startRendering();
            });
        });
    }
    private File importBase() {
        File storage = getExternalFilesDir(null); return new File(storage == null ? getFilesDir() : storage, "imports");
    }
    private void registerPath(File path, String language, GameLibrary.Entry game, boolean owned) {
        registerPath(path, language, game, owned, null);
    }
    private void registerPath(File path, String language, GameLibrary.Entry game, boolean owned, String titleHint) {
        runFileTask(tr("Checking game files", "Memeriksa berkas game", "ゲームデータを確認中"), () -> registerGame(path, language, game, owned, titleHint), () -> {});
    }
    private static boolean isSameFile(File a, File b) {
        if (a == null || b == null) return false;
        try {
            return a.getCanonicalPath().equalsIgnoreCase(b.getCanonicalPath());
        } catch (IOException e) {
            return a.getAbsolutePath().equalsIgnoreCase(b.getAbsolutePath());
        }
    }
    private void registerGame(File path, String overlayLanguage, GameLibrary.Entry target, boolean owned) throws IOException {
        registerGame(path, overlayLanguage, target, owned, null);
    }
    private String incompleteBaseMessage(String missingFile) {
        return tr("The title menu cannot load because " + missingFile + " is missing or invalid. Add the complete game's AdvData folder. Add translation patches through the game's language settings.",
                "Menu utama tidak dapat dimuat karena " + missingFile + " tidak ada atau tidak valid. Tambahkan folder AdvData dari game lengkap. Tambahkan patch terjemahan melalui pengaturan bahasa game.",
                missingFile + " がないか無効なため、タイトル画面を読み込めません。完全なゲームの AdvData フォルダーを追加してください。翻訳パッチはゲームの言語設定から追加できます。");
    }
    private void registerGame(File path, String overlayLanguage, GameLibrary.Entry target, boolean owned, String titleHint) throws IOException {
        File root = GameLibrary.dataRoot(path, overlayLanguage != null);
        if (overlayLanguage == null) {
            String dataError = GameLibrary.baseDataError(root);
            if (dataError != null) throw new IOException(incompleteBaseMessage(dataError));
        } else if (!DalSegnoProfile.isOverlayCompatible(gamePath(target), root)) {
            throw new IOException(tr("This patch belongs to a different Dal Segno edition.",
                    "Patch ini berasal dari edisi Dal Segno yang berbeda.", "このパッチは別のダルセーニョのエディション用です。"));
        } else if (!Dc3Profile.isOverlayCompatible(gamePath(target), root)) {
            throw new IOException(tr("This patch belongs to a different D.C. III edition.",
                    "Patch ini berasal dari edisi D.C. III yang berbeda.", "このパッチは別の D.C.III エディション用です。"));
        }
        if (overlayLanguage == null && probeDir(root) == null) throw new IOException("Cannot read MES/start.mes. Use the folder picker or grant storage access.");
        String fingerprint = GameLibrary.fingerprint(root);
        if (importCancelled != null && importCancelled.get()) throw new IOException("Import cancelled.");
        if (overlayLanguage != null) {
            if (overlayLanguage.equals("en")) { target.english=root.getAbsolutePath(); target.enFingerprint=fingerprint; target.enEncoding=documentLanguage; }
            else { target.indonesian=root.getAbsolutePath(); target.idFingerprint=fingerprint; target.idEncoding=documentLanguage; }
        } else {
            GameLibrary.Entry entry = library.find(fingerprint);
            if (entry == null) {
                for (GameLibrary.Entry e : library.entries) {
                    if (e.path != null && (e.path.equalsIgnoreCase(root.getAbsolutePath()) || isSameFile(new File(e.path), root))) {
                        entry = e;
                        entry.id = fingerprint;
                        break;
                    }
                }
            }
            if (entry == null) {
                entry = new GameLibrary.Entry(); entry.id=fingerprint;
                String detected = GameLibrary.detectTitle(root, entry);
                if (titleHint != null && !titleHint.isEmpty() && (detected.contains("CIRCUS") || detected.equalsIgnoreCase("AdvData"))) {
                    entry.title = titleHint;
                } else {
                    entry.title = detected;
                }
                entry.path=root.getAbsolutePath();
                library.entries.add(entry);
            } else if (owned && probeDir(new File(entry.path)) != null && !entry.path.equalsIgnoreCase(root.getAbsolutePath())) {
                SaveArchive.removeTree(path);
            } else {
                entry.path=root.getAbsolutePath();
                if (!entry.refreshDalSegnoIdentity()) refreshRegisteredTitle(entry, root, titleHint);
            }
            if (GameLibrary.isNativeEnglish(entry) && "jp".equals(entry.language)) entry.language = "en";
            GameLibrary.autoDetectOverlays(entry);
            if (GameLibrary.isNativeEnglish(entry) && "id".equals(entry.language) && entry.indonesian.isEmpty()) {
                entry.language = "en";
            }
            migrateLegacySaves(entry);
        }
        try { library.save(); }
        catch (IOException error) { library.reload(); throw error; }
    }
    private void refreshRegisteredTitle(GameLibrary.Entry entry, File root, String titleHint) {
        String detected = GameLibrary.detectTitle(root, entry);
        if (!detected.contains("CIRCUS") && !detected.equalsIgnoreCase("AdvData")) {
            entry.title = detected;
        } else if (titleHint != null && !titleHint.isEmpty()) {
            entry.title = titleHint;
        }
        entry.refreshProfile();
    }
    private void migrateLegacySaves(GameLibrary.Entry game) throws IOException {
        if (usesDcpcSaveData(game) || DalSegnoProfile.isDstEdition(game.profile().getId())) return;
        File old = new File(getFilesDir(), "saves"), marker = new File(getFilesDir(), "legacy-saves-migrated");
        if (!old.isDirectory() || marker.exists()) return;
        File dest = savesDir(game, "jp"); if (!dest.isDirectory() && !dest.mkdirs()) throw new IOException("Cannot migrate old saves.");
        File[] files = old.listFiles();
        if (files != null) for (File file : files) if (file.isFile() && file.getName().matches("(?:quicksave|slot[0-9]+)\\.dc4sav(?:\\.(?:png|txt))?")) {
            File target = new File(dest, file.getName()); if (target.exists()) continue;
            try (InputStream in = new FileInputStream(file); FileOutputStream out = new FileOutputStream(target)) {
                byte[] bytes = new byte[65536]; int n; while ((n=in.read(bytes))>=0) out.write(bytes,0,n); out.getFD().sync();
            }
        }
        try (FileOutputStream out = new FileOutputStream(marker)) { out.write(game.id.getBytes(StandardCharsets.UTF_8)); out.getFD().sync(); }
    }
    private void startFolderImport(Uri uri, String overlay, GameLibrary.Entry game, String titleHint) {
        final File folder = new File(importBase(), UUID.randomUUID().toString());
        runFileTask(tr("Importing folder", "Mengimpor folder", "フォルダーをインポート中"), () -> {
            boolean installed = false;
            try {
                new FolderImporter(getContentResolver(), uri, folder, importCancelled, (name, bytes) -> runOnUiThread(() -> {
                    if (progressMessage != null) progressMessage.setText(name + "\n" + (bytes / (1024 * 1024)) + " MiB");
                })).run(overlay == null);
                registerGame(folder, overlay, game, true, titleHint); installed = true;
            } finally { if (!installed) SaveArchive.removeTree(folder); }
        }, () -> notifyUser(tr("Folder added. Select the content language in game settings.", "Folder ditambahkan. Pilih bahasa konten di pengaturan game.", "フォルダーを追加しました。ゲーム設定で内容の言語を選べます。")), true);
    }
    @Override protected void onActivityResult(int request, int result, Intent intent) {
        super.onActivityResult(request, result, intent);
        if (cloudSaveUi != null && cloudSaveUi.handleActivityResult(request, result, intent)) return;
        if (result != RESULT_OK || intent == null || intent.getData() == null) {
            if (request == EXPORT_SAVES) previousExport = null;
            return;
        }
        Uri uri = intent.getData();
        GameLibrary.Entry game = documentGame;
        switch (request) {
            case PICK_WALLPAPER:
                handleWallpaperResult(uri);
                return;
            case PICK_GAME:
            case PICK_OVERLAY:
                handleGameFolderResult(uri, request == PICK_OVERLAY, game);
                return;
            case PICK_FONT:
                handleFontResult(uri, game);
                return;
            case EXPORT_SAVES:
            case IMPORT_SAVES:
            case IMPORT_SAVES_TREE:
                handleSaveTransferResult(request, uri, game);
                return;
            default:
                return;
        }
    }

    private void handleWallpaperResult(Uri uri) {
        runFileTask(tr("Setting wallpaper", "Menerapkan wallpaper", "壁紙を設定中"), () -> {
            File target = ArisaUi.getCustomWallpaperFile(this);
            try (InputStream in = getContentResolver().openInputStream(uri);
                 FileOutputStream out = new FileOutputStream(target)) {
                if (in == null) throw new IOException("Cannot read selected image.");
                byte[] buf = new byte[65536];
                int n;
                while ((n = in.read(buf)) >= 0) out.write(buf, 0, n);
                out.getFD().sync();
            }
            ArisaUi.reloadWallpaper(this);
        }, () -> {
            notifyUser(tr("Custom wallpaper applied.", "Wallpaper baru berhasil diterapkan.", "カスタム壁紙を適用しました。"));
            if (inLibrary) showLibrary();
        });
    }

    private void handleGameFolderResult(Uri uri, boolean isOverlay, GameLibrary.Entry game) {
        if (isOverlay && game != null && game.remote) return;
        String overlay = isOverlay ? pendingOverlayLanguage : null;
        if (overlay != null && game == null) {
            notifyUser("Select the game again before importing a pack.");
            return;
        }
        String titleHint = pendingTitleHint;
        pendingTitleHint = null;

        File direct = resolveUriToDirectPath(uri);
        File validDirect;
        try {
            validDirect = resolveDirectGameDir(direct, overlay != null);
        } catch (GameLibrary.UnsupportedEngineException error) {
            showFileError(error);
            return;
        }
        if (validDirect != null) {
            showDirectOrCopyDialog(uri, validDirect, overlay, game, titleHint);
            return;
        }

        Runnable offerCopy = () -> showCopyFolderDialog(uri, overlay, game, titleHint);
        if (direct == null && !isOverlay && DocumentsContract.isTreeUri(uri)) {
            runFileTask(tr("Checking game folder", "Memeriksa folder game", "ゲームフォルダーを確認中"),
                    () -> checkTreeKirikiriName(uri), offerCopy);
            return;
        }
        offerCopy.run();
    }

    private File resolveDirectGameDir(File direct, boolean allowOverlay) throws GameLibrary.UnsupportedEngineException {
        if (direct == null) return null;
        try {
            return probeDir(GameLibrary.dataRoot(direct, allowOverlay));
        } catch (GameLibrary.UnsupportedEngineException error) {
            throw error;
        } catch (IOException ignored) {
            return null;
        }
    }

    private void showDirectOrCopyDialog(Uri uri, File chosenDirect, String overlay, GameLibrary.Entry game, String titleHint) {
        settingsDialog = dialog().setTitle(tr("Play Directly or Copy?", "Mainkan Langsung atau Salin?", "直接起動かコピーか"))
                .setMessage(tr(
                        "Direct playback is supported! You can play instantly from storage without copying files, saving storage space.\n\nPath: " + chosenDirect.getAbsolutePath(),
                        "Pemutaran langsung didukung! Anda dapat langsung memainkannya dari penyimpanan tanpa perlu menyalin berkas, menghemat ruang penyimpanan.\n\nJalur: " + chosenDirect.getAbsolutePath(),
                        "ストレージ上のデータから直接起動できます！本体ストレージにコピーせず、すぐにプレイできます。\n\nパス: " + chosenDirect.getAbsolutePath()))
                .setPositiveButton(tr("Play Directly (Fast)", "Mainkan Langsung (Cepat)", "直接プレイ（高速）"),
                        (d, w) -> registerPath(chosenDirect, overlay, game, false, titleHint))
                .setNegativeButton(tr("Copy to App Storage", "Salin ke Penyimpanan Aplikasi", "アプリ領域にコピー"),
                        (d, w) -> startFolderImport(uri, overlay, game, titleHint))
                .setNeutralButton(tr("Cancel", "Batal", "キャンセル"), null)
                .show();
    }

    private void showCopyFolderDialog(Uri uri, String overlay, GameLibrary.Entry game, String titleHint) {
        settingsDialog = dialog().setTitle(tr("Copy folder to app storage?", "Salin folder ke penyimpanan aplikasi?", "アプリ領域にコピーしますか？"))
                .setMessage(tr(
                        "This folder cannot currently be read directly. Copying the game or patch may use several GB. For direct playback, enable storage access and choose a local folder again.",
                        "Folder ini belum dapat dibaca langsung. Menyalin game atau patch dapat memakai beberapa GB. Untuk pemutaran langsung, aktifkan akses penyimpanan lalu pilih kembali folder lokal.",
                        "このフォルダーを現在直接読み取れません。ゲームやパッチのコピーには数 GB 必要な場合があります。直接起動するにはストレージ権限を許可し、ローカルフォルダーを選び直してください。"))
                .setPositiveButton(tr("Copy to App Storage", "Salin ke Penyimpanan Aplikasi", "アプリ領域にコピー"),
                        (d, w) -> startFolderImport(uri, overlay, game, titleHint))
                .setNeutralButton(tr("Storage access", "Akses penyimpanan", "ストレージ権限"),
                        (d, w) -> ensureStorageAccess())
                .setNegativeButton(tr("Cancel", "Batal", "キャンセル"), null)
                .show();
    }

    private void checkTreeKirikiriName(Uri uri) throws GameLibrary.UnsupportedEngineException {
        Uri document = DocumentsContract.buildDocumentUriUsingTree(uri, DocumentsContract.getTreeDocumentId(uri));
        String name;
        try (android.database.Cursor cursor = getContentResolver().query(document,
                new String[]{DocumentsContract.Document.COLUMN_DISPLAY_NAME}, null, null, null)) {
            name = cursor != null && cursor.moveToFirst() ? cursor.getString(0) : null;
        } catch (UnsupportedOperationException | IllegalArgumentException ignored) {
            return;
        }
        if (name != null) GameLibrary.rejectKirikiri(org.dc4engine.profile.Dc4Profile.kirikiriTitle(name));
    }

    private void handleFontResult(Uri uri, GameLibrary.Entry game) {
        if (game == null || game.remote) {
            notifyUser("Select the game again before importing or exporting.");
            return;
        }
        runFileTask(tr("Importing font", "Mengimpor font", "フォントを追加中"), () -> importFont(uri, game),
                () -> notifyUser(tr("Font imported. Reopen the game to apply it.", "Font diimpor. Buka ulang game untuk menerapkannya.", "フォントを追加しました。ゲームを再起動すると適用されます。")), true);
    }

    private void handleSaveTransferResult(int request, Uri uri, GameLibrary.Entry game) {
        File previous = request == EXPORT_SAVES ? previousExport : null;
        previousExport = null;
        if (game == null || (game.remote && (library.pcIndex(game) < 0
                || request == IMPORT_SAVES_TREE || bridge == null || !bridge.accountCurrent()))) {
            notifyUser(tr("Select the game again before importing or exporting.",
                    "Pilih kembali game sebelum mengimpor atau mengekspor.", "インポートまたはエクスポートの前にゲームを選び直してください。"));
            return;
        }
        String language = documentLanguage;
        String content = game.contentId();
        boolean includeCompanions = exportIncludeCompanions;
        boolean exporting = request == EXPORT_SAVES;
        if (previous != null && (!game.remote || !privateSaveRoot(game).equals(previous.getParentFile()))) return;
        String mode = exportModeName(includeCompanions);
        String label = exporting
                ? tr("Exporting saves", "Mengekspor simpanan", "セーブをエクスポート中")
                : tr("Transferring saves", "Memindahkan simpanan", "セーブを転送中");
        runFileTask(label, () -> executeSaveTransfer(request, uri, previous == null ? savesDir(game, language) : previous,
                        game, content, includeCompanions, mode),
                () -> finishSaveTransfer(exporting, mode), false, exporting);
        if (exporting && progressMessage != null) {
            progressMessage.setText(mode + "\n" + tr("Preparing archive…", "Menyiapkan arsip…", "アーカイブを準備中…"));
        }
    }

    private void executeSaveTransfer(int request, Uri uri, File saves, GameLibrary.Entry game, String content,
                                     boolean includeCompanions, String mode) throws IOException {
        try (SaveFileAccess.Lease ignored = SaveFileAccess.acquireForPausedGame(saves, this)) {
            executeSaveTransferLocked(request, uri, saves, game, content, includeCompanions, mode);
        }
    }

    private void executeSaveTransferLocked(int request, Uri uri, File saves, GameLibrary.Entry game, String content,
                                           boolean includeCompanions, String mode) throws IOException {
        GameProfile profile = game.profile();
        if (request == EXPORT_SAVES) {
            try (java.io.OutputStream out = getContentResolver().openOutputStream(uri, "wt")) {
                if (out == null) throw new IOException("Cannot create archive.");
                SaveArchive.write(out, saves, game.id, content, includeCompanions, (name, completed, total) -> runOnUiThread(() -> {
                    if (destroyed || progressMessage == null || progressBar == null) return;
                    int percent = (int) (completed * 100L / total);
                    progressBar.setProgress(percent);
                    progressMessage.setText(mode + "\n" + percent + "% · " + completed + "/" + total
                            + tr(" files", " berkas", " ファイル") + (name != null ? "\n" + name : ""));
                }), profile);
            }
            return;
        }
        if (request == IMPORT_SAVES_TREE) {
            SaveArchive.importTree(getContentResolver(), uri, resolveUriToDirectPath(uri), saves, profile);
            return;
        }
        try (InputStream in = getContentResolver().openInputStream(uri)) {
            if (in == null) throw new IOException("Cannot read archive.");
            SaveArchive.readForProfile(in, saves, game.id, content, profile);
        }
    }

    private void finishSaveTransfer(boolean exporting, String mode) {
        if (initialized && !inLibrary && selected != null) {
            refreshSlots();
            dc4Configure(activeSaveDir.getAbsolutePath(), selected.overlay(), selected.encoding(), effectiveFont(selected), selected.language);
            dc4ConfigureDisplay(selected.fontSize, selected.visualEffectLevel);
        }
        if (exporting) {
            settingsDialog = dialog().setTitle(tr("Export complete", "Ekspor selesai", "エクスポート完了"))
                    .setMessage(mode + "\n\n" + tr("The save archive has been saved to the selected location.",
                            "Arsip simpanan sudah disimpan di lokasi yang dipilih.", "選択した場所にセーブアーカイブを保存しました。"))
                    .setPositiveButton("OK", null).show();
            return;
        }
        notifyUser(tr("Save transfer complete.", "Pemindahan simpanan selesai.", "セーブの転送が完了しました。"));
    }
    private void importFont(Uri uri, GameLibrary.Entry game) throws IOException {
        File root = new File(getFilesDir(), "fonts"); if (!root.isDirectory() && !root.mkdirs()) throw new IOException("Cannot create font folder.");
        String name = "font.ttf";
        try (android.database.Cursor cursor = getContentResolver().query(uri, new String[]{android.provider.OpenableColumns.DISPLAY_NAME}, null, null, null)) {
            if (cursor != null && cursor.moveToFirst()) name=cursor.getString(0);
        }
        if(name==null)name="font.ttf"; name=name.replaceAll("[^\\p{L}\\p{N}._ -]", "_");
        if(name.length()>80)name=name.substring(name.length()-80); if(name.isEmpty())name="font.ttf";
        File temp = new File(root, UUID.randomUUID() + ".tmp"); boolean done=false;
        try {
            try (InputStream in=getContentResolver().openInputStream(uri); FileOutputStream out=new FileOutputStream(temp)) {
                if(in==null)throw new IOException("Cannot read font."); byte[] bytes=new byte[65536]; int n; long total=0;
                while((n=in.read(bytes))>=0){ total+=n; if(total>32*1024*1024 || importCancelled.get())throw new IOException("Font exceeds 32 MiB or import cancelled."); out.write(bytes,0,n); }
                out.getFD().sync();
            }
            byte[] signature=new byte[4]; try(InputStream in=new FileInputStream(temp)){if(in.read(signature)!=4)throw new IOException("Incomplete font.");}
            String magic=new String(signature, StandardCharsets.ISO_8859_1);
            if(!(signature[0]==0&&signature[1]==1&&signature[2]==0&&signature[3]==0)&&!magic.equals("OTTO")&&!magic.equals("ttcf")&&!magic.equals("true"))throw new IOException("Choose a TrueType or OpenType font.");
            try { Typeface.createFromFile(temp); } catch(RuntimeException error){throw new IOException("Android could not read this font.",error);}
            File target=new File(root, name); if(target.exists())target=new File(root, UUID.randomUUID().toString().substring(0,8)+"-"+name);
            if(!temp.renameTo(target))throw new IOException("Cannot install font.");
            game.font=target.getAbsolutePath(); library.save(); done=true;
        } finally {if(!done)temp.delete();}
    }

    // -------------------------------------------------------------- lifecycle

    @Override protected void onSaveInstanceState(Bundle state) {
        super.onSaveInstanceState(state);
        if (documentGame != null) state.putString("documentGameId", documentGame.id);
        state.putString("documentLanguage", documentLanguage);
        state.putBoolean("exportIncludeCompanions", exportIncludeCompanions);
    }

    @Override public void surfaceCreated(SurfaceHolder holder) {
        if (surface == null || holder != surface.getHolder()) return;
        canvasOnlySurface = Build.VERSION.SDK_INT >= 33;
        surfaceReady = true;
        startRendering();
    }

    @Override public void surfaceChanged(SurfaceHolder holder, int format, int width, int height) {
        if (surface != null && holder == surface.getHolder()) updateViewport();
    }

    @Override public void surfaceDestroyed(SurfaceHolder holder) {
        if (surface == null || holder != surface.getHolder()) return;
        surfaceReady = false;
        stopRendering();
    }

    @Override protected void onResume() {
        super.onResume();
        resumed = true;
        cursorWindowFocused = hasWindowFocus();
        applyFullscreen();
        if (updateUi != null) updateUi.resume();
        if (library != null && library.pcConnected() && bridge != null && !bridge.accountCurrent()) {
            bridgeDisconnected(bridge, true);
        }
        if (bridge != null && library != null && library.pcConnected()) bridge.checkConnection();
        if (inLibrary && cloudSaveUi != null) cloudSaveUi.onLibraryResumed();
        if (navigation != null) navigation.setActive(hasWindowFocus());
        if (moviePlaying) {
            if (movieMediaPlayer != null) {
                try { movieMediaPlayer.start(); } catch (Throwable ignored) {}
            }
        }
        startRendering();
    }

    @Override public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        cursorWindowFocused = hasFocus;
        if (hasFocus) applyFullscreen();
        if (navigation != null) navigation.setActive(resumed && hasFocus);
        updateCursorActivity();
        if (!hasFocus) {
            activePointerId = -1;
            touches.offer(new Touch(MotionEvent.ACTION_CANCEL, -1, -1));
        }
    }

    @Override public void onBackPressed() {
        if (ioBusy) return;
        if (cursorOverlay != null) cursorOverlay.cancelGesture();
        if (moviePlaying) {
            stopMovie();
            return;
        }
        if (inLibrary) super.onBackPressed();
        else if (hasNativeSidebar())
            menuCommands.add(this::backOrSidemenu);
        else menuCommands.add(() -> {
            if (!dc4CancelConfirmation() && !closeGalleryPreview()) runOnUiThread(this::showExtras);
        });
    }

    @Override protected void onPause() {
        resumed = false;
        if (dcpcNameDialog != null) dcpcNameDialog.dismiss();
        if (updateUi != null) updateUi.pause();
        if (navigation != null) navigation.setActive(false);
        autoMode = false;
        skipMode = false;
        backlogOpen = false;
        slotMenuOpen = false;
        if (moviePlaying) {
            if (movieMediaPlayer != null) {
                try { movieMediaPlayer.pause(); } catch (Throwable ignored) {}
            }
        }
        stopRendering();
        if (retainSession && initialized && dc4SaveLoadAllowed() && !inLibrary && selected != null && !selected.remote && pauseCheckpoint != null
                && new File(pauseCheckpoint).isFile()) {
            preferences.edit().putString("pausedGame", selected.id)
                    .putString("pausedLanguage", selected.language).commit();
        } else {
            preferences.edit().remove("pausedGame").remove("pausedLanguage").commit();
        }
        super.onPause();
    }

    // Below Android 11 the runtime permission dialog returns here, not through
    // onResume; retry resolution so a grant starts the scene immediately.
    @Override public void onRequestPermissionsResult(
            int requestCode, String[] permissions, int[] grantResults) {
        if (requestCode == 1 && grantResults.length > 0 &&
                grantResults[0] == PackageManager.PERMISSION_GRANTED)
            showPathEntry();
    }

    @Override protected void onDestroy() {
        if (updateUi != null) updateUi.destroy();
        if (cloudSaveUi != null) cloudSaveUi.dispose();
        if (updateOffer != null) updateOffer.dismiss();
        if (navigation != null) navigation.dispose();
        if (bridge != null) bridge.endPlayback();
        stopRendering();
        stopMovie();
        if (initialized) dc4Quit();
        SaveFileAccess.endGame(this);
        closeBridge();
        initialized = false;
        destroyed = true;
        if (importCancelled != null) importCancelled.set(true);
        fileWorker.shutdownNow();
        if (progressDialog != null) progressDialog.dismiss();
        if (settingsDialog != null) settingsDialog.dismiss();
        super.onDestroy();
    }

    static boolean isVersionNewer(String remoteTag, String localVersion) {
        if (remoteTag == null || localVersion == null) return false;
        String cleanRemote = remoteTag.trim();
        if (cleanRemote.startsWith("v") || cleanRemote.startsWith("V")) {
            cleanRemote = cleanRemote.substring(1);
        }
        String cleanLocal = localVersion.trim();
        if (cleanLocal.startsWith("v") || cleanLocal.startsWith("V")) {
            cleanLocal = cleanLocal.substring(1);
        }
        int dashRemote = cleanRemote.indexOf('-');
        if (dashRemote > 0) cleanRemote = cleanRemote.substring(0, dashRemote);
        int dashLocal = cleanLocal.indexOf('-');
        if (dashLocal > 0) cleanLocal = cleanLocal.substring(0, dashLocal);

        String[] rParts = cleanRemote.split("\\.");
        String[] lParts = cleanLocal.split("\\.");
        int length = Math.max(rParts.length, lParts.length);
        for (int i = 0; i < length; i++) {
            int r = 0, l = 0;
            if (i < rParts.length) {
                try { r = Integer.parseInt(rParts[i].replaceAll("[^0-9]", "")); } catch (Exception ignored) {}
            }
            if (i < lParts.length) {
                try { l = Integer.parseInt(lParts[i].replaceAll("[^0-9]", "")); } catch (Exception ignored) {}
            }
            if (r > l) return true;
            if (r < l) return false;
        }
        return false;
    }

    @Override protected void onNewIntent(Intent intent) {
        super.onNewIntent(intent);
        if (ACTION_UPDATE.equals(intent.getAction())) checkForUpdates(true);
    }

    private void checkForUpdates(boolean manual) {
        if (updateUi != null && updateUi.showIfBusy()) return;
        if (checkingUpdate || (updateOffer != null && updateOffer.isShowing())) return;
        if (!manual && updateCheckedThisSession) return;
        checkingUpdate = true;
        final String notesLanguage = ReleaseNotes.language(uiLanguage);
        if (manual) {
            notifyUser(tr("Checking for updates...", "Memeriksa pembaruan...", "更新を確認中..."));
        }
        new Thread(() -> {
            try {
                JSONObject release = new JSONObject(readUpdateText(
                        "https://api.github.com/repos/SakuraSymphonyReTranslation/arisa32/releases/latest",
                        "application/vnd.github.v3+json"));
                String tagName = release.optString("tag_name", "");
                String htmlUrl = release.optString("html_url", "https://github.com/SakuraSymphonyReTranslation/arisa32/releases");

                JSONObject apkAsset = null;
                JSONArray assets = release.optJSONArray("assets");
                if (assets != null) {
                    String[] assetNames = new String[assets.length()];
                    for (int i = 0; i < assets.length(); i++) {
                        assetNames[i] = assets.getJSONObject(i).optString("name", "");
                    }
                    int assetIndex = UpdateAssetSelection.chooseIndex(assetNames, Build.SUPPORTED_ABIS, Build.VERSION.SDK_INT);
                    if (assetIndex >= 0) apkAsset = assets.getJSONObject(assetIndex);
                }
                final AppUpdate.Asset download = new AppUpdate.Asset(tagName,
                        apkAsset == null ? null : apkAsset.optString("browser_download_url", null),
                        apkAsset == null ? null : apkAsset.optString("url", null),
                        apkAsset == null ? 0 : apkAsset.optLong("size", 0),
                        apkAsset == null || apkAsset.isNull("digest") ? null : apkAsset.optString("digest", null));

                boolean isNewer = isVersionNewer(tagName, BuildConfig.VERSION_NAME);
                ReleaseNotes.Content fetchedNotes = null;
                String notesUrl = ReleaseNotes.url(tagName, notesLanguage);
                if (isNewer && notesUrl != null) {
                    try {
                        fetchedNotes = ReleaseNotes.parse(readUpdateText(notesUrl, "text/plain"), "Arisa32 " + tagName);
                    } catch (IOException e) {
                        Log.w(TAG, "Release notes unavailable for " + tagName + " (" + notesLanguage + ")", e);
                    }
                }
                final ReleaseNotes.Content notes = fetchedNotes;

                runOnUiThread(() -> {
                    checkingUpdate = false;
                    if (destroyed || isFinishing()) return;
                    if (!notesLanguage.equals(ReleaseNotes.language(uiLanguage))) {
                        checkForUpdates(manual);
                        return;
                    }
                    updateCheckedThisSession = true;
                    if (isNewer) {
                        String releaseName = notes == null ? "Arisa32 " + tagName : notes.title;
                        String body = notes == null ? tr(
                                "Release notes could not be loaded. Tap View Release to read them online.",
                                "Catatan rilis belum dapat dimuat. Ketuk Lihat Rilis untuk membacanya secara online.",
                                "リリースノートを読み込めませんでした。「リリースを見る」からオンラインで確認できます。") : notes.body;
                        Toast.makeText(Arisa32Activity.this,
                                tr("New update available: " + tagName,
                                   "Pembaruan baru tersedia: " + tagName,
                                   "新しいアップデートがあります: " + tagName),
                                Toast.LENGTH_LONG).show();
                        showSystemNotification(tagName, releaseName, body);
                        if (!updateUi.showIfBusy()) showUpdateDialog(tagName, releaseName, body, download, htmlUrl);
                    } else if (manual) {
                        notifyUser(tr("Arisa32 is up to date (v" + BuildConfig.VERSION_NAME + ").",
                                "Arisa32 sudah versi terbaru (v" + BuildConfig.VERSION_NAME + ").",
                                "Arisa32 は最新バージョンです (v" + BuildConfig.VERSION_NAME + ")。"));
                    }
                });
            } catch (Exception e) {
                Log.e(TAG, "check update failed", e);
                runOnUiThread(() -> {
                    checkingUpdate = false;
                    if (manual && !destroyed && !isFinishing()) notifyUser(tr("Update check error: " + e.getMessage(),
                            "Gagal cek pembaruan: " + e.getMessage(),
                            "更新確認エラー: " + e.getMessage()));
                });
            }
        }, "Arisa32-Updates").start();
    }

    private static String readUpdateText(String address, String accept) throws IOException {
        HttpURLConnection conn = (HttpURLConnection) new URL(address).openConnection();
        try {
            conn.setRequestProperty("User-Agent", "Arisa32-App/" + BuildConfig.VERSION_NAME);
            conn.setRequestProperty("Accept", accept);
            conn.setConnectTimeout(8000);
            conn.setReadTimeout(8000);
            int code = conn.getResponseCode();
            if (code != HttpURLConnection.HTTP_OK) throw new IOException("HTTP " + code);
            try (BufferedReader reader = new BufferedReader(new InputStreamReader(conn.getInputStream(), StandardCharsets.UTF_8))) {
                StringBuilder text = new StringBuilder();
                String line;
                while ((line = reader.readLine()) != null) text.append(line).append('\n');
                return text.toString();
            }
        } finally {
            conn.disconnect();
        }
    }

    private AlertDialog showUpdateDialog(String tag, String name, String body, AppUpdate.Asset download, String releaseUrl) {
        if (updateOffer != null) updateOffer.dismiss();
        LinearLayout content = ArisaUi.column(this);
        content.setPadding(dp(20), dp(4), dp(20), dp(12));
        content.addView(ArisaUi.badge(this, tag));
        ArisaUi.gap(content, 6);
        TextView titleView = text(name, 18, ArisaUi.TEXT);
        titleView.setTypeface(Typeface.create("sans-serif-bold", Typeface.BOLD));
        content.addView(titleView);
        ArisaUi.gap(content, 8);

        String changelog = body == null || body.trim().isEmpty()
                ? tr("No release notes were provided for this version.",
                     "Tidak ada catatan rilis untuk versi ini.", "このバージョンのリリースノートはありません。")
                : body.trim();
        TextView bodyView = text(changelog, 14, ArisaUi.MUTED);
        content.addView(bodyView);
        ArisaUi.LimitedScroll scroll = new ArisaUi.LimitedScroll(this);
        scroll.setFillViewport(true);
        scroll.setVerticalScrollBarEnabled(true);
        scroll.setScrollbarFadingEnabled(false);
        scroll.addView(content, new ScrollView.LayoutParams(-1, -2));

        updateOffer = dialog().setTitle(tr("New Version Available", "Versi Baru Tersedia", "新しいバージョンが利用可能です"))
                .setView(scroll)
                .setPositiveButton(tr("Update now", "Perbarui", "更新する"), (d, w) -> updateUi.start(download))
                .setNeutralButton(tr("View Release", "Lihat Rilis", "リリースを見る"), (d, w) -> {
                    try {
                        startActivity(new Intent(Intent.ACTION_VIEW, Uri.parse(releaseUrl)));
                    } catch (Exception ignored) {}
                })
                .setNegativeButton(tr("Later", "Nanti", "後で"), null)
                .show();
        return updateOffer;
    }


    private void showSystemNotification(String tag, String name, String body) {
        try {
            NotificationManager nm = (NotificationManager) getSystemService(Context.NOTIFICATION_SERVICE);
            if (nm == null) return;
            String channelId = "arisa_updates";
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
                NotificationChannel channel = new NotificationChannel(
                    channelId,
                    "Arisa32 Updates",
                    NotificationManager.IMPORTANCE_DEFAULT
                );
                channel.setDescription("Notifications for new Arisa32 releases");
                nm.createNotificationChannel(channel);
            }
            Intent intent = new Intent(this, Arisa32Activity.class).setAction(ACTION_UPDATE)
                    .addFlags(Intent.FLAG_ACTIVITY_CLEAR_TOP | Intent.FLAG_ACTIVITY_SINGLE_TOP);
            PendingIntent pi = PendingIntent.getActivity(
                this, 0, intent,
                Build.VERSION.SDK_INT >= Build.VERSION_CODES.M ? PendingIntent.FLAG_IMMUTABLE : 0
            );
            Notification.Builder builder;
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
                builder = new Notification.Builder(this, channelId);
            } else {
                builder = new Notification.Builder(this);
            }
            builder.setSmallIcon(R.mipmap.ic_launcher)
                   .setContentTitle(tr("Arisa32 Update Available: " + tag, "Pembaruan Arisa32 Tersedia: " + tag, "Arisa32 アップデート: " + tag))
                   .setContentText(name)
                   .setContentIntent(pi)
                   .setAutoCancel(true);
            if (body != null && !body.isEmpty()) {
                builder.setStyle(new Notification.BigTextStyle().bigText(body));
            }
            nm.notify(1001, builder.build());
        } catch (Throwable t) {
            Log.w(TAG, "Could not show system notification: " + t.getMessage());
        }
    }

}
