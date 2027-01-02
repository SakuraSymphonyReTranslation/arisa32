package org.dc4engine;

import android.app.AlertDialog;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;
import android.util.Log;
import android.widget.Button;
import android.widget.LinearLayout;
import android.os.Build;
import android.view.WindowManager;
import com.google.mlkit.vision.barcode.common.Barcode;
import com.google.mlkit.vision.codescanner.GmsBarcodeScannerOptions;
import com.google.mlkit.vision.codescanner.GmsBarcodeScanning;
import org.dc4engine.GoogleDriveCloudClient.AccountRequiredException;
import org.dc4engine.profile.GameProfileRegistry.RemoteProfileException;
import org.dc4engine.profile.ProfileCatalog;
import org.json.JSONArray;
import org.json.JSONObject;
import java.util.ArrayList;
import java.util.List;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

final class BridgeUi {
    private final Arisa32Activity host;
    private final CloudSaveUi cloud;
    private final BridgeAccount account;
    private final Handler main = new Handler(Looper.getMainLooper());
    private final ExecutorService worker = Executors.newSingleThreadExecutor();
    private AlertDialog dialog;
    private BridgeClient client;
    private volatile BridgePreparation launch;
    private long launchStarted;
    private boolean refreshing;
    private boolean closed;

    BridgeUi(Arisa32Activity host, CloudSaveUi cloud) {
        this.host = host;
        this.cloud = cloud;
        this.account = new BridgeAccount(host, cloud.manager().drive());
    }

    private String tr(String en, String id, String jp) { return host.tr(en, id, jp); }

    void show() {
        if (!account.current()) { needCloud(); return; }
        waitForHost(tr("Checking your Cloud Save account…", "Memeriksa akun Cloud Save…", "クラウドセーブのアカウントを確認中…"));
        run(() -> {
            account.checkBeforePairing();
            post(this::methods);
        });
    }

    private void needCloud() {
        dismiss();
        if (client != null) client.close();
        boolean reconnect = cloud.manager().drive().isSignedIn();
        String message = reconnect
                ? tr("Reconnect your Google account in Cloud Save before playing from your PC.",
                    "Hubungkan ulang akun Google di Cloud Save sebelum main dari PC.",
                    "PCからプレイするには、クラウドセーブでGoogleアカウントを再接続してください。")
                : tr("Sign in to Cloud Save with the Google account you use in Bridge on your PC. Automatic sync is optional.",
                    "Masuk ke Cloud Save dengan akun Google yang Anda gunakan di Bridge di PC. Sinkronisasi otomatis boleh tetap nonaktif.",
                    "PCのBridgeと同じGoogleアカウントでクラウドセーブにログインしてください。自動同期はオフでも使えます。");
        dialog = new ArisaUi.DialogBuilder(host).setTitle(tr("Play from PC", "Main dari PC", "PCからプレイ"))
                .setMessage(message).setOnCancelListener(d -> close())
                .setNegativeButton(android.R.string.cancel, (d, w) -> close())
                .setPositiveButton(tr("Open Cloud Save", "Buka Cloud Save", "クラウドセーブを開く"), (d, w) -> {
                    close();
                    cloud.showCloudPanel(reconnect);
                }).show();
    }

    private void methods() {
        if (!account.current()) { needCloud(); return; }
        if (Build.VERSION.SDK_INT < 23) { manual(false); return; }
        dismiss();
        dialog = new ArisaUi.DialogBuilder(host).setTitle(tr("Play from PC", "Main dari PC", "PCからプレイ"))
                .setMessage(tr("On your PC, sign in to Arisa32 Bridge with your Cloud Save account. Keep both devices on the same network. Only scan your own PC’s QR code. Saves stay on this phone.",
                    "Di PC, masuk ke Arisa32 Bridge dengan akun Cloud Save Anda. Gunakan jaringan yang sama. Pindai QR hanya dari PC Anda. Simpanan tetap di HP ini.",
                    "PCでクラウドセーブと同じアカウントを使ってArisa32 Bridgeにログインしてください。同じネットワークで自分のPCのQRだけを読み取ってください。セーブはこの端末に残ります。"))
                .setPositiveButton(tr("Scan QR", "Pindai QR", "QRを読む"), (d, w) -> scan())
                .setNeutralButton(tr("Enter code", "Ketik kode", "コード入力"), (d, w) -> manual(false))
                .setOnCancelListener(d -> close()).setNegativeButton(android.R.string.cancel, (d, w) -> close()).show();
    }

