package org.dc4engine;

import android.content.ContentProvider;
import android.content.ContentValues;
import android.content.Context;
import android.database.Cursor;
import android.database.MatrixCursor;
import android.net.Uri;
import android.os.Handler;
import android.os.HandlerThread;
import android.os.ParcelFileDescriptor;
import android.os.ProxyFileDescriptorCallback;
import android.os.storage.StorageManager;
import android.provider.DocumentsContract;
import android.system.ErrnoException;
import android.system.OsConstants;

import java.io.FileNotFoundException;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;

/**
 * Isolated synthetic SAF tree provider owned by the androidTest package.
 * Protected by a permission the target QA app does not hold so URI grants are
 * enforced by Android across package boundaries.
 */
public final class SyntheticSaveDocumentsProvider extends ContentProvider {
    static final String AUTHORITY_SUFFIX = ".saf";

    private enum Mode { DATA, EMPTY, OPEN_FNF, OPEN_SECURITY, MIDSTREAM_EIO }

    private static final class Node {
        final String id;
        final String name;
        final boolean directory;
        final Mode mode;
        final byte[] data;
        final List<Node> children = new ArrayList<>();

        private Node(String id, String name, boolean directory, Mode mode, byte[] data) {
            this.id = id;
            this.name = name;
            this.directory = directory;
            this.mode = mode;
            this.data = data;
        }

        static Node dir(String id, String name) {
            return new Node(id, name, true, Mode.DATA, null);
        }

        static Node file(String id, String name, String text) {
            return new Node(id, name, false, Mode.DATA, text.getBytes(StandardCharsets.UTF_8));
        }

        static Node failing(String id, String name, Mode mode) {
            byte[] partial = mode == Mode.MIDSTREAM_EIO
                    ? "partial-save-bytes-before-io-error".getBytes(StandardCharsets.UTF_8)
                    : new byte[0];
            return new Node(id, name, false, mode, partial);
        }
    }

    private final Map<String, Node> nodes = new LinkedHashMap<>();
    private HandlerThread proxyThread;
    private Handler proxyHandler;

    static Uri treeUri(String authority, String scenario) {
        return DocumentsContract.buildTreeDocumentUri(authority, scenario);
    }

    @Override public boolean onCreate() {
        proxyThread = new HandlerThread("SyntheticSafProxy");
        proxyThread.start();
        proxyHandler = new Handler(proxyThread.getLooper());
        buildFixtures();
        return true;
    }

