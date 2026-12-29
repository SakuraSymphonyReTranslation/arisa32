package org.dc4engine;

final class BridgeProgress {
    interface Listener { void onProgress(BridgeProgress progress); }

    final boolean counting;
    final int files, folders, checkedFiles, checkedFolders;

    private BridgeProgress(boolean counting, int checkedFiles, int files, int checkedFolders, int folders) {
        this.counting = counting;
        this.checkedFiles = checkedFiles;
        this.files = files;
        this.checkedFolders = checkedFolders;
        this.folders = folders;
    }

    static BridgeProgress parse(String header) {
        if (header == null || header.length() > 40) return null;
        String[] fields = header.split(" ");
        boolean scan = fields.length == 3 && fields[0].equals("scan");
        if (!scan && !(fields.length == 5 && fields[0].equals("check"))) return null;
        try {
            int done = scan ? 0 : Integer.parseInt(fields[1]);
            int files = Integer.parseInt(fields[scan ? 1 : 2]);
            int dirs = scan ? 0 : Integer.parseInt(fields[3]);
            int folders = Integer.parseInt(fields[scan ? 2 : 4]);
            if (done < 0 || done > files || dirs < 0 || dirs > folders || folders < 1
                    || files > 100000 || folders > 100000 || (!scan && files == 0)) return null;
            return new BridgeProgress(scan, done, files, dirs, folders);
        } catch (NumberFormatException invalid) { return null; }
    }

    boolean follows(BridgeProgress before) {
        if (before == null) return true;
        if (before.counting) return files >= before.files && folders >= before.folders;
        return !counting && files == before.files && folders == before.folders
                && checkedFiles >= before.checkedFiles && checkedFolders >= before.checkedFolders;
    }
}