    private void dismiss() {
        if (dialog != null) dialog.dismiss();
    }

    private void scan() {
        if (!account.current()) { needCloud(); return; }
        try {
            GmsBarcodeScannerOptions options = new GmsBarcodeScannerOptions.Builder()
                    .setBarcodeFormats(Barcode.FORMAT_QR_CODE).build();
            GmsBarcodeScanning.getClient(host, options).startScan().addOnCompleteListener(task -> {
                if (closed || host.isFinishing()) return;
                if (task.isCanceled()) { show(); return; }
                if (!task.isSuccessful() || task.getResult() == null) { manual(true); return; }
                try { connect(BridgeCode.scan(task.getResult().getRawValue())); }
                catch (IllegalArgumentException e) {
                    failed(tr("Scan the QR code displayed by Arisa32 Bridge on your PC.",
                            "Pindai QR yang ditampilkan Arisa32 Bridge di PC Anda.", "PCのArisa32 Bridgeに表示されたQRを読み取ってください。"));
                }
            });
        } catch (RuntimeException e) { manual(true); }
    }

    private void manual(boolean scannerFailed) {
        if (!account.current()) { needCloud(); return; }
        dismiss();
        LinearLayout body = ArisaUi.column(host);
        int pad = ArisaUi.dp(host, 20);
        body.setPadding(pad, pad / 2, pad, 0);
        if (scannerFailed) body.addView(ArisaUi.text(host, tr("Scanner unavailable. Use the code instead.",
                "Pemindai tidak tersedia. Gunakan kode dari PC.", "スキャナーを使えません。コードを入力してください。"), 14, ArisaUi.GOLD));
        body.addView(ArisaUi.text(host, tr("Choose Show code under the QR on your PC. Enter 4 digits in each box.",
                "Pilih Tampilkan kode di bawah QR di PC. Isi setiap kotak dengan 4 angka.",
                "PCのQRの下にある「コードを表示」を選び、各欄に4桁ずつ入力してください。"), 14, ArisaUi.TEXT));
        ArisaUi.gap(body, 12);
        BridgeCodeFields boxes = new BridgeCodeFields(host, tr("Group", "Kelompok", "グループ"),
                () -> updateManualButton(body), () -> dialog.getButton(AlertDialog.BUTTON_POSITIVE).performClick());
        body.addView(boxes);
        ArisaUi.LimitedScroll scroll = new ArisaUi.LimitedScroll(host);
        scroll.addView(body);
        dialog = new ArisaUi.DialogBuilder(host).setTitle(tr("PC code", "Kode dari PC", "PCのコード")).setView(scroll)
                .setNegativeButton(android.R.string.cancel, (d, w) -> close())
                .setOnCancelListener(d -> close())
                .setPositiveButton(tr("Connect", "Hubungkan", "接続"), null).show();
        if (dialog.getWindow() != null) dialog.getWindow().addFlags(WindowManager.LayoutParams.FLAG_SECURE);
        updateManualButton(body);
        dialog.getButton(AlertDialog.BUTTON_POSITIVE).setOnClickListener(v -> {
            String digits = boxes.value();
            if (digits.length() != 16 || closed) return;
            if (!account.current()) { needCloud(); return; }
            waitForHost(tr("Looking for your PC…", "Mencari PC Anda…", "PCを検索しています…"));
            run(() -> {
                try {
                    BridgeCode code = BridgeDiscovery.find(digits);
                    post(() -> connect(code));
                } catch (java.security.GeneralSecurityException | IllegalArgumentException e) {
                    post(() -> failed(tr("Check all 16 digits or scan the QR code on your PC.",
                            "Periksa 16 angka di PC atau pindai kode QR.", "16桁の数字を確認するか、PCのQRコードを読み取ってください。")));
                } catch (java.io.IOException e) {
                    post(() -> failed(tr("PC not found. Check the Wi-Fi network or scan the QR code on your PC.",
                            "PC tidak ditemukan. Periksa jaringan Wi-Fi atau pindai QR di PC.",
                            "PCが見つかりません。Wi-Fiを確認するか、PCのQRコードを読み取ってください。")));
                }
            });
        });
    }

