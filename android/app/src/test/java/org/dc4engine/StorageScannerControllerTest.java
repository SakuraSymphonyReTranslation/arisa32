package org.dc4engine;

import static org.junit.Assert.assertArrayEquals;
import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertNull;
import static org.junit.Assert.assertTrue;

import java.io.File;
import java.lang.reflect.Method;
import java.nio.file.Files;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.Collections;
import java.util.Locale;
import java.util.concurrent.atomic.AtomicInteger;
import org.junit.Rule;
import org.junit.Test;
import org.junit.rules.TemporaryFolder;

public final class StorageScannerControllerTest {
    @Rule public final TemporaryFolder temp = new TemporaryFolder();
    private final StorageScannerController scanner = new StorageScannerController(null, (en, id, jp) -> en);

    private static final class ListedDirectory extends File {
        private final File[] children;
        ListedDirectory(File root, File... children) {
            super(root.getPath());
            this.children = children;
        }
        @Override public File[] listFiles() { return children; }
    }

    private static File game(File root) throws Exception {
        File start = new File(root, "MES/start.mes");
        Files.createDirectories(start.getParentFile().toPath());
        Files.write(start.toPath(), new byte[]{1});
        return root;
    }

    private static void marker(File root, String name, byte[] bytes) throws Exception {
        Files.createDirectories(root.toPath());
        Files.write(new File(root, name).toPath(), bytes);
    }

    private ArrayList<File> scan(File root) {
        ArrayList<File> result = new ArrayList<>();
        StorageScannerController.collectStorageCandidates(root, result);
        return result;
    }

    private Object invoke(String name, Class<?> type, Object argument) throws Exception {
        Method method = StorageScannerController.class.getDeclaredMethod(name, type);
        method.setAccessible(true);
        return method.invoke(scanner, argument);
    }

    private File shared(File root) throws Exception {
        return (File) invoke("findSharedDataInRoot", File.class, root);
    }

    @Test
    public void constructionDoesNotAccessActivityOrTranslations() {
        AtomicInteger calls = new AtomicInteger();
        new StorageScannerController(null, (en, id, jp) -> { calls.incrementAndGet(); return en; });
        assertEquals(0, calls.get());
    }

    @Test
    public void emptyMissingAndFileRootsKeepExistingCandidates() throws Exception {
        ArrayList<File> candidates = new ArrayList<>(Collections.singletonList(new File("existing")));
        for (File root : new File[]{temp.newFolder(), new File(temp.getRoot(), "missing"), temp.newFile()}) {
            StorageScannerController.collectStorageCandidates(root, candidates);
            assertEquals(Collections.singletonList(new File("existing")), candidates);
        }
    }

    @Test(expected = NullPointerException.class)
    public void nullCandidateRootRetainsOriginalException() {
        scan(null);
    }

    @Test
    public void rootItselfIsNotAddedByCandidateScan() throws Exception {
        game(temp.getRoot());
        assertTrue(scan(temp.getRoot()).isEmpty());
    }

    @Test
    public void findsDirectAdvDataAndAdvdataChildren() throws Exception {
        File direct = game(new File(temp.getRoot(), "Direct"));
        File upper = game(new File(temp.getRoot(), "Upper/AdvData"));
        File lower = game(new File(temp.getRoot(), "Lower/Advdata"));
        ArrayList<File> result = scan(temp.getRoot());
        assertEquals(3, result.size());
        assertTrue(result.containsAll(Arrays.asList(direct, upper, lower)));
    }

    @Test
    public void findsSecondLevelAndStopsBeforeThirdLevel() throws Exception {
        File visible = game(new File(temp.getRoot(), "Games/Visible/AdvData"));
        game(new File(temp.getRoot(), "Games/Hidden/Third"));
        assertEquals(Collections.singletonList(visible), scan(temp.getRoot()));
    }

    @Test
    public void skipsHiddenAndAndroidPrefixedFirstLevelDirectories() throws Exception {
        for (String name : new String[]{".hidden", "Android", "ANDROIDGames", "android-backup"}) {
            game(new File(temp.getRoot(), name + "/AdvData"));
        }
        File visible = game(new File(temp.getRoot(), "Visible"));
        assertEquals(Collections.singletonList(visible), scan(temp.getRoot()));
    }

    @Test
    public void secondLevelSkipsHiddenButAllowsAndroidPrefix() throws Exception {
        game(new File(temp.getRoot(), "Games/.hidden/AdvData"));
        File visible = game(new File(temp.getRoot(), "Games/AndroidGame/AdvData"));
        assertEquals(Collections.singletonList(visible), scan(temp.getRoot()));
    }

    @Test
    public void skipsFilesAndEmptyStartScripts() throws Exception {
        temp.newFile("not-a-directory");
        marker(new File(temp.getRoot(), "Empty/MES"), "start.mes", new byte[0]);
        assertTrue(scan(temp.getRoot()).isEmpty());
    }

    @Test
    public void acceptsNonemptyFallbackMesWithoutStart() throws Exception {
        File root = new File(temp.getRoot(), "Fallback");
        marker(new File(root, "MES"), "scene.mes", new byte[]{1});
        assertEquals(Collections.singletonList(root), scan(temp.getRoot()));
    }