    private void buildFixtures() {
        nodes.clear();

        Node structure = root("tree_structure");
        addFile(structure, "DC401.dat", "root-dc401");
        addFile(structure, "system.dat", "root-system");
        addFile(structure, "slot1.dc4sav", "root-dc4sav");
        addFile(structure, "readme.txt", "skip-readme");
        addFile(structure, "notes.bin", "skip-bin");

        Node l1SaveData = addDir(structure, "SaveData");
        addFile(l1SaveData, "DC402.dat", "l1-savedata-dc402");
        addFile(l1SaveData, "DC402.dat.arisa", "l1-savedata-arisa");

        Node l1SaveGame = addDir(structure, "SaVeGaMe");
        addFile(l1SaveGame, "DC403.dat", "l1-savegame-dc403");

        Node l1AdvData = addDir(structure, "AdvData");
        addFile(l1AdvData, "DC404.dat", "l1-advdata-dc404");
        Node l2AdvSaveData = addDir(l1AdvData, "SaveData");
        addFile(l2AdvSaveData, "DC405.dat", "l2-advdata-savedata-dc405");
        Node l3TooDeep = addDir(l2AdvSaveData, "SaveData");
        addFile(l3TooDeep, "DC499.dat", "l3-too-deep");
        Node l2AdvSaveGame = addDir(l1AdvData, "SaveGame");
        addFile(l2AdvSaveGame, "DC406.dat", "l2-advdata-savegame-dc406");
        Node l2AdvOther = addDir(l1AdvData, "Other");
        addFile(l2AdvOther, "DC498.dat", "l2-unsupported");

        Node l1Dc4 = addDir(structure, "Backup_DC4_Saves");
        addFile(l1Dc4, "DC407.dat", "l1-dc4dir-dc407");
        Node l2Dc4SaveGame = addDir(l1Dc4, "savegame");
        addFile(l2Dc4SaveGame, "DC408.dat", "l2-dc4dir-savegame-dc408");
        Node l2Dc4SaveData = addDir(l1Dc4, "SAVEDATA");
        addFile(l2Dc4SaveData, "DC409.dat", "l2-dc4dir-savedata-dc409");

        Node l1Unrelated = addDir(structure, "Unrelated");
        addFile(l1Unrelated, "DC497.dat", "l1-unrelated");

        // Subdirectories deliberately precede sibling files in cursor order at root and level 1.
        Node dup = root("duplicate_order");
        Node dupSaveData = addDir(dup, "SaveData");
        addFile(dupSaveData, "DC401.dat", "l1-savedata-wins");
        Node dupAdv = addDir(dup, "AdvData");
        Node dupAdvSave = addDir(dupAdv, "SaveData");
        addFile(dupAdvSave, "DC402.dat", "l2-advdata-savedata-wins");
        addFile(dupAdv, "DC402.dat", "l1-advdata-middle");
        Node dupDc4 = addDir(dup, "MyDC4Folder");
        Node dupDc4Save = addDir(dupDc4, "SaveGame");
        addFile(dupDc4Save, "DC403.dat", "l2-dc4-savegame-wins");
        addFile(dupDc4, "DC403.dat", "l1-dc4-middle");
        addFile(dup, "DC401.dat", "l0-root-old");
        addFile(dup, "DC402.dat", "l0-root-old");
        addFile(dup, "DC403.dat", "l0-root-old");

        Node mixed = root("failures_mixed");
        addFailing(mixed, "DC410.dat", Mode.EMPTY);
        addFailing(mixed, "DC419.dat", Mode.EMPTY);
        addFailing(mixed, "DC411.dat", Mode.OPEN_FNF);
        addFailing(mixed, "DC412.dat", Mode.MIDSTREAM_EIO);
        addFile(mixed, "DC413.dat", "blocked-replacement-root");
        addFile(mixed, "DC401.dat", "new-root-replaced");
        addFile(mixed, "DC404.dat", "new-root-fresh");

        Node mixedAdv = addDir(mixed, "AdvData");
        addFailing(mixedAdv, "DC420.dat", Mode.EMPTY);
        addFailing(mixedAdv, "DC429.dat", Mode.EMPTY);
        addFailing(mixedAdv, "DC421.dat", Mode.OPEN_SECURITY);
        addFailing(mixedAdv, "DC422.dat", Mode.MIDSTREAM_EIO);
        addFile(mixedAdv, "DC423.dat", "blocked-replacement-l1");
        addFile(mixedAdv, "DC402.dat", "new-l1-replaced");
        addFile(mixedAdv, "DC405.dat", "new-l1-fresh");

        Node mixedNested = addDir(mixedAdv, "SaveData");
        addFailing(mixedNested, "DC430.dat", Mode.EMPTY);
        addFailing(mixedNested, "DC439.dat", Mode.EMPTY);
        addFailing(mixedNested, "DC431.dat", Mode.OPEN_FNF);
        addFailing(mixedNested, "DC432.dat", Mode.MIDSTREAM_EIO);
        addFile(mixedNested, "DC433.dat", "blocked-replacement-l2");
        addFile(mixedNested, "DC403.dat", "new-l2-replaced");
        addFile(mixedNested, "DC406.dat", "new-l2-fresh");

        Node allFail = root("failures_all");
        addFailing(allFail, "DC410.dat", Mode.EMPTY);
        Node allFailAdv = addDir(allFail, "AdvData");
        addFailing(allFailAdv, "DC421.dat", Mode.OPEN_FNF);
        Node allFailNested = addDir(allFailAdv, "SaveData");
        addFailing(allFailNested, "DC432.dat", Mode.MIDSTREAM_EIO);
        Node allFailDc4 = addDir(allFail, "DC4_Dir");
        Node allFailSaveGame = addDir(allFailDc4, "SaveGame");
        addFile(allFailSaveGame, "DC433.dat", "blocked-only");

        Node emptyOnly = root("empty_only");
        addFailing(emptyOnly, "DC410.dat", Mode.EMPTY);
        addFile(emptyOnly, "readme.txt", "ignored-non-save");
        Node emptyAdv = addDir(emptyOnly, "AdvData");
        addFailing(emptyAdv, "DC420.dat", Mode.EMPTY);
        Node emptyNested = addDir(emptyAdv, "SaveData");
        addFailing(emptyNested, "DC430.dat", Mode.EMPTY);

        Node e2e = root("activity_e2e");
        Node e2eAdv = addDir(e2e, "AdvData");
        Node e2eSave = addDir(e2eAdv, "SaveData");
        addFile(e2eSave, "DC401.dat", "e2e-nested-wins");
        addFile(e2e, "DC401.dat", "e2e-root-loses");
        Node e2eDc4 = addDir(e2e, "DC4_Sub");
        Node e2eGame = addDir(e2eDc4, "SaveGame");
        addFile(e2eGame, "DC402.dat", "e2e-dc4-savegame");

        Node rollback = root("activity_e2e_rollback");
        addFile(rollback, "DC401.dat", "must-not-replace-first");
        addFile(rollback, "DC402.dat", "must-not-replace-second");
        addFailing(rollback, "DC403.dat", Mode.MIDSTREAM_EIO);

        Node fallback = root("direct_fallback");
        Node fbAdv = addDir(fallback, "AdvData");
        Node fbSave = addDir(fbAdv, "SaveData");
        addFile(fbSave, "DC401.dat", "fallback-saf-save");

        Node ungranted = root("ungranted_tree");
        addFile(ungranted, "DC401.dat", "should-never-be-read");
    }