    private void updateManualButton(LinearLayout body) {
        if (dialog == null || !dialog.isShowing()) return;
        if (!(body.getChildAt(body.getChildCount() - 1) instanceof BridgeCodeFields fields)) return;
        Button button = dialog.getButton(AlertDialog.BUTTON_POSITIVE);
        button.setEnabled(fields.value().length() == 16);
        button.setTextColor(button.isEnabled() ? ArisaUi.CYAN : ArisaUi.MUTED);
    }

    private void connect(BridgeCode code) {
        if (!account.current()) { needCloud(); return; }
        waitForHost(tr("Connecting to your PC…", "Menghubungkan ke PC…", "PCに接続中…"));
        try {
            client = new BridgeClient(code, () -> post(() -> host.bridgeDisconnected(this, false)));
        } catch (java.security.GeneralSecurityException e) { failed(newCode()); return; }
        run(() -> {
            account.verify();
            JSONObject challenge = client.challenge();
            String audience = challenge.getString("client");
            String nonce = challenge.getString("nonce");
            if (!challenge.optBoolean("library") || !BridgeCode.validChallenge(audience, nonce)
                    || !BridgeCode.CLOUD_PROOF.equals(challenge.optString("proof"))) {
                post(() -> failed(tr("Update Arisa32 Bridge on the PC, then create a new code.",
                        "Perbarui Arisa32 Bridge di PC, lalu buat kode baru.", "PCのArisa32 Bridgeを更新し、新しいコードを作成してください。")));
                return;
            }
            String proof = account.proof(nonce);
            if (!account.current()) throw new AccountRequiredException();
            post(() -> dialog.setMessage(tr("Getting your games…", "Mengambil daftar game…", "ゲーム一覧を取得中…")));
            JSONObject reply = client.pair(proof, () -> post(this::connectionChanged));
            List<GameLibrary.Entry> list = remoteGames(reply);
            post(() -> {
                if (!account.current()) { needCloud(); return; }
                dismiss();
                host.bridgeConnected(this, list);
            });
        });
    }

    private List<GameLibrary.Entry> remoteGames(JSONObject reply) throws Exception {
        JSONArray games = reply.getJSONArray("games");
        if (games.length() > 32) throw new IllegalArgumentException();
        List<GameLibrary.Entry> list = new ArrayList<>();
        for (int i = 0; i < games.length(); i++) {
            JSONObject item = games.getJSONObject(i);
            JSONArray patches = item.getJSONArray("patches");
            List<String> languages = new ArrayList<>();
            for (int j = 0; j < patches.length(); j++) languages.add(patches.getString(j));
            list.add(GameLibrary.remote(host.getFilesDir(), item.getString("id"),
                    item.getString("name"), item.getString("profile"), languages));
        }
        return list;
    }

    private boolean canRefresh() {
        return launch == null && (dialog == null || !dialog.isShowing()) && host.canRefreshPcGames(this);
    }

    boolean reconnecting() { return client != null && client.reconnecting(); }

    void checkConnection() {
        if (!closed && client != null) client.checkSoon();
    }

    private void connectionChanged() {
        if (!account.current()) { host.bridgeDisconnected(this, true); return; }
        host.updatePcStatus(this);
        if (!reconnecting()) refreshGames();
    }

    private void refreshGames() {
        if (refreshing || !client.needsRefresh() || !canRefresh()) return;
        refreshing = true;
        worker.execute(() -> {
            try {
                JSONObject reply = client.library();
                long revision = reply.getLong("revision");
                List<GameLibrary.Entry> list = remoteGames(reply);
                post(() -> {
                    refreshing = false;
                    if (!canRefresh()) return;
                    if (!account.current()) { host.bridgeDisconnected(this, true); return; }
                    client.accepted(revision);
                    host.bridgeConnected(this, list);
                });
            } catch (Exception e) {
                post(() -> {
                    refreshing = false;
                    Log.w("Arisa32Bridge", "Library refresh failed (" + BridgeTransfer.reason(e) + ")");
                    if (BridgeTransfer.sessionRejected(e)) host.bridgeDisconnected(this, false);
                });
            }
        });
    }

