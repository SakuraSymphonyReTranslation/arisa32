package org.dc4engine;

import android.app.Activity;
import android.content.Context;
import android.graphics.Color;
import android.graphics.Matrix;
import android.graphics.SurfaceTexture;
import android.media.AudioAttributes;
import android.media.AudioFocusRequest;
import android.media.AudioManager;
import android.media.MediaPlayer;
import android.os.Build;
import android.os.SystemClock;
import android.util.Log;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.Surface;
import android.view.TextureView;
import android.view.View;
import android.widget.FrameLayout;
import java.io.File;
import java.io.FileInputStream;
import java.util.Locale;

final class MoviePlaybackController {
    private static final String TAG = "arisa32";

    interface Host {
        boolean destroyed();
        FrameLayout gameLayout();
        View pingMeter();
        boolean stretchToScreen();
        void updateCursorActivity();
        boolean hasRenderThread();
        void queueMovieCompleted();
        void movieCompleted();
    }

    private final Activity activity;
    private final Host host;
    private FrameLayout movieContainer;
    private TextureView movieTextureView;
    private Surface movieSurface;
    private MediaPlayer movieMediaPlayer;
    private FileInputStream movieFis;
    private volatile boolean moviePlaying = false;
    private long movieStartTime = 0;

    MoviePlaybackController(Activity activity, Host host) {
        this.activity = activity;
        this.host = host;
    }

    boolean isPlaying() {
        return moviePlaying;
    }

    void updateViewport() {
        if (movieMediaPlayer != null)
            adjustTextureViewAspectRatio(movieMediaPlayer.getVideoWidth(), movieMediaPlayer.getVideoHeight());
    }

    void resume() {
        if (moviePlaying) {
            if (movieMediaPlayer != null) {
                try { movieMediaPlayer.start(); } catch (Throwable ignored) {}
            }
        }
    }

    void pause() {
        if (moviePlaying) {
            if (movieMediaPlayer != null) {
                try { movieMediaPlayer.pause(); } catch (Throwable ignored) {}
            }
        }
    }

    private boolean isKotoriSongMovie(String path) {
        if (path == null) return false;
        String lower = path.toLowerCase(Locale.ROOT);
        return lower.contains("kotori_uta01") || lower.contains("kotori_uta02");
    }

    void playMovie(final String path, final float gain) {
        activity.runOnUiThread(() -> {
            if (host.destroyed() || host.gameLayout() == null) {
                host.movieCompleted();
                return;
            }
            stopMovie();

            final File file = new File(path);
            if (!file.exists()) {
                Log.e(TAG, "Movie file not found: " + path);
                host.movieCompleted();
                return;
            }

            moviePlaying = true;
            host.updateCursorActivity();
            movieStartTime = SystemClock.uptimeMillis();

            if (!isKotoriSongMovie(path)) {
                try {
                    AudioManager am = (AudioManager) activity.getSystemService(Context.AUDIO_SERVICE);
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

            movieContainer = new FrameLayout(activity);
            movieContainer.setBackgroundColor(Color.BLACK);

            host.gameLayout().addView(movieContainer, new FrameLayout.LayoutParams(
                    FrameLayout.LayoutParams.MATCH_PARENT,
                    FrameLayout.LayoutParams.MATCH_PARENT));
            movieContainer.bringToFront();
            if (host.pingMeter() != null) host.pingMeter().bringToFront();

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

        if (host.stretchToScreen()) {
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
        movieTextureView = new TextureView(activity);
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

    void stopMovie() {
        activity.runOnUiThread(this::onMovieFinished);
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
        host.updateCursorActivity();
        releaseMoviePlayer();
        if (movieContainer != null) {
            movieContainer.setVisibility(View.GONE);
            try { host.gameLayout().removeView(movieContainer); } catch (Throwable ignored) {}
            movieContainer = null;
        }
        movieTextureView = null;
        if (host.hasRenderThread()) {
            host.queueMovieCompleted();
        } else {
            host.movieCompleted();
        }
    }

}