    private Node root(String id) {
        Node node = Node.dir(id, id);
        nodes.put(id, node);
        return node;
    }

    private Node addDir(Node parent, String name) {
        String id = parent.id + "/" + name;
        Node node = Node.dir(id, name);
        parent.children.add(node);
        nodes.put(id, node);
        return node;
    }

    private void addFile(Node parent, String name, String content) {
        String id = parent.id + "/" + name;
        Node node = Node.file(id, name, content);
        parent.children.add(node);
        nodes.put(id, node);
    }

    private void addFailing(Node parent, String name, Mode mode) {
        String id = parent.id + "/" + name;
        Node node = Node.failing(id, name, mode);
        parent.children.add(node);
        nodes.put(id, node);
    }

    private Node resolveInTree(Uri uri) {
        String treeId = DocumentsContract.getTreeDocumentId(uri);
        String docId = DocumentsContract.getDocumentId(uri);
        if (!docId.equals(treeId) && !docId.startsWith(treeId + "/")) {
            throw new SecurityException("Document " + docId + " is outside granted tree " + treeId);
        }
        return nodes.get(docId);
    }

    @Override public Cursor query(Uri uri, String[] projection, String selection, String[] selectionArgs, String sortOrder) {
        List<String> segments = uri.getPathSegments();
        if (segments.size() == 5 && "tree".equals(segments.get(0))
                && "document".equals(segments.get(2)) && "children".equals(segments.get(4))) {
            Node parent = resolveInTree(uri);
            String[] cols = projection != null ? projection : new String[]{
                    DocumentsContract.Document.COLUMN_DOCUMENT_ID,
                    DocumentsContract.Document.COLUMN_DISPLAY_NAME,
                    DocumentsContract.Document.COLUMN_MIME_TYPE
            };
            MatrixCursor cursor = new MatrixCursor(cols);
            if (parent != null && parent.directory) {
                for (Node child : parent.children) {
                    Object[] row = new Object[cols.length];
                    for (int i = 0; i < cols.length; i++) {
                        String col = cols[i];
                        if (DocumentsContract.Document.COLUMN_DOCUMENT_ID.equals(col)) row[i] = child.id;
                        else if (DocumentsContract.Document.COLUMN_DISPLAY_NAME.equals(col)) row[i] = child.name;
                        else if (DocumentsContract.Document.COLUMN_MIME_TYPE.equals(col)) {
                            row[i] = child.directory ? DocumentsContract.Document.MIME_TYPE_DIR : "application/octet-stream";
                        }
                    }
                    cursor.addRow(row);
                }
            }
            return cursor;
        }
        throw new UnsupportedOperationException("Unsupported query URI: " + uri);
    }