    private void waitForHost(String message) {
        dismiss();
        dialog = new ArisaUi.DialogBuilder(host).setTitle("Arisa32 Bridge").setMessage(message)
                .setOnCancelListener(d -> close())
                .setNegativeButton(android.R.string.cancel, (d, w) -> close()).show();
    }
    boolean accountCurrent() { return account.current(); }
    BridgePing ping() { return client.ping; }
    void endPlayback() { if (client != null) client.endPlayback(); }

    void logLaunchTime(String stage) {
        Log.i("Arisa32Bridge", stage + " after " + (SystemClock.elapsedRealtime() - launchStarted) + " ms");
    }

    void select(GameLibrary.Entry game, int index, boolean play) {
        if (closed || index < 0 || launch != null) return;
        if (!account.current()) { host.bridgeDisconnected(this, true); return; }
        List<String> languages = game.languages();
        if (play && (game.remoteLanguageChosen || languages.size() == 1)) {
            start(game, index);
            return;
        }
        String title = tr("Game language", "Bahasa game", "ゲーム言語");
        if (languages.size() == 1) {
            String help = tr("Bridge found no compatible translation for this game. Check the patch folder on your PC, then choose Manage games → Apply changes in Bridge.",
                    "Bridge belum menemukan terjemahan yang cocok untuk game ini. Periksa folder patch di PC, lalu pilih Kelola game → Terapkan perubahan di Bridge.",
                    "対応する翻訳パックが見つかりません。PCのパッチフォルダーを確認し、Bridgeの「Manage games」から「Apply changes」を選んでください。");
            dialog = new ArisaUi.DialogBuilder(host).setTitle(title)
                    .setMessage(host.contentName(game, game.language) + "\n\n" + help)
                    .setPositiveButton(android.R.string.ok, null).show();
            return;
        }
        String[] labels = new String[languages.size()];
        for (int i = 0; i < labels.length; i++) labels[i] = host.contentName(game, languages.get(i));
        dialog = new ArisaUi.DialogBuilder(host).setTitle(title)
                .setSingleChoiceItems(labels, languages.indexOf(game.language), (d, which) -> {
                    d.dismiss();
                    if (closed) return;
                    game.language = languages.get(which);
                    game.remoteLanguageChosen = true;
                    BridgePreferences.save(host, game);
                    host.refreshRemoteLibrary();
                    if (play && !closed) start(game, index);
                }).setNegativeButton(android.R.string.cancel, null).show();
    }

    private void start(GameLibrary.Entry game, int index) {
        main.removeCallbacks(retryReturn);
        final BridgePreparation ticket = new BridgePreparation(host);
        launch = ticket;
        launchStarted = SystemClock.elapsedRealtime();
        dialog = new ArisaUi.DialogBuilder(host).setTitle(game.title)
                .setView(ticket.view)
                .setOnCancelListener(d -> returnGame())
                .setNegativeButton(android.R.string.cancel, (d, w) -> returnGame()).show();
        worker.execute(() -> {
            try {
                if (launch != ticket) return;
                logLaunchTime("Checking Cloud Save");
                stage(ticket, () -> ticket.stage(tr("Checking your Cloud Save account…", "Memeriksa akun Cloud Save…", "クラウドセーブのアカウントを確認中…")));
                long checking = SystemClock.elapsedRealtime();
                account.verify();
                if (launch != ticket) return;
                Log.i("Arisa32Bridge", "Cloud Save checked in " + (SystemClock.elapsedRealtime() - checking) + " ms");
                stage(ticket, () -> ticket.stage(tr("Preparing saves on this phone…", "Menyiapkan simpanan di HP…",
                        "この端末のセーブデータを準備しています…")));
                if (!prepareSaves(ticket, game)) return;
                if (launch != ticket) return;
                stage(ticket, () -> ticket.stage(tr("Checking game files. Keep Bridge open on your PC.",
                        "Memeriksa berkas game. Biarkan Bridge terbuka di PC.",
                        "ゲームファイルを確認中です。PCのBridgeを終了しないでください。")));
                byte[] indexData = client.borrow(index, p -> stage(ticket, () -> ticket.update(p)),
                        () -> stage(ticket, ticket::readingIndex));
                post(() -> {
                    if (launch == ticket) open(game, indexData);
                });
            } catch (Exception e) {
                post(() -> {
                    if (launch == ticket) launchFailed(e);
                });
            }
        });
    }