    @Test
    public void candidateOrderFollowsDirectoryListing() throws Exception {
        File first = game(new File(temp.getRoot(), "First"));
        File second = game(new File(temp.getRoot(), "Second"));
        assertEquals(Arrays.asList(second, first), scan(new ListedDirectory(temp.getRoot(), second, first)));
    }

    @Test
    public void keepsExistingOrderAndDeduplicatesRepeatedScans() throws Exception {
        File game = game(new File(temp.getRoot(), "Visible/AdvData"));
        File existing = new File("existing");
        ArrayList<File> result = new ArrayList<>(Arrays.asList(existing, game));
        StorageScannerController.collectStorageCandidates(temp.getRoot(), result);
        StorageScannerController.collectStorageCandidates(temp.getRoot(), result);
        assertEquals(Arrays.asList(existing, game), result);
    }

    @Test
    public void skipsKirikiriContainersAndTheirNestedGames() throws Exception {
        File blocked = new File(temp.getRoot(), "Blocked");
        marker(blocked, "startup.tjs", new byte[]{1});
        game(new File(blocked, "AdvData"));
        game(new File(blocked, "Nested/AdvData"));
        assertTrue(scan(temp.getRoot()).isEmpty());
    }

    @Test
    public void skipsXp3Containers() throws Exception {
        File blocked = new File(temp.getRoot(), "Blocked");
        marker(blocked, "archive.xp3", new byte[]{'X', 'P', '3', 13, 10, 32, 10, 26, (byte) 139, 103, 1});
        game(new File(blocked, "AdvData"));
        assertTrue(scan(temp.getRoot()).isEmpty());
    }

    @Test
    public void missingAndNullSharedRootsReturnNull() throws Exception {
        assertNull(shared(null));
        assertNull(shared(new File(temp.getRoot(), "missing")));
        assertNull(shared(temp.newFile()));
    }

    @Test
    public void sharedScanRequiresRecognizedContainerNames() throws Exception {
        game(new File(temp.getRoot(), "Unrelated/AdvData"));
        assertNull(shared(temp.getRoot()));
        File expected = game(new File(temp.getRoot(), "Gamehub/AdvData"));
        assertEquals(expected, shared(temp.getRoot()));
    }

    @Test
    public void sharedScanRecognizesSelectedChildrenOnly() throws Exception {
        game(new File(temp.getRoot(), "Games/Unrelated"));
        assertNull(shared(temp.getRoot()));
        File expected = game(new File(temp.getRoot(), "Games/DC2Fixture/AdvData"));
        assertEquals(expected, shared(temp.getRoot()));
    }

    @Test
    public void sharedScanPrefersDirectAdvDataOverNestedChild() throws Exception {
        File direct = game(new File(temp.getRoot(), "Games/AdvData"));
        game(new File(temp.getRoot(), "Games/DC2Fixture/AdvData"));
        assertEquals(direct, shared(temp.getRoot()));
    }

    @Test
    public void sharedScanRejectsKirikiriContainers() throws Exception {
        File blocked = new File(temp.getRoot(), "Games");
        marker(blocked, "startup.tjs", new byte[]{1});
        game(new File(blocked, "DC2Fixture/AdvData"));
        assertNull(shared(temp.getRoot()));
    }

    @Test
    public void sharedScanReturnsFirstMatchingListedContainer() throws Exception {
        File first = game(new File(temp.getRoot(), "Games/AdvData"));
        File second = game(new File(temp.getRoot(), "Circus/AdvData"));
        File listing = new ListedDirectory(temp.getRoot(), second.getParentFile(), first.getParentFile());
        assertEquals(second, shared(listing));
    }

    @Test
    public void nameMatchingUsesRootLocale() throws Exception {
        Locale previous = Locale.getDefault();
        try {
            Locale.setDefault(new Locale("tr", "TR"));
            assertTrue((Boolean) invoke("isSharedContainerName", String.class, "CIRCUS"));
            assertTrue((Boolean) invoke("isSharedContainerName", String.class, "GAMEHUB"));
            assertFalse((Boolean) invoke("isSharedContainerName", String.class, "Unrelated"));
            assertTrue((Boolean) invoke("isSharedChildName", String.class, "ADVDATA"));
            assertFalse((Boolean) invoke("isSharedChildName", String.class, "Unrelated"));
        } finally {
            Locale.setDefault(previous);
        }
    }

    @Test
    public void scanningLeavesSaveAndCompanionBytesIntact() throws Exception {
        File root = game(new File(temp.getRoot(), "Visible/AdvData"));
        byte[] data = {2, 3, 5, 7};
        for (String name : new String[]{"system.dat", "slot01.dat", "slot01.preview.bmp", "manifest.json"}) {
            marker(new File(root, "SaveData"), name, data);
        }
        scan(temp.getRoot());
        for (File file : new File(root, "SaveData").listFiles()) {
            assertArrayEquals(data, Files.readAllBytes(file.toPath()));
        }
        assertEquals(4, new File(root, "SaveData").listFiles().length);
    }

    @Test
    public void publicStorageLocationTypeKeepsAllFields() {
        File root = temp.getRoot();
        Arisa32Activity.StorageLocation location = new Arisa32Activity.StorageLocation("id", "label", root, true, false);
        assertEquals("id", location.id);
        assertEquals("label", location.label);
        assertEquals(root, location.root);
        assertTrue(location.isRemovable);
        assertFalse(location.isPrimary);
    }
}