    @Override public ParcelFileDescriptor openFile(Uri uri, String mode) throws FileNotFoundException {
        Node node = resolveInTree(uri);
        if (node == null || node.directory) throw new FileNotFoundException("Not found: " + uri);
        if (node.mode == Mode.OPEN_FNF) throw new FileNotFoundException("Simulated missing document: " + node.name);
        if (node.mode == Mode.OPEN_SECURITY) throw new SecurityException("Simulated denied document: " + node.name);
        if (node.mode == Mode.MIDSTREAM_EIO) {
            Context context = getContext();
            StorageManager sm = context == null ? null : context.getSystemService(StorageManager.class);
            if (sm == null) throw new FileNotFoundException("StorageManager unavailable");
            try {
                return sm.openProxyFileDescriptor(ParcelFileDescriptor.MODE_READ_ONLY,
                        new MidstreamErrorCallback(node.data), proxyHandler);
            } catch (IOException error) {
                FileNotFoundException wrapped = new FileNotFoundException(error.getMessage());
                wrapped.initCause(error);
                throw wrapped;
            }
        }
        try {
            ParcelFileDescriptor[] pipe = ParcelFileDescriptor.createPipe();
            byte[] payload = node.data;
            proxyHandler.post(() -> {
                try (ParcelFileDescriptor.AutoCloseOutputStream out =
                             new ParcelFileDescriptor.AutoCloseOutputStream(pipe[1])) {
                    if (payload.length > 0) out.write(payload);
                } catch (IOException ignored) {
                }
            });
            return pipe[0];
        } catch (IOException error) {
            FileNotFoundException wrapped = new FileNotFoundException(error.getMessage());
            wrapped.initCause(error);
            throw wrapped;
        }
    }

    private static final class MidstreamErrorCallback extends ProxyFileDescriptorCallback {
        private final byte[] pattern;

        MidstreamErrorCallback(byte[] pattern) {
            this.pattern = pattern;
        }

        @Override public long onGetSize() {
            return 512L * 1024L;
        }

        @Override public int onRead(long offset, int size, byte[] data) throws ErrnoException {
            if (offset > 0) throw new ErrnoException("read", OsConstants.EIO);
            int limit = (int) Math.min(size, onGetSize() - offset);
            for (int i = 0; i < limit; i++) {
                data[i] = pattern[i % pattern.length];
            }
            return limit;
        }

        @Override public void onRelease() {
        }
    }

    @Override public String getType(Uri uri) { return "application/octet-stream"; }
    @Override public Uri insert(Uri uri, ContentValues values) { throw new UnsupportedOperationException(); }
    @Override public int delete(Uri uri, String selection, String[] selectionArgs) { throw new UnsupportedOperationException(); }
    @Override public int update(Uri uri, ContentValues values, String selection, String[] selectionArgs) { throw new UnsupportedOperationException(); }
}