    private void stage(BridgePreparation ticket, Runnable update) {
        post(() -> {
            if (launch == ticket) update.run();
        });
    }

    private boolean prepareSaves(BridgePreparation ticket, GameLibrary.Entry game) {
        try {
            SharedSaves.prepare(host.privateSaveRoot(game), game.profile());
            return true;
        } catch (java.io.IOException error) {
            stage(ticket, () -> gameUnavailable(tr(
                    "Couldn’t prepare your saves. Check free space on your phone and try again. Your original saves are still available.",
                    "Simpanan belum siap. Periksa ruang kosong di HP lalu coba lagi. Simpanan asli masih tersedia.",
                    "セーブの準備ができませんでした。端末の空き容量を確認して再試行してください。元のセーブは残っています。")));
            return false;
        }
    }

    private void open(GameLibrary.Entry game, byte[] indexData) {
        if (!account.current()) { host.bridgeDisconnected(this, true); return; }
        BridgePreparation ticket = launch;
        if (!client.attach(game, indexData, cause -> post(() -> {
            if (launch != ticket) return;
            Log.w("Arisa32Bridge", "Game read failed (" + BridgeTransfer.reason(cause) + ")");
            host.bridgeReadFailed(this);
        }))) {
            gameUnavailable(tr("Could not read the selected game or language pack. Check the game files on your PC.",
                    "Game atau paket bahasa tidak terbaca. Periksa berkas game di PC.",
                    "ゲームまたは翻訳パックを読み込めません。PC上のファイルを確認してください。"));
            return;
        }
        dismiss();
        host.launchRemote(game);
    }

    private void launchFailed(Exception e) {
        Log.w("Arisa32Bridge", "Game preparation failed (" + BridgeTransfer.reason(e) + ")");
        if (e instanceof AccountRequiredException || !account.current()) {
            host.bridgeDisconnected(this, true);
            return;
        }
        if (BridgeTransfer.sessionRejected(e)) { host.bridgeDisconnected(this, false); return; }
        checkConnection();
        if (e instanceof BridgeClient.Rejected changed && changed.status == 412) {
            gameUnavailable(tr("The list changed on your PC. Choose the game again after it refreshes.",
                    "Daftar game di PC berubah. Pilih game lagi setelah daftar diperbarui.",
                    "PCのゲーム一覧が変更されました。更新後にもう一度選択してください。"));
            return;
        }
        if (e instanceof BridgeAccount.Unavailable || (e instanceof BridgeClient.Rejected r && (r.status == 423 || r.status == 409))) {
            gameUnavailable(reason(e));
            return;
        }
        gameUnavailable(tr("Couldn’t finish reading the game files. Keep Bridge open and try the game again from your library.",
                "Berkas game belum selesai dibaca. Biarkan Bridge terbuka dan coba lagi dari Daftar Game.",
                "ゲームファイルを読み込めませんでした。Bridgeを開いたまま、ゲーム一覧からもう一度お試しください。"));
    }

    private void gameUnavailable(String message) {
        returnGame();
        dialog = new ArisaUi.DialogBuilder(host).setTitle(tr("Couldn’t start game", "Game gagal dimulai", "ゲームを起動できませんでした"))
                .setMessage(message).setPositiveButton(android.R.string.ok, null).show();
    }

    void returnGame() {
        if (closed || launch == null) return;
        launch = null;
        dismiss();
        client.detach();
        releaseGame(350);
    }

    private final Runnable retryReturn = () -> {
        if (!closed && launch == null) releaseGame(4000);
    };

