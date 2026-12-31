package org.dc4engine;

import java.io.*;
import java.util.*;

/** Keeps save destinations available to Cloud Save while Bridge is disconnected. */
final class RemoteSaveCatalog {
    private final File root;
    private final File file;

    RemoteSaveCatalog(File filesDir) {
        root = filesDir;
        file = new File(root, "remote-save-games.properties");
    }

    synchronized void remember(String accountKey, List<GameLibrary.Entry> games) throws IOException {
        if (accountKey == null || accountKey.isEmpty() || games.isEmpty()) return;
        Properties p = read();
        String scope = scope(accountKey);
        Set<String> ids = new LinkedHashSet<>(Arrays.asList(p.getProperty(scope, "").split(",")));
        ids.remove("");
        for (GameLibrary.Entry game : games) {
            if (!game.remote || !GameLibrary.isRemoteId(game.id)) continue;
            ids.add(game.id);
            String key = scope + "." + game.id;
            p.setProperty(key + ".title", game.title);
            p.setProperty(key + ".profile", game.profile().getId());
            p.setProperty(key + ".language", game.language);
            p.setProperty(key + ".patches", String.join(",", game.languages()));
        }
        p.setProperty(scope, String.join(",", ids));
        write(p);
    }

    synchronized List<GameLibrary.Entry> entries(String accountKey) throws IOException {
        List<GameLibrary.Entry> games = new ArrayList<>();
        if (accountKey == null || accountKey.isEmpty()) return games;
        Properties p = read();
        String scope = scope(accountKey);
        for (String id : p.getProperty(scope, "").split(",")) {
            if (!id.matches("bridge-[a-f0-9]{64}")) continue;
            String key = scope + "." + id;
            try {
                GameLibrary.Entry game = GameLibrary.remote(root, id.substring(7),
                        p.getProperty(key + ".title", ""), p.getProperty(key + ".profile", ""),
                        Arrays.asList(p.getProperty(key + ".patches", "").split(",")));
                String language = p.getProperty(key + ".language", game.language);
                if (game.languages().contains(language)) game.language = language;
                games.add(game);
            } catch (IOException ignored) { }
        }
        return games;
    }

    private static String scope(String accountKey) throws IOException {
        return CloudSaveCrypto.sha256Hex(CloudSaveCrypto.utf8(accountKey));
    }

    private Properties read() throws IOException {
        File backup = new File(file + ".backup");
        if (!file.exists() && backup.isFile() && !backup.renameTo(file)) {
            throw new IOException("Cannot recover the Remote Play save list.");
        }
        Properties p = new Properties();
        if (file.isFile()) try (InputStream in = new FileInputStream(file)) { p.load(in); }
        return p;
    }

    private void write(Properties p) throws IOException {
        File temp = new File(file + ".new"), backup = new File(file + ".backup");
        try {
            try (FileOutputStream out = new FileOutputStream(temp)) {
                p.store(out, "Remote Play save destinations");
                out.getFD().sync();
            }
            if (backup.exists() && !backup.delete()) throw new IOException("Cannot update the Remote Play save list.");
            boolean existed = file.exists();
            if (existed && !file.renameTo(backup)) throw new IOException("Cannot back up the Remote Play save list.");
            if (!temp.renameTo(file)) {
                if (existed) backup.renameTo(file);
                throw new IOException("Cannot save the Remote Play save list.");
            }
            backup.delete();
        } finally { temp.delete(); }
    }
}
