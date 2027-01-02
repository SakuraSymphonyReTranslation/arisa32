package org.dc4engine;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertNull;
import static org.junit.Assert.assertTrue;
import static org.junit.Assert.fail;

import android.view.View;
import android.widget.FrameLayout;
import java.io.FileInputStream;
import java.io.IOException;
import java.lang.reflect.Field;
import java.lang.reflect.Method;
import java.lang.reflect.Modifier;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import java.util.Locale;
import org.junit.Test;

public final class MoviePlaybackControllerTest {
    private static final class Host implements MoviePlaybackController.Host {
        final List<String> events = new ArrayList<>();
        MoviePlaybackController controller;
        boolean rendering;
        Runnable pending;

        @Override public boolean destroyed() { return false; }
        @Override public FrameLayout gameLayout() { return null; }
        @Override public View pingMeter() { return null; }
        @Override public boolean stretchToScreen() { return false; }
        @Override public boolean hasRenderThread() { return rendering; }
        @Override public void updateCursorActivity() {
            assertFalse(controller.isPlaying());
            events.add("cursor");
        }
        @Override public void queueMovieCompleted() {
            events.add("queue");
            pending = this::movieCompleted;
        }
        @Override public void movieCompleted() { events.add("completed"); }
    }

    @Test
    public void constructionDoesNotAccessAndroidOrHost() {
        MoviePlaybackController controller = new MoviePlaybackController(null, null);
        assertFalse(controller.isPlaying());
    }

    @Test
    public void playingFlagRemainsVolatileAndInstanceOwned() throws Exception {
        Field playing = MoviePlaybackController.class.getDeclaredField("moviePlaying");
        assertEquals(boolean.class, playing.getType());
        assertTrue(Modifier.isVolatile(playing.getModifiers()));
        assertFalse(Modifier.isStatic(playing.getModifiers()));
    }

    @Test
    public void kotoriAudioFocusExemptionKeepsRootLocaleMatching() throws Exception {
        MoviePlaybackController controller = new MoviePlaybackController(null, null);
        Method match = method("isKotoriSongMovie", String.class);
        Locale before = Locale.getDefault();
        try {
            Locale.setDefault(Locale.forLanguageTag("tr-TR"));
            assertTrue((Boolean) match.invoke(controller, "C:/MOVIE/KOTORI_UTA01.wmv"));
            assertTrue((Boolean) match.invoke(controller, "kotori_uta02.mpg"));
            assertFalse((Boolean) match.invoke(controller, "opening.wmv"));
            assertFalse((Boolean) match.invoke(controller, new Object[]{null}));
        } finally {
            Locale.setDefault(before);
        }
    }

    @Test
    public void idleLifecycleDoesNotAccessAndroidOrHost() {
        MoviePlaybackController controller = new MoviePlaybackController(null, null);
        controller.pause();
        controller.resume();
        controller.updateViewport();
        assertFalse(controller.isPlaying());
    }

    @Test
    public void lifecycleBeforePlayerCreationKeepsPlayingState() throws Exception {
        MoviePlaybackController controller = new MoviePlaybackController(null, null);
        set(controller, "moviePlaying", true);
        controller.pause();
        controller.resume();
        controller.updateViewport();
        assertTrue(controller.isPlaying());
    }

    @Test
    public void aspectRatioWithoutTextureReturnsBeforeReadingHost() throws Exception {
        MoviePlaybackController controller = new MoviePlaybackController(null, null);
        Method adjust = method("adjustTextureViewAspectRatio", int.class, int.class);
        adjust.invoke(controller, 0, 480);
        adjust.invoke(controller, 640, -1);
        adjust.invoke(controller, 640, 480);
    }

    @Test
    public void idleCompletionIsIdempotentWithoutHost() throws Exception {
        MoviePlaybackController controller = new MoviePlaybackController(null, null);
        method("onMovieFinished").invoke(controller);
        method("onMovieFinished").invoke(controller);
        assertFalse(controller.isPlaying());
    }

    @Test
    public void completionWithoutRendererClearsStateBeforeCursorAndCallback() throws Exception {
        Host host = new Host();
        MoviePlaybackController controller = new MoviePlaybackController(null, host);
        host.controller = controller;
        set(controller, "moviePlaying", true);
        method("onMovieFinished").invoke(controller);
        method("onMovieFinished").invoke(controller);
        assertFalse(controller.isPlaying());
        assertEquals(Arrays.asList("cursor", "completed"), host.events);
        assertNull(host.pending);
    }

    @Test
    public void completionWithRendererQueuesCallbackOnce() throws Exception {
        Host host = new Host();
        MoviePlaybackController controller = new MoviePlaybackController(null, host);
        host.controller = controller;
        host.rendering = true;
        set(controller, "moviePlaying", true);
        method("onMovieFinished").invoke(controller);
        method("onMovieFinished").invoke(controller);
        assertEquals(Arrays.asList("cursor", "queue"), host.events);
        host.pending.run();
        assertEquals(Arrays.asList("cursor", "queue", "completed"), host.events);
    }

    @Test
    public void releaseClosesFileDescriptorAndCanBeRepeated() throws Exception {
        Path file = Files.createTempFile("arisa32-movie-controller-test-", ".bin");
        try (FileInputStream input = new FileInputStream(file.toFile())) {
            MoviePlaybackController controller = new MoviePlaybackController(null, null);
            set(controller, "movieFis", input);
            method("releaseMoviePlayer").invoke(controller);
            method("releaseMoviePlayer").invoke(controller);
            Field field = MoviePlaybackController.class.getDeclaredField("movieFis");
            field.setAccessible(true);
            assertNull(field.get(controller));
            try {
                input.read();
                fail("Expected closed movie file descriptor");
            } catch (IOException expected) {
                assertFalse(input.getFD().valid());
            }
        } finally {
            Files.deleteIfExists(file);
        }
    }

    @Test
    public void jniEntryPointsStayOnActivityWithoutNewNativeMethods() throws Exception {
        Class<?> activity = Class.forName("org.dc4engine.Arisa32Activity", false, getClass().getClassLoader());
        Method play = activity.getDeclaredMethod("playMovie", String.class, float.class);
        Method stop = activity.getDeclaredMethod("stopMovie");
        Method completed = activity.getDeclaredMethod("dc4MovieCompleted");
        for (Method entry : new Method[]{play, stop}) {
            assertTrue(Modifier.isPublic(entry.getModifiers()));
            assertFalse(Modifier.isStatic(entry.getModifiers()));
            assertEquals(void.class, entry.getReturnType());
        }
        assertTrue(Modifier.isPrivate(completed.getModifiers()));
        assertTrue(Modifier.isNative(completed.getModifiers()));
        assertEquals(void.class, completed.getReturnType());
        for (Method entry : MoviePlaybackController.class.getDeclaredMethods()) {
            assertFalse(Modifier.isNative(entry.getModifiers()));
        }
    }

    private static Method method(String name, Class<?>... types) throws Exception {
        Method method = MoviePlaybackController.class.getDeclaredMethod(name, types);
        method.setAccessible(true);
        return method;
    }

    private static void set(MoviePlaybackController controller, String name, Object value) throws Exception {
        Field field = MoviePlaybackController.class.getDeclaredField(name);
        field.setAccessible(true);
        field.set(controller, value);
    }
}