    private void releaseGame(int delay) {
        worker.execute(() -> {
            boolean released = client.returnGame();
            post(() -> {
                if (!released && launch == null) main.postDelayed(retryReturn, delay);
                refreshGames();
            });
        });
    }
    private interface Work { void execute() throws Exception; }
    private void run(Work work) {
        worker.execute(() -> {
            try { work.execute(); }
            catch (AccountRequiredException e) { post(this::needCloud); }
            catch (Exception e) { post(() -> failed(reason(e))); }
        });
    }
    private void post(Runnable action) {
        main.post(() -> { if (!closed && !host.isFinishing()) action.run(); });
    }
    private String newCode() {
        return tr("Choose New code on the PC, then scan again.", "Pilih Kode baru di PC, lalu pindai lagi.", "PCで新しいコードを表示し、もう一度読み取ってください。");
    }
    private String gameError() {
        return tr("Close the game on the PC and check its files in Bridge.", "Tutup game di PC dan periksa berkasnya di Bridge.", "PCでゲームを閉じ、Bridgeでファイルを確認してください。");
    }
    private String reason(Exception e) {
        if (e instanceof RemoteProfileException rejected) {
            ProfileCatalog.Entry profile = ProfileCatalog.byId(rejected.profileId);
            if (profile == null || profile.allowsRemotePlay()) return tr(
                    "Remote Play profile mismatch. Update Arisa32 and Bridge.",
                    "Profil Remote Play tidak cocok. Perbarui Arisa32 dan Bridge.",
                    "Remote Playのプロファイルが一致しません。Arisa32とBridgeを更新してください。");
            return tr("Remote Play is unavailable for " + profile.displayName
                            + ". Its Android profile and PC save format have not been verified.",
                    "Remote Play belum tersedia untuk " + profile.displayName
                            + ". Profil Android dan format save PC-nya belum diverifikasi.",
                    profile.displayName + "のRemote Playは利用できません。AndroidプロファイルとPCセーブ形式は未検証です。");
        }
        if (e instanceof BridgeAccount.Unavailable) return tr("Could not check Cloud Save. Check your internet connection and try again.",
                "Cloud Save tidak dapat diperiksa. Periksa koneksi internet lalu coba lagi.", "クラウドセーブを確認できません。ネット接続を確認して再試行してください。");
        if (e instanceof BridgeClient.Rejected r) {
            Log.w("Arisa32Bridge", "Request " + r.path + " returned HTTP " + r.status);
            if (r.status == 423) return gameError();
            if (r.status == 401 && r.path.equals("pair")) return tr("Bridge could not verify the account. On the PC, sign in with your Cloud Save account.",
                    "Bridge gagal memverifikasi akun. Di PC, masuk dengan akun Cloud Save Anda.", "アカウントを確認できません。PCでクラウドセーブと同じアカウントを使ってください。") + " " + newCode();
            if (r.status == 409) return tr("Bridge is busy. Finish the other connection on the PC first.",
                    "Bridge sedang digunakan. Akhiri koneksi sebelumnya di PC dulu.", "Bridgeは使用中です。PCで前の接続を終了してください。");
            return newCode();
        }
        if (e instanceof javax.net.ssl.SSLException) return newCode();
        return tr("PC unreachable. Check that Bridge is running and both devices are on the same home network.",
                "PC tidak terjangkau. Pastikan Bridge berjalan dan kedua perangkat terhubung ke jaringan rumah yang sama.",
                "PCに接続できません。Bridgeを起動し、同じネットワークに接続してください。");
    }
    private void failed(String reason) {
        if (closed) return;
        dismiss();
        if (client != null) client.close();
        dialog = new ArisaUi.DialogBuilder(host).setTitle(tr("Couldn’t connect", "Belum terhubung", "接続できませんでした"))
                .setMessage(reason).setOnCancelListener(d -> close())
                .setNegativeButton(android.R.string.cancel, (d,w) -> close())
                .setPositiveButton(tr("Try again", "Coba lagi", "再試行"), (d,w) -> host.showBridge()).show();
    }
    void close() {
        if (closed) return;
        closed = true;
        main.removeCallbacks(retryReturn);
        launch = null;
        if (dialog != null) dialog.dismiss();
        if (client != null) client.close();
        worker.shutdownNow();
    }
}
