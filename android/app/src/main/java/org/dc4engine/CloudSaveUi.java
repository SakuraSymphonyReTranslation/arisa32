package org.dc4engine;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Intent;
import android.content.res.ColorStateList;
import android.graphics.Typeface;
import android.text.InputType;
import android.view.Gravity;
import android.widget.Button;
import android.widget.CheckBox;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.TextView;
import com.google.android.gms.auth.api.signin.GoogleSignIn;
import com.google.android.gms.common.api.ApiException;
import java.io.File;
import java.io.IOException;
import java.text.DateFormat;
import java.util.ArrayList;
import java.util.Date;
import java.util.List;
import java.util.Locale;
import org.dc4engine.profile.GameProfile;

final class CloudSaveUi {
    static final int REQUEST_PICK_ACCOUNT = 27;
    static final int REQUEST_DRIVE_CONSENT = 28;
    static final int REQUEST_RECONNECT = 3257;
    static final int REQUEST_SIGN_IN_CONSENT = 3258;

    interface Host extends CloudSignIn.Text {
        Arisa32Activity activity();
        String appLanguage();
        void notifyUser(String message);
        void refreshLibraryIfVisible();
        File resolveSavesDir(GameLibrary.Entry game) throws IOException;
        String displayTitle(GameLibrary.Entry game);
        List<GameLibrary.Entry> libraryEntries();
        AlertDialog.Builder dialog();
        void showSheet(String title, LinearLayout body);
        void dismissSettings();
    }

    private final Host host;
    private final CloudSyncManager manager;
    private volatile boolean syncBusy;
    private String pendingAuthEmail;
    private boolean pendingReconnect;
    private volatile Runnable pendingConsentRetry;

    CloudSaveUi(Host host) {
        this.host = host;
        this.manager = new CloudSyncManager(host.activity());
    }

    CloudSyncManager manager() { return manager; }

    /** Creates the CLOUD SAVE button matching ArisaUi with live status indicator. */
    Button createLibraryButton() {
        int pending = manager.pendingCount();
        boolean active = manager.isEnabled() && manager.drive().isSignedIn();
        String label = pending > 0
                ? host.tr("Cloud (" + pending + ")", "Cloud (" + pending + ")", "クラウド(" + pending + ")")
                : host.tr("Cloud Save", "Cloud Save", "クラウド");
        Button btn = ArisaUi.button(host.activity(), label, false, this::showCloudPanel);
        if (pending > 0) {
            btn.setTextColor(ArisaUi.GOLD);
        } else if (active) {
            btn.setTextColor(ArisaUi.CYAN);
        }
        return btn;
    }

    boolean handleActivityResult(int request, int result, Intent data) {
        if (request == REQUEST_PICK_ACCOUNT || request == REQUEST_RECONNECT) {
            handleGoogleResult(result, data, request == REQUEST_RECONNECT);
            return true;
        }
        if (request == REQUEST_SIGN_IN_CONSENT) {
            finishSignInConsent(result);
            return true;
        }
        if (request == REQUEST_DRIVE_CONSENT) {
            Runnable retry = pendingConsentRetry;
            pendingConsentRetry = null;
            if (result != Activity.RESULT_OK) host.notifyUser(drivePermissionCanceled());
            else if (retry != null) retry.run();
            else host.notifyUser(host.tr("Reopen Cloud Save and try again.",
                    "Buka lagi Cloud Save dan coba kembali.", "クラウドセーブを開き直して、もう一度お試しください。"));
            return true;
        }
        return false;
    }

    private String drivePermissionCanceled() {
        return host.tr("Google Drive permission was canceled. Allow access to use Cloud Save.",
                "Izin Google Drive dibatalkan. Izinkan akses untuk memakai Cloud Save.",
                "Googleドライブへのアクセス許可をキャンセルしました。クラウドセーブを使うにはアクセスを許可してください。");
    }

    private void finishSignInConsent(int result) {
        String email = pendingAuthEmail;
        boolean reconnect = pendingReconnect;
        pendingAuthEmail = null;
        pendingReconnect = false;
        if (result != Activity.RESULT_OK) {
            showCloudPanel(reconnect, drivePermissionCanceled());
            return;
        }
        if (email == null) {
            showCloudPanel(false, host.tr("Your session ended. Sign in again to continue.",
                    "Sesi Anda berakhir. Silakan masuk lagi.", "セッションが終了しました。もう一度ログインしてください。"));
            return;
        }
        authorizeAccount(email, reconnect, false);
    }

    private void handleGoogleResult(int result, Intent data, boolean reconnect) {
        String email = null;
        Integer status = null;
        var extras = data == null ? null : data.getExtras();
        if (extras != null && !extras.isEmpty()) {
            var login = GoogleSignIn.getSignedInAccountFromIntent(data);
            if (login.getException() instanceof ApiException error) status = error.getStatusCode();
            if (login.isSuccessful() && login.getResult() != null) email = login.getResult().getEmail();
        }
        var current = manager.drive().currentAccount();
        String problem = CloudSignIn.problem(host, result == Activity.RESULT_OK, status, email,
                reconnect, current == null ? null : current.email);
        if (problem != null) {
            showCloudPanel(reconnect, problem);
            return;
        }
        authorizeAccount(email, reconnect, true);
    }

    void onLibraryResumed() {
        if (syncBusy || !manager.isEnabled() || !manager.drive().isSignedIn()) return;
        if (manager.pendingCount() <= 0 || !manager.isNetworkEligible()) return;
        new Thread(() -> {
            int synced = manager.drainPendingQueue();
            if (synced > 0) {
                host.activity().runOnUiThread(() -> {
                    host.notifyUser(host.tr(
                            "Synced " + synced + " queued game(s) to Google Drive.",
                            synced + " antrean game berhasil disinkronkan ke Google Drive.",
                            synced + "件の保留セーブをGoogleドライブに同期しました。"));
                    host.refreshLibraryIfVisible();
                });
            }
        }, "arisa32-cloud-drain").start();
    }

    void onGameClosed(GameLibrary.Entry game, File savesDir) {
        if (game == null || savesDir == null) return;
        if (!manager.isEnabled() || !manager.drive().isSignedIn()) return;
        if (manager.schedule() == CloudSyncManager.SCHEDULE_MANUAL) return;
        if (!manager.isGameAutoSyncEnabled(game.id)) return;
        final String titleId = titleIdFor(game);
        final GameProfile profile = game.profile();
        final String language = game.language;
        new Thread(() -> {
            CloudSyncManager.SyncResult res = manager.syncOnGameExit(
                    game.id, savesDir, titleId, profile, language);
            host.activity().runOnUiThread(() -> {
                if (res.outcome == CloudSyncManager.Outcome.UPLOADED) {
                    host.notifyUser(host.tr("Cloud Save synced.", "Cloud Save tersinkron.", "クラウド同期完了。"));
                } else if (res.outcome == CloudSyncManager.Outcome.QUEUED_OFFLINE) {
                    host.notifyUser(queuedExitMessage(res.message));
                } else if (res.outcome == CloudSyncManager.Outcome.CONFLICT) {
                    showConflictDialog(game, savesDir, res, null);
                }
                host.refreshLibraryIfVisible();
            });
        }, "arisa32-cloud-exit").start();
    }

    void checkBeforeLaunch(GameLibrary.Entry game, Runnable proceedLaunch) {
        if (game == null || !manager.isEnabled() || !manager.drive().isSignedIn()
                || manager.schedule() != CloudSyncManager.SCHEDULE_ON_START_AND_EXIT
                || !manager.isGameAutoSyncEnabled(game.id) || !manager.isNetworkEligible()) {
            proceedLaunch.run();
            return;
        }
        new Thread(() -> {
            try {
                File savesDir = host.resolveSavesDir(game);
                CloudSyncManager.SyncResult check = manager.checkRemoteNewerBeforeLaunch(
                        savesDir, titleIdFor(game), game.profile(), game.language);
                if (check.outcome == CloudSyncManager.Outcome.CONFLICT) {
                    host.activity().runOnUiThread(() -> host.dialog()
                            .setTitle(host.tr("Newer Cloud Save found", "Ada Cloud Save lebih baru", "新しいクラウドセーブがあります"))
                            .setMessage(host.tr(
                                    "Google Drive has a newer backup for " + host.displayTitle(game)
                                            + " (" + formatTime(check.remoteUpdatedAt) + "). Download it before launching?",
                                    "Google Drive memiliki cadangan lebih baru untuk " + host.displayTitle(game)
                                            + " (" + formatTime(check.remoteUpdatedAt) + "). Unduh sebelum membuka game?",
                                    host.displayTitle(game) + "の新しいバックアップがあります（"
                                            + formatTime(check.remoteUpdatedAt) + "）。起動前にダウンロードしますか？"))
                            .setPositiveButton(host.tr("Download & Launch", "Unduh & Mainkan", "ダウンロードして起動"),
                                    (d, w) -> runDownload(game, savesDir, null, true, proceedLaunch))
                            .setNegativeButton(host.tr("Keep Local & Launch", "Pakai Lokal & Mainkan", "ローカルのまま起動"),
                                    (d, w) -> proceedLaunch.run())
                            .show());
                    return;
                }
            } catch (IOException ignored) { }
            host.activity().runOnUiThread(proceedLaunch);
        }, "arisa32-cloud-prelaunch").start();
    }

    void showCloudPanel() {
        showCloudPanel(false);
    }

    void showCloudPanel(boolean reconnect) {
        showCloudPanel(reconnect, null);
    }

    private void showCloudPanel(boolean reconnect, String signInProblem) {
        Arisa32Activity act = host.activity();
        if (act.isFinishing() || act.isDestroyed()) return;
        LinearLayout body = ArisaUi.column(act);
        GoogleDriveCloudClient.AccountInfo account = manager.drive().currentAccount();
        int pending = manager.pendingCount();

        addSection(body, host.tr("GOOGLE ACCOUNT", "AKUN GOOGLE", "GOOGLE アカウント"));
        if (signInProblem != null) {
            TextView notice = ArisaUi.text(act, signInProblem, 14, ArisaUi.GOLD);
            notice.setAccessibilityLiveRegion(TextView.ACCESSIBILITY_LIVE_REGION_POLITE);
            body.addView(notice);
            ArisaUi.gap(body, 8);
        }
        if (account == null) {
            body.addView(ArisaUi.text(act, host.tr(
                    "Connect your Google account to back up saves or play from your PC. You can leave automatic sync off.",
                    "Hubungkan akun Google untuk mencadangkan simpanan atau main dari PC. Sinkronisasi otomatis boleh tetap nonaktif.",
                    "Googleアカウントを接続すると、セーブのバックアップやPCからのプレイができます。自動同期はオフのままでも使えます。"),
                    13, ArisaUi.MUTED));
            ArisaUi.gap(body, 10);
            body.addView(ArisaUi.button(act,
                    host.tr("Sign in with Google", "Masuk dengan Google", "Googleでログイン"),
                    true, () -> { host.dismissSettings(); startGoogleSignIn(); }));
            ArisaUi.gap(body, 6);
        } else {
            if (reconnect) {
                body.addView(ArisaUi.text(act, account.label(), 14, ArisaUi.TEXT));
                ArisaUi.gap(body, 8);
                body.addView(ArisaUi.button(act, host.tr("Reconnect Google account", "Hubungkan ulang akun Google", "Googleアカウントを再接続"),
                        true, () -> reconnectAccount(account)));
            } else {
                addSettingRow(body,
                        host.tr("Signed in", "Tersambung", "ログイン中"),
                        account.label() + " · " + host.tr("Private appDataFolder", "Folder privat Google Drive", "専用 appDataFolder"),
                        this::startGoogleSignIn);
            }

            LinearLayout acctRow = new LinearLayout(act);
            acctRow.setOrientation(LinearLayout.HORIZONTAL);
            acctRow.setPadding(0, ArisaUi.dp(act, 2), 0, ArisaUi.dp(act, 8));
            Button switchBtn = ArisaUi.button(act,
                    host.tr("Switch Account", "Ganti Akun", "アカウント切替"), false, () -> {
                        host.dismissSettings();
                        startGoogleSignIn();
                    });
            Button signOutBtn = ArisaUi.dangerButton(act,
                    host.tr("Sign Out", "Keluar Akun", "ログアウト"), () -> {
                        host.dismissSettings();
                        confirmSignOut();
                    });
            LinearLayout.LayoutParams lp1 = new LinearLayout.LayoutParams(0, -2, 1f);
            lp1.rightMargin = ArisaUi.dp(act, 8);
            acctRow.addView(switchBtn, lp1);
            acctRow.addView(signOutBtn, new LinearLayout.LayoutParams(0, -2, 1f));
            body.addView(acctRow);
        }

        if (account != null) {
            addSection(body, host.tr("ACTIONS", "AKSI", "操作"));
            addSettingRow(body,
                    host.tr("Manage cloud saves", "Lihat & hapus save di Cloud", "クラウド上のセーブを管理"),
                    host.tr("View all games backed up in Google Drive & delete selected or all",
                            "Lihat daftar game yang tersimpan di Google Drive & hapus sebagian atau semua",
                            "Googleドライブに保存済みのタイトル一覧表示・選択削除・全削除"),
                    this::openCloudBackupsManager);
            if (!host.libraryEntries().isEmpty()) {
                String pendingText = pending > 0
                        ? host.tr(pending + " game(s) queued offline · tap to sync now",
                                  pending + " game di antrean offline · ketuk untuk sync sekarang",
                                  pending + "件の保留あり · タップで今すぐ同期")
                        : host.tr("Two-way sync for all games in your library",
                                  "Sinkronisasi dua arah semua game di daftar",
                                  "ライブラリ内の全ゲームを双方向同期");
                addSettingRow(body,
                        host.tr("Sync all games now", "Sinkronkan semua game", "全ゲームを今すぐ同期"),
                        pendingText,
                        this::syncAllGamesNow);
            }
        }

        addSection(body, host.tr("CLOUD SYNC SETTINGS", "PENGATURAN CLOUD SYNC", "クラウド同期設定"));
        addSettingRow(body,
                host.tr("Automatic sync", "Sinkronisasi otomatis", "自動同期"),
                manager.isEnabled()
                        ? host.tr("Enabled · encrypted backups in Google Drive",
                                  "Aktif · cadangan terenkripsi di Google Drive",
                                  "有効 · Googleドライブに暗号化保存")
                        : host.tr("Disabled", "Nonaktif", "無効"),
                () -> {
                    manager.setEnabled(!manager.isEnabled());
                    host.refreshLibraryIfVisible();
                    showCloudPanel();
                });

        addSettingRow(body,
                host.tr("When to sync", "Waktu sinkronisasi", "同期タイミング"),
                scheduleLabel(manager.schedule()),
                this::chooseSchedule);

        addSettingRow(body,
                host.tr("Network", "Jaringan", "ネットワーク"),
                manager.isWifiOnly()
                        ? host.tr("Wi-Fi only · tap to allow mobile data too",
                                  "Hanya Wi-Fi · ketuk agar bisa pakai paket data juga",
                                  "Wi-Fiのみ · タップでモバイル通信も許可")
                        : host.tr("Wi-Fi & Mobile data (Recommended) · queues when offline",
                                  "Wi-Fi & Paket Data (Disarankan) · antre saat offline",
                                  "Wi-Fi・モバイル通信（推奨）· オフライン時は自動保留"),
                this::chooseNetworkMode);

        addSettingRow(body,
                host.tr("Encryption mode", "Mode enkripsi", "暗号化モード"),
                manager.encryptionMode() == CloudSaveCrypto.MODE_PASSPHRASE
                        ? host.tr("Custom Passphrase (E2EE) · requires passphrase on new device",
                                  "Passphrase Kustom (E2EE) · perlu passphrase di HP baru",
                                  "カスタムパスフレーズ（E2EE）")
                        : host.tr("Automatic (Default) · encrypted in Drive, zero-password restore",
                                  "Otomatis (Bawaan) · terenkripsi di Drive, restore tanpa password",
                                  "自動モード（標準）· パスワード不要で復元"),
                this::chooseEncryptionMode);

        ArisaUi.gap(body, 6);
        body.addView(ArisaUi.text(act, host.tr(
                "All saves and preview images are compressed and AES-256-GCM encrypted on-device before upload to Google Drive's private appDataFolder. Switching accounts keeps local saves intact.",
                "Seluruh save beserta gambar preview dikompresi dan dienkripsi AES-256-GCM di perangkat sebelum diunggah ke folder privat appDataFolder Google Drive. Ganti akun tidak menghapus save lokal.",
                "すべてのセーブとプレビュー画像は端末内で圧縮・AES-256-GCM暗号化してから Google ドライブの専用領域に保存されます。アカウント切替後もローカルセーブは保持されます。"),
                12, ArisaUi.MUTED));

        host.showSheet(host.tr("Cloud Save (Google Drive)", "Cloud Save (Google Drive)", "クラウドセーブ（Googleドライブ）"), body);
    }

    void showGameCloudDialog(GameLibrary.Entry game) {
        if (game == null) return;
        File savesDir;
        try {
            savesDir = host.resolveSavesDir(game);
        } catch (IOException e) {
            host.notifyUser(e.getMessage());
            return;
        }
        final Arisa32Activity act = host.activity();
        final String titleId = titleIdFor(game);
        final long lastSync = manager.lastSyncTime(titleId, game.profile().getId(), game.language);
        final boolean autoOn = manager.isGameAutoSyncEnabled(game.id);
        final GoogleDriveCloudClient.AccountInfo account = manager.drive().currentAccount();

        LinearLayout body = ArisaUi.column(act);
        String statusLine = account == null
                ? host.tr("Not signed in to Google Drive", "Belum masuk akun Google Drive", "Googleドライブ未ログイン")
                : host.tr("Account: ", "Akun: ", "アカウント：") + account.label()
                  + "\n" + host.tr("Last sync: ", "Sinkron terakhir: ", "最終同期：")
                  + (lastSync > 0 ? formatTime(lastSync) : host.tr("Never", "Belum pernah", "未同期"));
        body.addView(ArisaUi.text(act, statusLine, 13, ArisaUi.MUTED));
        ArisaUi.gap(body, 10);

        addSection(body, host.tr("SYNC ACTIONS", "AKSI SINKRONISASI", "同期操作"));
        addSettingRow(body,
                host.tr("Two-way Sync (Smart)", "Sinkronisasi Dua Arah", "双方向同期"),
                host.tr("Compare local & cloud and sync whichever is newer",
                        "Bandingkan lokal & cloud lalu sinkronkan yang lebih baru",
                        "ローカルとクラウドを比較して新しい方を同期"),
                () -> requireSignedInThen(account, () -> runTwoWaySync(game, savesDir, null)));
        addSettingRow(body,
                host.tr("Upload to Cloud (Local -> Cloud)", "Upload ke Cloud (Lokal -> Cloud)", "クラウドへアップロード（端末→クラウド）"),
                host.tr("Encrypt and upload local saves from this phone to Google Drive",
                        "Enkripsi dan unggah save lokal dari HP ini ke Google Drive",
                        "端末のセーブを暗号化してGoogleドライブへ保存"),
                () -> requireSignedInThen(account, () -> runUpload(game, savesDir, null)));
        addSettingRow(body,
                host.tr("Download from Cloud (Cloud -> Local)", "Ambil dari Cloud (Cloud -> Lokal)", "クラウドから取得（クラウド→端末）"),
                host.tr("Restore cloud saves to this phone (backs up local saves first)",
                        "Pulihkan save cloud ke HP ini (save lokal dicadangkan dulu)",
                        "クラウドのセーブを端末へ復元（ローカルは自動退避）"),
                () -> requireSignedInThen(account, () -> confirmDownload(game, savesDir)));

        addSection(body, host.tr("GAME OPTIONS", "OPSI GAME", "ゲーム設定"));
        addSettingRow(body,
                host.tr("Auto-sync this game: ", "Auto-sync game ini: ", "このゲームの自動同期：")
                        + (autoOn ? host.tr("On", "Aktif", "オン") : host.tr("Off", "Nonaktif", "オフ")),
                host.tr("Toggle automatic cloud sync for this title",
                        "Aktifkan atau matikan auto-sync khusus game ini",
                        "このタイトルの自動同期を切り替え"),
                () -> {
                    manager.setGameAutoSyncEnabled(game.id, !autoOn);
                    host.notifyUser(host.tr("Per-game auto-sync updated.", "Auto-sync game diperbarui.", "自動同期設定を更新しました。"));
                    showGameCloudDialog(game);
                });
        addSettingRow(body,
                host.tr("Open Cloud Save settings", "Buka pengaturan Cloud Save", "クラウド設定を開く"),
                host.tr("Switch account, schedule, Wi-Fi only, or encryption mode",
                        "Ganti akun, jadwal sync, hanya Wi-Fi, atau mode enkripsi",
                        "アカウント切替・同期タイミング・暗号化設定"),
                this::showCloudPanel);

        host.showSheet(host.displayTitle(game) + " · Cloud Save", body);
    }

    private void requireSignedInThen(GoogleDriveCloudClient.AccountInfo account, Runnable action) {
        if (account == null) {
            host.notifyUser(host.tr("Sign in to Google Drive first.",
                    "Masuk ke Google Drive terlebih dahulu.", "先にGoogleドライブへログインしてください。"));
            startGoogleSignIn();
            return;
        }
        action.run();
    }

    private void reconnectAccount(GoogleDriveCloudClient.AccountInfo account) {
        host.dismissSettings();
        if (!manager.drive().isCurrent(account)) { showCloudPanel(); return; }
        startGoogleSignIn(account.email);
    }

    private void startGoogleSignIn() {
        startGoogleSignIn(null);
    }

    private void startGoogleSignIn(String email) {
        if (!manager.drive().isPlayServicesAvailable()) {
            showCloudPanel(email != null, host.tr(
                    "Google Play services is unavailable. Check that it’s enabled and up to date.",
                    "Layanan Google Play tidak tersedia. Pastikan layanan ini aktif dan sudah diperbarui.",
                    "Google Play 開発者サービスを利用できません。有効になっているか、最新版かをご確認ください。"));
            return;
        }
        try {
            var client = GoogleSignIn.getClient(host.activity(), GoogleDriveCloudClient.signInOptions(email));
            host.activity().startActivityForResult(client.getSignInIntent(),
                    email == null ? REQUEST_PICK_ACCOUNT : REQUEST_RECONNECT);
        } catch (RuntimeException e) {
            showCloudPanel(email != null, host.tr("Couldn’t open the account picker. Check Google Play services.",
                    "Pemilih akun tidak bisa dibuka. Periksa Layanan Google Play.",
                    "アカウント選択画面を開けませんでした。Google Play 開発者サービスを確認してください。"));
        }
    }

    private void authorizeAccount(String email, boolean reconnect, boolean canRequestConsent) {
        host.notifyUser(host.tr("Signing in to Google Drive…", "Masuk ke Google Drive…", "Googleドライブへログイン中…"));
        new Thread(() -> {
            try {
                GoogleDriveCloudClient.AccountInfo account = manager.drive().authorizeAccount(email);
                host.activity().runOnUiThread(() -> {
                    if (host.activity().isFinishing() || host.activity().isDestroyed()) return;
                    host.notifyUser(host.tr("Signed in as " + account.label(),
                            "Masuk sebagai " + account.label(), account.label() + " でログインしました"));
                    host.refreshLibraryIfVisible();
                    showCloudPanel();
                });
            } catch (GoogleDriveCloudClient.ConsentRequiredException e) {
                host.activity().runOnUiThread(() -> requestSignInConsent(email, reconnect,
                        canRequestConsent ? e.consentIntent : null));
            } catch (IOException | SecurityException e) {
                host.activity().runOnUiThread(() -> showCloudPanel(reconnect, driveSignInProblem(e)));
            }
        }, "arisa32-google-auth").start();
    }

    private void requestSignInConsent(String email, boolean reconnect, Intent consent) {
        if (host.activity().isFinishing() || host.activity().isDestroyed()) return;
        if (consent != null) {
            pendingAuthEmail = email;
            pendingReconnect = reconnect;
            try {
                host.activity().startActivityForResult(consent, REQUEST_SIGN_IN_CONSENT);
                return;
            } catch (RuntimeException e) {
                pendingAuthEmail = null;
                pendingReconnect = false;
            }
        }
        showCloudPanel(reconnect, host.tr("Google Drive still needs permission. Sign in again and allow access.",
                "Google Drive masih memerlukan izin. Masuk lagi dan izinkan akses.",
                "Googleドライブへのアクセス許可が必要です。もう一度ログインしてアクセスを許可してください。"));
    }

    private String driveSignInProblem(Exception error) {
        if (error instanceof GoogleDriveCloudClient.CloudHttpException http) {
            String message = http.isBusyOrRateLimited()
                    ? localizedError(CloudSyncManager.ErrorKind.SERVER_BUSY, http, false)
                    : host.tr("Google Drive rejected the request. Report this code to the developer.",
                            "Google Drive menolak permintaan. Laporkan kode ini kepada pengembang.",
                            "Googleドライブがリクエストを拒否しました。このコードを開発者にお知らせください。");
            return message + " (HTTP " + http.statusCode + ")";
        }
        if (CloudSyncManager.classifyError(error) == CloudSyncManager.ErrorKind.NETWORK_ERROR) {
            return localizedError(CloudSyncManager.ErrorKind.NETWORK_ERROR, null, false);
        }
        return host.tr("Google Drive couldn’t verify this account. Sign in again and check the Drive permission.",
                "Google Drive belum bisa memverifikasi akun ini. Masuk lagi dan periksa izin Drive.",
                "Googleドライブでアカウントを確認できませんでした。もう一度ログインして、アクセス許可を確認してください。");
    }

    private void confirmDownload(GameLibrary.Entry game, File savesDir) {
        host.dialog()
                .setTitle(host.tr("Download Cloud Save?", "Ambil Save dari Cloud?", "クラウドから取得しますか？"))
                .setMessage(host.tr(
                        "Local saves for " + host.displayTitle(game)
                                + " will be backed up automatically before restoring the cloud backup.",
                        "Save lokal untuk " + host.displayTitle(game)
                                + " akan otomatis dicadangkan terlebih dahulu sebelum memulihkan cadangan cloud.",
                        host.displayTitle(game) + "のローカルセーブは自動バックアップ後に復元されます。"))
                .setPositiveButton(host.tr("Download", "Ambil", "ダウンロード"),
                        (d, w) -> runDownload(game, savesDir, null, false, null))
                .setNegativeButton(host.tr("Cancel", "Batal", "キャンセル"), null)
                .show();
    }

    private void runTwoWaySync(GameLibrary.Entry game, File savesDir, char[] passphrase) {
        if (syncBusy) {
            host.notifyUser(host.tr("Cloud sync is already running.", "Sinkronisasi sedang berjalan.", "同期処理中です。"));
            return;
        }
        syncBusy = true;
        host.notifyUser(host.tr("Syncing with Google Drive…", "Menyinkronkan dengan Google Drive…", "Googleドライブと同期中…"));
        new Thread(() -> {
            try {
                CloudSyncManager.SyncResult res = manager.syncTwoWay(
                        savesDir, titleIdFor(game), game.profile(), game.language, passphrase);
                manager.removePending(game.id, game.language);
                host.activity().runOnUiThread(() -> {
                    syncBusy = false;
                    if (res.outcome == CloudSyncManager.Outcome.CONFLICT) {
                        showConflictDialog(game, savesDir, res, passphrase);
                    } else {
                        host.notifyUser(localizedOutcome(res));
                        host.refreshLibraryIfVisible();
                    }
                });
            } catch (GoogleDriveCloudClient.ConsentRequiredException e) {
                host.activity().runOnUiThread(() -> {
                    syncBusy = false;
                    pendingConsentRetry = () -> runTwoWaySync(game, savesDir, passphrase);
                    host.activity().startActivityForResult(e.consentIntent, REQUEST_DRIVE_CONSENT);
                });
            } catch (CloudSaveCrypto.PassphraseRequiredException | CloudSaveCrypto.WrongPassphraseException e) {
                host.activity().runOnUiThread(() -> {
                    syncBusy = false;
                    promptPassphraseForAction(e.getMessage(), pass -> runTwoWaySync(game, savesDir, pass));
                });
            } catch (IOException e) {
                host.activity().runOnUiThread(() -> {
                    syncBusy = false;
                    handleActionError(game, savesDir, e, true);
                });
            }
        }, "arisa32-cloud-sync").start();
    }

    private void runUpload(GameLibrary.Entry game, File savesDir, char[] passphrase) {
        if (syncBusy) {
            host.notifyUser(host.tr("Cloud sync is already running.", "Sinkronisasi sedang berjalan.", "同期処理中です。"));
            return;
        }
        syncBusy = true;
        host.notifyUser(host.tr("Uploading saves to Google Drive…", "Mengunggah save ke Google Drive…", "アップロード中…"));
        new Thread(() -> {
            try {
                CloudSyncManager.SyncResult res = manager.uploadForce(
                        savesDir, titleIdFor(game), game.profile(), game.language, passphrase);
                manager.removePending(game.id, game.language);
                host.activity().runOnUiThread(() -> {
                    syncBusy = false;
                    host.notifyUser(localizedOutcome(res));
                    host.refreshLibraryIfVisible();
                });
            } catch (GoogleDriveCloudClient.ConsentRequiredException e) {
                host.activity().runOnUiThread(() -> {
                    syncBusy = false;
                    pendingConsentRetry = () -> runUpload(game, savesDir, passphrase);
                    host.activity().startActivityForResult(e.consentIntent, REQUEST_DRIVE_CONSENT);
                });
            } catch (CloudSaveCrypto.PassphraseRequiredException e) {
                host.activity().runOnUiThread(() -> {
                    syncBusy = false;
                    promptPassphraseForAction(e.getMessage(), pass -> runUpload(game, savesDir, pass));
                });
            } catch (IOException e) {
                host.activity().runOnUiThread(() -> {
                    syncBusy = false;
                    handleActionError(game, savesDir, e, true);
                });
            }
        }, "arisa32-cloud-upload").start();
    }

    private void runDownload(GameLibrary.Entry game, File savesDir, char[] passphrase,
                             boolean mergeReadLines, Runnable afterSuccess) {
        if (syncBusy) {
            host.notifyUser(host.tr("Cloud sync is already running.", "Sinkronisasi sedang berjalan.", "同期処理中です。"));
            return;
        }
        syncBusy = true;
        host.notifyUser(host.tr("Downloading saves from Google Drive…", "Mengunduh save dari Google Drive…", "ダウンロード中…"));
        new Thread(() -> {
            try {
                CloudSyncManager.SyncResult res = manager.downloadForce(
                        savesDir, titleIdFor(game), game.profile(), game.language, passphrase, mergeReadLines);
                manager.removePending(game.id, game.language);
                host.activity().runOnUiThread(() -> {
                    syncBusy = false;
                    host.notifyUser(localizedOutcome(res));
                    host.refreshLibraryIfVisible();
                    if (afterSuccess != null) afterSuccess.run();
                });
            } catch (GoogleDriveCloudClient.ConsentRequiredException e) {
                host.activity().runOnUiThread(() -> {
                    syncBusy = false;
                    pendingConsentRetry = () -> runDownload(game, savesDir, passphrase, mergeReadLines, afterSuccess);
                    host.activity().startActivityForResult(e.consentIntent, REQUEST_DRIVE_CONSENT);
                });
            } catch (CloudSaveCrypto.PassphraseRequiredException | CloudSaveCrypto.WrongPassphraseException e) {
                host.activity().runOnUiThread(() -> {
                    syncBusy = false;
                    promptPassphraseForAction(e.getMessage(),
                            pass -> runDownload(game, savesDir, pass, mergeReadLines, afterSuccess));
                });
            } catch (CloudSyncManager.NoExactBackupException e) {
                host.activity().runOnUiThread(() -> {
                    syncBusy = false;
                    if (!e.alternateLanguages.isEmpty()) {
                        offerAlternateLanguageRestore(game, savesDir, e.alternateLanguages, passphrase, mergeReadLines, afterSuccess);
                    } else {
                        host.notifyUser(host.tr(
                                "No cloud save backup found for " + host.displayTitle(game) + ".",
                                "Tidak ada cadangan cloud untuk " + host.displayTitle(game) + ".",
                                host.displayTitle(game) + " のクラウドバックアップが見つかりません。"));
                    }
                });
            } catch (IOException e) {
                host.activity().runOnUiThread(() -> {
                    syncBusy = false;
                    handleActionError(null, null, e, false);
                });
            }
        }, "arisa32-cloud-download").start();
    }

    private void offerAlternateLanguageRestore(GameLibrary.Entry game, File savesDir,
                                               List<CloudSyncManager.RemoteBackupInfo> alternates,
                                               char[] passphrase, boolean mergeReadLines, Runnable afterSuccess) {
        if (alternates.size() == 1) {
            CloudSyncManager.RemoteBackupInfo alt = alternates.get(0);
            String activeBadge = game.language != null ? game.language.toUpperCase(Locale.ROOT) : "JP";
            String altBadge = alt.languageBadge().isEmpty() ? "?" : alt.languageBadge();
            host.dialog()
                    .setTitle(host.tr("Restore from [" + altBadge + "] Backup?",
                            "Pulihkan dari Backup [" + altBadge + "]?",
                            "[" + altBadge + "] バックアップから復元しますか？"))
                    .setMessage(host.tr(
                            "No backup found for " + host.displayTitle(game) + " [" + activeBadge + "], "
                                    + "but a [" + altBadge + "] backup exists (" + formatBackupMeta(alt) + ").\n\n"
                                    + "Destination:\n" + savesDir.getAbsolutePath(),
                            "Backup untuk " + host.displayTitle(game) + " [" + activeBadge + "] tidak ditemukan, "
                                    + "tetapi ditemukan backup [" + altBadge + "] (" + formatBackupMeta(alt) + ").\n\n"
                                    + "Folder tujuan:\n" + savesDir.getAbsolutePath(),
                            host.displayTitle(game) + " [" + activeBadge + "] のバックアップはありませんが、[" + altBadge
                                    + "] のバックアップが見つかりました（" + formatBackupMeta(alt) + "）。復元しますか？"))
                    .setPositiveButton(host.tr("Restore", "Pulihkan", "復元"),
                            (d, w) -> runDownloadSpecific(alt, game, savesDir, passphrase, mergeReadLines, afterSuccess))
                    .setNegativeButton(host.tr("Cancel", "Batal", "キャンセル"), null)
                    .show();
            return;
        }
        String[] labels = new String[alternates.size()];
        for (int i = 0; i < alternates.size(); i++) {
            labels[i] = formatBackupMeta(alternates.get(i));
        }
        host.dialog()
                .setTitle(host.tr("Choose Backup to Restore", "Pilih Backup untuk Dipulihkan", "復元するバックアップを選択"))
                .setItems(labels, (d, which) -> runDownloadSpecific(
                        alternates.get(which), game, savesDir, passphrase, mergeReadLines, afterSuccess))
                .setNegativeButton(host.tr("Cancel", "Batal", "キャンセル"), null)
                .show();
    }

    private void runDownloadSpecific(CloudSyncManager.RemoteBackupInfo backup, GameLibrary.Entry game, File savesDir,
                                     char[] passphrase, boolean mergeReadLines, Runnable afterSuccess) {
        if (syncBusy) {
            host.notifyUser(host.tr("Cloud sync is already running.", "Sinkronisasi sedang berjalan.", "同期処理中です。"));
            return;
        }
        syncBusy = true;
        host.notifyUser(host.tr("Restoring saves from Google Drive…", "Memulihkan save dari Google Drive…", "Googleドライブから復元中…"));
        new Thread(() -> {
            try {
                CloudSyncManager.SyncResult res = manager.downloadSpecificBackup(
                        backup, savesDir, titleIdFor(game), game.profile(), game.language, passphrase, mergeReadLines);
                manager.removePending(game.id, game.language);
                host.activity().runOnUiThread(() -> {
                    syncBusy = false;
                    host.notifyUser(localizedOutcome(res));
                    host.refreshLibraryIfVisible();
                    if (afterSuccess != null) afterSuccess.run();
                });
            } catch (GoogleDriveCloudClient.ConsentRequiredException e) {
                host.activity().runOnUiThread(() -> {
                    syncBusy = false;
                    pendingConsentRetry = () -> runDownloadSpecific(backup, game, savesDir, passphrase, mergeReadLines, afterSuccess);
                    host.activity().startActivityForResult(e.consentIntent, REQUEST_DRIVE_CONSENT);
                });
            } catch (CloudSaveCrypto.PassphraseRequiredException | CloudSaveCrypto.WrongPassphraseException e) {
                host.activity().runOnUiThread(() -> {
                    syncBusy = false;
                    promptPassphraseForAction(e.getMessage(),
                            pass -> runDownloadSpecific(backup, game, savesDir, pass, mergeReadLines, afterSuccess));
                });
            } catch (IOException e) {
                host.activity().runOnUiThread(() -> {
                    syncBusy = false;
                    handleActionError(null, null, e, false);
                });
            }
        }, "arisa32-cloud-restore").start();
    }

    private void openCloudBackupsManager() {
        if (syncBusy) {
            host.notifyUser(host.tr("Cloud sync is already running.", "Sinkronisasi sedang berjalan.", "同期処理中です。"));
            return;
        }
        syncBusy = true;
        host.notifyUser(host.tr("Loading cloud saves from Google Drive…",
                "Memuat daftar save dari Google Drive…", "Googleドライブから一覧を取得中…"));
        new Thread(() -> {
            try {
                List<CloudSyncManager.RemoteBackupInfo> backups = manager.listCloudBackups();
                host.activity().runOnUiThread(() -> {
                    syncBusy = false;
                    showCloudBackupsSheet(backups);
                });
            } catch (GoogleDriveCloudClient.ConsentRequiredException e) {
                host.activity().runOnUiThread(() -> {
                    syncBusy = false;
                    pendingConsentRetry = this::openCloudBackupsManager;
                    host.activity().startActivityForResult(e.consentIntent, REQUEST_DRIVE_CONSENT);
                });
            } catch (IOException e) {
                host.activity().runOnUiThread(() -> {
                    syncBusy = false;
                    handleActionError(null, null, e, false);
                });
            }
        }, "arisa32-cloud-list").start();
    }

    private void showCloudBackupsSheet(List<CloudSyncManager.RemoteBackupInfo> backups) {
        Arisa32Activity act = host.activity();
        LinearLayout body = ArisaUi.column(act);
        GoogleDriveCloudClient.AccountInfo account = manager.drive().currentAccount();
        long totalBytes = 0L;
        for (CloudSyncManager.RemoteBackupInfo b : backups) totalBytes += Math.max(0L, b.sizeBytes);

        String headerText = (account != null ? account.label() + "\n" : "")
                + host.tr(backups.size() + " saved game(s) in Google Drive · " + formatSize(totalBytes),
                          backups.size() + " save game tersimpan di Google Drive · " + formatSize(totalBytes),
                          "Googleドライブに " + backups.size() + " 件保存済み · " + formatSize(totalBytes));
        body.addView(ArisaUi.text(act, headerText, 13, ArisaUi.MUTED));
        ArisaUi.gap(body, 10);

        if (backups.isEmpty()) {
            body.addView(ArisaUi.text(act, host.tr(
                    "No cloud saves found in this Google account yet.",
                    "Belum ada save game yang tersimpan di akun Google Drive ini.",
                    "このGoogleアカウントにはまだクラウドセーブがありません。"), 14, ArisaUi.TEXT));
            ArisaUi.gap(body, 12);
            body.addView(ArisaUi.button(act,
                    host.tr("Back to Cloud Save", "Kembali ke Cloud Save", "クラウド設定へ戻る"),
                    false, () -> { host.dismissSettings(); showCloudPanel(); }));
            host.showSheet(host.tr("Cloud Backups", "Save di Cloud", "クラウド上のセーブ"), body);
            return;
        }

        final boolean[] checked = new boolean[backups.size()];
        final CheckBox[] boxes = new CheckBox[backups.size()];
        final LinearLayout[] rows = new LinearLayout[backups.size()];
        final Button[] deleteSelectedRef = new Button[1];
        final Button[] toggleAllRef = new Button[1];

        Runnable refreshSelectionUi = () -> {
            int count = countSelected(checked);
            if (deleteSelectedRef[0] != null) {
                deleteSelectedRef[0].setText(count > 0
                        ? host.tr("Delete Selected (" + count + ")", "Hapus Terpilih (" + count + ")", "選択を削除 (" + count + ")")
                        : host.tr("Delete Selected", "Hapus Terpilih", "選択を削除"));
                deleteSelectedRef[0].setAlpha(count > 0 ? 1f : 0.55f);
            }
            if (toggleAllRef[0] != null) {
                boolean allSelected = count == backups.size();
                toggleAllRef[0].setText(allSelected
                        ? host.tr("Clear Selection", "Batal Pilih Semua", "選択解除")
                        : host.tr("Select All (" + backups.size() + ")", "Pilih Semua (" + backups.size() + ")", "すべて選択 (" + backups.size() + ")"));
            }
            for (int i = 0; i < rows.length; i++) {
                if (rows[i] != null) {
                    rows[i].setBackground(ArisaUi.ripple(act, checked[i] ? 0xd81f334a : 0xd0182230, 8));
                }
            }
        };

        LinearLayout topControls = new LinearLayout(act);
        topControls.setOrientation(LinearLayout.HORIZONTAL);
        topControls.setPadding(0, 0, 0, ArisaUi.dp(act, 8));
        Button toggleAllBtn = ArisaUi.button(act, "", false, () -> {
            boolean selectAll = countSelected(checked) < backups.size();
            for (int i = 0; i < checked.length; i++) {
                checked[i] = selectAll;
                if (boxes[i] != null) boxes[i].setChecked(selectAll);
            }
            refreshSelectionUi.run();
        });
        toggleAllRef[0] = toggleAllBtn;
        Button refreshBtn = ArisaUi.button(act,
                host.tr("Refresh", "Muat Ulang", "更新"), false, () -> {
                    host.dismissSettings();
                    openCloudBackupsManager();
                });
        LinearLayout.LayoutParams topLp1 = new LinearLayout.LayoutParams(0, -2, 1f);
        topLp1.rightMargin = ArisaUi.dp(act, 8);
        topControls.addView(toggleAllBtn, topLp1);
        topControls.addView(refreshBtn, new LinearLayout.LayoutParams(-2, -2));
        body.addView(topControls);

        String appLang = host.appLanguage();
        for (int i = 0; i < backups.size(); i++) {
            final int index = i;
            CloudSyncManager.RemoteBackupInfo item = backups.get(i);
            LinearLayout row = new LinearLayout(act);
            row.setOrientation(LinearLayout.HORIZONTAL);
            row.setGravity(Gravity.CENTER_VERTICAL);
            row.setPadding(ArisaUi.dp(act, 10), ArisaUi.dp(act, 10), ArisaUi.dp(act, 14), ArisaUi.dp(act, 10));
            row.setMinimumHeight(ArisaUi.dp(act, 52));
            row.setBackground(ArisaUi.ripple(act, 0xd0182230, 8));

            CheckBox cb = new CheckBox(act);
            cb.setButtonTintList(ColorStateList.valueOf(ArisaUi.CYAN));
            cb.setClickable(false);
            cb.setFocusable(false);
            LinearLayout.LayoutParams cbLp = new LinearLayout.LayoutParams(-2, -2);
            cbLp.rightMargin = ArisaUi.dp(act, 8);
            row.addView(cb, cbLp);

            LinearLayout info = ArisaUi.column(act);
            TextView titleView = ArisaUi.text(act, item.displayTitle(appLang), 14, ArisaUi.TEXT);
            titleView.setTypeface(Typeface.create("sans-serif-medium", Typeface.BOLD));
            info.addView(titleView);
            ArisaUi.gap(info, 3);
            info.addView(ArisaUi.text(act, formatBackupMeta(item), 12, ArisaUi.MUTED));
            row.addView(info, new LinearLayout.LayoutParams(0, -2, 1f));

            Button restoreBtn = ArisaUi.button(act,
                    host.tr("Restore", "Pulihkan", "復元"), false,
                    () -> startRestoreFromCloudList(item));
            restoreBtn.setTextColor(ArisaUi.CYAN);
            restoreBtn.setTextSize(12);
            restoreBtn.setPadding(ArisaUi.dp(act, 12), ArisaUi.dp(act, 6), ArisaUi.dp(act, 12), ArisaUi.dp(act, 6));
            LinearLayout.LayoutParams resLp = new LinearLayout.LayoutParams(-2, -2);
            resLp.leftMargin = ArisaUi.dp(act, 8);
            row.addView(restoreBtn, resLp);

            row.setOnClickListener(v -> {
                checked[index] = !checked[index];
                cb.setChecked(checked[index]);
                refreshSelectionUi.run();
            });
            boxes[i] = cb;
            rows[i] = row;
            body.addView(row);
            ArisaUi.gap(body, 6);
        }

        ArisaUi.gap(body, 6);
        LinearLayout dangerRow = new LinearLayout(act);
        dangerRow.setOrientation(LinearLayout.HORIZONTAL);
        Button deleteSelBtn = ArisaUi.dangerButton(act, "", () -> {
            List<CloudSyncManager.RemoteBackupInfo> picked = collectSelected(backups, checked);
            if (picked.isEmpty()) {
                host.notifyUser(host.tr("Select at least one cloud save to delete.",
                        "Pilih minimal satu save cloud yang ingin dihapus.",
                        "削除するクラウドセーブを1件以上選択してください。"));
                return;
            }
            confirmDeleteCloudBackups(picked, false);
        });
        deleteSelectedRef[0] = deleteSelBtn;
        Button deleteAllBtn = ArisaUi.dangerButton(act,
                host.tr("Delete All", "Hapus Semua", "すべて削除"),
                () -> confirmDeleteCloudBackups(new ArrayList<>(backups), true));
        LinearLayout.LayoutParams delLp = new LinearLayout.LayoutParams(0, -2, 1f);
        delLp.rightMargin = ArisaUi.dp(act, 8);
        dangerRow.addView(deleteSelBtn, delLp);
        dangerRow.addView(deleteAllBtn, new LinearLayout.LayoutParams(0, -2, 1f));
        body.addView(dangerRow);

        ArisaUi.gap(body, 8);
        body.addView(ArisaUi.text(act, host.tr(
                "Tap Restore to download saves into the matching game's current folder (even if renamed or moved). Deleting removes only the Google Drive copy.",
                "Ketuk Pulihkan untuk mengunduh save ke folder game yang cocok saat ini (walau nama folder diubah atau dipindah). Hapus hanya menghapus salinan di Google Drive.",
                "「復元」で一致するゲームの現在のフォルダへ直接復元できます（フォルダ名や場所が変わっていても自動判別）。削除はクラウド上のみ消去されます。"), 12, ArisaUi.MUTED));

        refreshSelectionUi.run();
        host.showSheet(host.tr("Cloud Backups", "Save di Cloud", "クラウド上のセーブ"), body);
    }

    private void startRestoreFromCloudList(CloudSyncManager.RemoteBackupInfo backup) {
        List<GameLibrary.Entry> matches = findMatchingLibraryGames(backup);
        String backupTitle = backup.displayTitle(host.appLanguage());
        if (matches.isEmpty()) {
            host.dialog()
                    .setTitle(host.tr("Game Not in Library", "Game Belum Ada di Koleksi", "ライブラリに未登録"))
                    .setMessage(host.tr(
                            backupTitle + " is not in your Game Library yet.\n\n"
                                    + "Tap + ADD GAME first to add the game folder (any folder name or location works), then tap Restore again.",
                            backupTitle + " belum ada di daftar koleksi HP ini.\n\n"
                                    + "Tambahkan folder game-nya dulu lewat + ADD GAME (nama folder dan lokasinya bebas), lalu ketuk Pulihkan lagi.",
                            backupTitle + " がライブラリに登録されていません。\n\n先に「+ ADD GAME」でゲームフォルダを追加してから復元してください。"))
                    .setPositiveButton(host.tr("OK", "Oke", "OK"), null)
                    .show();
            return;
        }
        if (matches.size() == 1) {
            confirmRestoreIntoGame(backup, matches.get(0));
            return;
        }
        String[] labels = new String[matches.size()];
        for (int i = 0; i < matches.size(); i++) {
            GameLibrary.Entry g = matches.get(i);
            labels[i] = host.displayTitle(g) + "\n" + (g.path != null ? g.path : "");
        }
        host.dialog()
                .setTitle(host.tr("Choose Target Game Folder", "Pilih Folder Game Tujuan", "復元先のフォルダを選択"))
                .setItems(labels, (d, which) -> confirmRestoreIntoGame(backup, matches.get(which)))
                .setNegativeButton(host.tr("Cancel", "Batal", "キャンセル"), null)
                .show();
    }

    private void confirmRestoreIntoGame(CloudSyncManager.RemoteBackupInfo backup, GameLibrary.Entry game) {
        File savesDir;
        try {
            savesDir = host.resolveSavesDir(game);
        } catch (IOException e) {
            host.notifyUser(e.getMessage());
            return;
        }
        String backupTitle = backup.displayTitle(host.appLanguage());
        host.dialog()
                .setTitle(host.tr("Restore Cloud Save?", "Pulihkan Save dari Cloud?", "クラウドから復元しますか？"))
                .setMessage(host.tr(
                        "Restore " + backupTitle + " (" + formatBackupMeta(backup) + ") into:\n\n"
                                + savesDir.getAbsolutePath()
                                + "\n\nExisting local saves will be backed up automatically first.",
                        "Pulihkan " + backupTitle + " (" + formatBackupMeta(backup) + ") ke folder:\n\n"
                                + savesDir.getAbsolutePath()
                                + "\n\nSave lokal yang ada akan dicadangkan otomatis terlebih dahulu.",
                        backupTitle + "（" + formatBackupMeta(backup) + "）を次のフォルダへ復元します：\n\n"
                                + savesDir.getAbsolutePath()))
                .setPositiveButton(host.tr("Restore", "Pulihkan", "復元"), (d, w) -> {
                    host.dismissSettings();
                    runDownloadSpecific(backup, game, savesDir, null, false, null);
                })
                .setNegativeButton(host.tr("Cancel", "Batal", "キャンセル"), null)
                .show();
    }

    private List<GameLibrary.Entry> findMatchingLibraryGames(CloudSyncManager.RemoteBackupInfo backup) {
        List<GameLibrary.Entry> out = new ArrayList<>();
        for (GameLibrary.Entry entry : host.libraryEntries()) {
            if (CloudSyncManager.matchesGameIdentity(backup, titleIdFor(entry), entry.profile())) {
                out.add(entry);
            }
        }
        return out;
    }

    private void confirmDeleteCloudBackups(List<CloudSyncManager.RemoteBackupInfo> targets, boolean all) {
        StringBuilder preview = new StringBuilder();
        String appLang = host.appLanguage();
        int shown = Math.min(targets.size(), 6);
        for (int i = 0; i < shown; i++) {
            CloudSyncManager.RemoteBackupInfo b = targets.get(i);
            preview.append("• ").append(b.displayTitle(appLang));
            String lang = b.languageBadge();
            if (!lang.isEmpty()) preview.append(" [").append(lang).append("]");
            preview.append('\n');
        }
        if (targets.size() > shown) {
            preview.append("• +").append(targets.size() - shown)
                    .append(host.tr(" more", " lainnya", " 件")).append('\n');
        }

        String title = all
                ? host.tr("Delete ALL Cloud Saves?", "Hapus SEMUA Save di Cloud?", "クラウドセーブをすべて削除しますか？")
                : host.tr("Delete Selected Cloud Saves?", "Hapus Save Cloud Terpilih?", "選択したクラウドセーブを削除しますか？");
        String message = host.tr(
                "Remove " + targets.size() + " backup(s) from Google Drive?\n\n" + preview
                        + "\nLocal saves on this phone will NOT be deleted.",
                "Hapus " + targets.size() + " cadangan save dari Google Drive?\n\n" + preview
                        + "\nSave lokal di HP ini TIDAK akan terhapus.",
                "Googleドライブから " + targets.size() + " 件のバックアップを削除しますか？\n\n" + preview
                        + "\n端末内のローカルセーブは削除されません。");

        host.dialog()
                .setTitle(title)
                .setMessage(message)
                .setPositiveButton(host.tr("Delete", "Hapus", "削除"), (d, w) -> {
                    host.dismissSettings();
                    runDeleteCloudBackups(targets);
                })
                .setNegativeButton(host.tr("Cancel", "Batal", "キャンセル"), null)
                .show();
    }

    private void runDeleteCloudBackups(List<CloudSyncManager.RemoteBackupInfo> targets) {
        if (syncBusy) {
            host.notifyUser(host.tr("Cloud sync is already running.", "Sinkronisasi sedang berjalan.", "同期処理中です。"));
            return;
        }
        syncBusy = true;
        host.notifyUser(host.tr("Deleting cloud saves from Google Drive…",
                "Menghapus save dari Google Drive…", "Googleドライブから削除中…"));
        new Thread(() -> {
            try {
                int removed = manager.deleteCloudBackups(targets);
                List<CloudSyncManager.RemoteBackupInfo> remaining = manager.listCloudBackups();
                host.activity().runOnUiThread(() -> {
                    syncBusy = false;
                    host.notifyUser(host.tr(
                            "Deleted " + removed + " cloud save(s) from Google Drive.",
                            removed + " save cloud dihapus dari Google Drive.",
                            "Googleドライブから " + removed + " 件削除しました。"));
                    host.refreshLibraryIfVisible();
                    showCloudBackupsSheet(remaining);
                });
            } catch (GoogleDriveCloudClient.ConsentRequiredException e) {
                host.activity().runOnUiThread(() -> {
                    syncBusy = false;
                    pendingConsentRetry = () -> runDeleteCloudBackups(targets);
                    host.activity().startActivityForResult(e.consentIntent, REQUEST_DRIVE_CONSENT);
                });
            } catch (IOException e) {
                host.activity().runOnUiThread(() -> {
                    syncBusy = false;
                    handleActionError(null, null, e, false);
                });
            }
        }, "arisa32-cloud-delete").start();
    }

    private String formatBackupMeta(CloudSyncManager.RemoteBackupInfo item) {
        List<String> parts = new ArrayList<>();
        String lang = item.languageBadge();
        if (!lang.isEmpty()) parts.add("[" + lang + "]");
        if (item.fileCount > 0) {
            parts.add(host.tr(item.fileCount + " files", item.fileCount + " berkas", item.fileCount + "件"));
        }
        if (item.sizeBytes > 0) parts.add(formatSize(item.sizeBytes));
        if (item.updatedAt > 0) parts.add(formatTime(item.updatedAt));
        if (item.encryptionMode == CloudSaveCrypto.MODE_PASSPHRASE) parts.add("E2EE");
        StringBuilder sb = new StringBuilder();
        for (int i = 0; i < parts.size(); i++) {
            if (i > 0) sb.append(" · ");
            sb.append(parts.get(i));
        }
        return sb.toString();
    }

    private static int countSelected(boolean[] flags) {
        int c = 0;
        for (boolean f : flags) if (f) c++;
        return c;
    }

    private static List<CloudSyncManager.RemoteBackupInfo> collectSelected(
            List<CloudSyncManager.RemoteBackupInfo> all, boolean[] flags) {
        List<CloudSyncManager.RemoteBackupInfo> out = new ArrayList<>();
        for (int i = 0; i < all.size() && i < flags.length; i++) {
            if (flags[i]) out.add(all.get(i));
        }
        return out;
    }

    private static String formatSize(long bytes) {
        if (bytes < 1024L) return bytes + " B";
        if (bytes < 1024L * 1024L) return String.format(Locale.US, "%.1f KB", bytes / 1024.0);
        return String.format(Locale.US, "%.2f MB", bytes / (1024.0 * 1024.0));
    }

    private void syncAllGamesNow() {
        if (syncBusy) {
            host.notifyUser(host.tr("Cloud sync is already running.", "Sinkronisasi sedang berjalan.", "同期処理中です。"));
            return;
        }
        List<GameLibrary.Entry> games = host.libraryEntries();
        if (games.isEmpty()) return;
        syncBusy = true;
        host.notifyUser(host.tr("Syncing all games…", "Menyinkronkan semua game…", "全ゲーム同期中…"));
        new Thread(() -> {
            int ok = 0, conflicts = 0;
            String firstError = null;
            for (GameLibrary.Entry g : games) {
                if (!manager.isGameAutoSyncEnabled(g.id)) continue;
                try {
                    File dir = host.resolveSavesDir(g);
                    CloudSyncManager.SyncResult res = manager.syncTwoWay(
                            dir, titleIdFor(g), g.profile(), g.language, manager.savedPassphrase());
                    if (res.outcome == CloudSyncManager.Outcome.CONFLICT) {
                        conflicts++;
                    } else {
                        manager.removePending(g.id, g.language);
                        ok++;
                    }
                } catch (IOException e) {
                    if (firstError == null) firstError = host.displayTitle(g) + ": " + e.getMessage();
                }
            }
            final int fOk = ok, fConf = conflicts;
            final String fErr = firstError;
            host.activity().runOnUiThread(() -> {
                syncBusy = false;
                String msg = host.tr(
                        "Synced " + fOk + " game(s)" + (fConf > 0 ? " · " + fConf + " conflict(s) (open MANAGE -> Cloud Save)" : ""),
                        fOk + " game tersinkron" + (fConf > 0 ? " · " + fConf + " konflik (buka KELOLA -> Cloud Save)" : ""),
                        fOk + "件同期" + (fConf > 0 ? " · 競合" + fConf + "件（管理→Cloud Saveで確認）" : ""));
                if (fErr != null) msg += " · " + fErr;
                host.notifyUser(msg);
                host.refreshLibraryIfVisible();
            });
        }, "arisa32-cloud-sync-all").start();
    }

    private void showConflictDialog(GameLibrary.Entry game, File savesDir,
                                    CloudSyncManager.SyncResult conflict, char[] passphrase) {
        String details = host.tr(
                "Both local and Google Drive saves changed for " + host.displayTitle(game) + ".\n\n"
                        + "Local: " + conflict.localFileCount + " files (" + formatTime(conflict.localUpdatedAt) + ")\n"
                        + "Cloud: " + conflict.remoteFileCount + " files (" + formatTime(conflict.remoteUpdatedAt) + ")\n\n"
                        + "Choosing Cloud automatically saves a local safety backup first.",
                "Save lokal dan Google Drive sama-sama berubah untuk " + host.displayTitle(game) + ".\n\n"
                        + "Lokal: " + conflict.localFileCount + " berkas (" + formatTime(conflict.localUpdatedAt) + ")\n"
                        + "Cloud: " + conflict.remoteFileCount + " berkas (" + formatTime(conflict.remoteUpdatedAt) + ")\n\n"
                        + "Memilih Cloud otomatis membuat cadangan lokal lebih dulu.",
                host.displayTitle(game) + "のローカルとクラウド両方に変更があります。\n\n"
                        + "ローカル：" + conflict.localFileCount + "件（" + formatTime(conflict.localUpdatedAt) + "）\n"
                        + "クラウド：" + conflict.remoteFileCount + "件（" + formatTime(conflict.remoteUpdatedAt) + "）");
        host.dialog()
                .setTitle(host.tr("Cloud Save Conflict", "Konflik Cloud Save", "クラウドセーブの競合"))
                .setMessage(details)
                .setPositiveButton(host.tr("Use Local (Upload)", "Pakai Lokal (Upload)", "ローカルを優先"),
                        (d, w) -> runUpload(game, savesDir, passphrase))
                .setNeutralButton(host.tr("Use Cloud (Backup Local)", "Pakai Cloud (Backup Lokal)", "クラウドを優先"),
                        (d, w) -> runDownload(game, savesDir, passphrase, true, null))
                .setNegativeButton(host.tr("Cancel", "Batal", "キャンセル"), null)
                .show();
    }

    private void confirmSignOut() {
        host.dialog()
                .setTitle(host.tr("Sign out of Google Drive?", "Keluar dari akun Google Drive?", "Googleドライブからログアウトしますか？"))
                .setMessage(host.tr(
                        "All local save files on this device will remain untouched. You can sign in with another account anytime to upload them.",
                        "Semua berkas save lokal di HP ini tetap aman dan tidak dihapus. Kamu bisa masuk dengan akun lain kapan saja untuk mengunggahnya.",
                        "端末内のローカルセーブはすべて保持されます。別のアカウントでログインしてアップロードできます。"))
                .setPositiveButton(host.tr("Sign Out", "Keluar", "ログアウト"), (d, w) -> {
                    manager.signOutKeepLocalSaves();
                    host.refreshLibraryIfVisible();
                    showCloudPanel();
                })
                .setNegativeButton(host.tr("Cancel", "Batal", "キャンセル"), null)
                .show();
    }

    private void chooseNetworkMode() {
        String[] labels = {
                host.tr("Wi-Fi & Mobile data (Recommended)",
                        "Wi-Fi & Paket Data (Disarankan)",
                        "Wi-Fi・モバイル通信（推奨）"),
                host.tr("Wi-Fi only",
                        "Hanya Wi-Fi",
                        "Wi-Fiのみ")
        };
        host.dialog()
                .setTitle(host.tr("Sync network", "Jaringan sinkronisasi", "同期ネットワーク"))
                .setSingleChoiceItems(labels, manager.isWifiOnly() ? 1 : 0, (d, which) -> {
                    manager.setWifiOnly(which == 1);
                    d.dismiss();
                    showCloudPanel();
                })
                .setNegativeButton(host.tr("Cancel", "Batal", "キャンセル"), null)
                .show();
    }

    private void chooseSchedule() {
        String[] labels = {
                scheduleLabel(CloudSyncManager.SCHEDULE_MANUAL),
                scheduleLabel(CloudSyncManager.SCHEDULE_ON_EXIT),
                scheduleLabel(CloudSyncManager.SCHEDULE_ON_START_AND_EXIT)
        };
        host.dialog()
                .setTitle(host.tr("When to sync", "Waktu sinkronisasi", "同期タイミング"))
                .setSingleChoiceItems(labels, manager.schedule(), (d, which) -> {
                    manager.setSchedule(which);
                    d.dismiss();
                    showCloudPanel();
                })
                .setNegativeButton(host.tr("Cancel", "Batal", "キャンセル"), null)
                .show();
    }

    private void chooseEncryptionMode() {
        String[] labels = {
                host.tr("Automatic (Default · zero-password restore)",
                        "Otomatis (Bawaan · restore tanpa password)",
                        "自動モード（標準・パスワード不要）"),
                host.tr("Custom Passphrase (Optional · user-key E2EE)",
                        "Passphrase Kustom (Opsional · kunci E2EE sendiri)",
                        "カスタムパスフレーズ（任意・E2EE）")
        };
        host.dialog()
                .setTitle(host.tr("Encryption mode", "Mode enkripsi", "暗号化モード"))
                .setSingleChoiceItems(labels, manager.encryptionMode(), (d, which) -> {
                    d.dismiss();
                    if (which == CloudSaveCrypto.MODE_AUTO) {
                        manager.setEncryptionMode(CloudSaveCrypto.MODE_AUTO, null);
                        showCloudPanel();
                    } else {
                        promptSetCustomPassphrase();
                    }
                })
                .setNegativeButton(host.tr("Cancel", "Batal", "キャンセル"), null)
                .show();
    }

    private void promptSetCustomPassphrase() {
        Arisa32Activity act = host.activity();
        LinearLayout box = ArisaUi.column(act);
        box.setPadding(ArisaUi.dp(act, 20), ArisaUi.dp(act, 12), ArisaUi.dp(act, 20), ArisaUi.dp(act, 4));
        EditText input = ArisaUi.input(act, host.tr("Enter passphrase (min 4 chars)", "Masukkan passphrase (min 4 karakter)", "パスフレーズを入力（4文字以上）"));
        input.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_PASSWORD);
        box.addView(input);
        ArisaUi.gap(box, 8);
        box.addView(ArisaUi.text(act, host.tr(
                "Remember this passphrase when restoring backups on another phone.",
                "Ingat passphrase ini saat memulihkan cadangan di HP lain.",
                "別端末で復元する際にこのパスフレーズが必要です。"), 12, ArisaUi.MUTED));
        host.dialog()
                .setTitle(host.tr("Set Custom Passphrase", "Atur Passphrase Kustom", "カスタムパスフレーズ設定"))
                .setView(box)
                .setPositiveButton(host.tr("Save", "Simpan", "保存"), (d, w) -> {
                    String pass = input.getText().toString();
                    if (pass.length() < 4) {
                        host.notifyUser(host.tr("Passphrase must be at least 4 characters.",
                                "Passphrase minimal 4 karakter.", "4文字以上で入力してください。"));
                        return;
                    }
                    manager.setEncryptionMode(CloudSaveCrypto.MODE_PASSPHRASE, pass);
                    showCloudPanel();
                })
                .setNegativeButton(host.tr("Cancel", "Batal", "キャンセル"), null)
                .show();
    }

    private interface PassphraseCallback { void onPassphrase(char[] pass); }

    private void promptPassphraseForAction(String reason, PassphraseCallback callback) {
        Arisa32Activity act = host.activity();
        LinearLayout box = ArisaUi.column(act);
        box.setPadding(ArisaUi.dp(act, 20), ArisaUi.dp(act, 10), ArisaUi.dp(act, 20), ArisaUi.dp(act, 4));
        if (reason != null && !reason.isEmpty()) {
            box.addView(ArisaUi.text(act, reason, 13, ArisaUi.MUTED));
            ArisaUi.gap(box, 10);
        }
        EditText input = ArisaUi.input(act, host.tr("Enter cloud passphrase", "Masukkan passphrase cloud", "パスフレーズを入力"));
        input.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_PASSWORD);
        box.addView(input);
        ArisaUi.LimitedScroll scroll = new ArisaUi.LimitedScroll(act);
        scroll.addView(box);
        host.dialog()
                .setTitle(host.tr("Passphrase Required", "Perlu Passphrase", "パスフレーズが必要です"))
                .setView(scroll)
                .setPositiveButton(host.tr("Unlock", "Buka", "解除"), (d, w) -> {
                    String pass = input.getText().toString();
                    if (!pass.isEmpty()) callback.onPassphrase(pass.toCharArray());
                })
                .setNegativeButton(host.tr("Cancel", "Batal", "キャンセル"), null)
                .show();
    }

    private void addSection(LinearLayout body, String label) {
        ArisaUi.gap(body, 12);
        body.addView(ArisaUi.eyebrow(host.activity(), label));
        ArisaUi.gap(body, 6);
    }

    private void addSettingRow(LinearLayout body, String title, String subtitle, Runnable action) {
        Arisa32Activity act = host.activity();
        LinearLayout row = ArisaUi.column(act);
        row.setPadding(ArisaUi.dp(act, 14), ArisaUi.dp(act, 12), ArisaUi.dp(act, 14), ArisaUi.dp(act, 12));
        row.setMinimumHeight(ArisaUi.dp(act, 48));
        row.setBackground(ArisaUi.ripple(act, 0xd0182230, 8));
        TextView t = ArisaUi.text(act, title, 15, ArisaUi.TEXT);
        t.setTypeface(Typeface.create("sans-serif-medium", Typeface.BOLD));
        row.addView(t);
        if (subtitle != null && !subtitle.isEmpty()) {
            ArisaUi.gap(row, 3);
            row.addView(ArisaUi.text(act, subtitle, 12, ArisaUi.MUTED));
        }
        row.setOnClickListener(v -> {
            host.dismissSettings();
            action.run();
        });
        body.addView(row);
        ArisaUi.gap(body, 8);
    }

    private String scheduleLabel(int schedule) {
        switch (schedule) {
            case CloudSyncManager.SCHEDULE_MANUAL:
                return host.tr("Manual only", "Manual saja", "手動のみ");
            case CloudSyncManager.SCHEDULE_ON_START_AND_EXIT:
                return host.tr("On game open & close", "Saat buka & tutup game", "起動時と終了時");
            default:
                return host.tr("When closing game (Recommended)", "Saat keluar game (Disarankan)", "ゲーム終了時（推奨）");
        }
    }

    private void handleActionError(GameLibrary.Entry game, File savesDir, IOException error, boolean allowQueue) {
        CloudSyncManager.ErrorKind kind = CloudSyncManager.classifyError(error);
        boolean queued = false;
        if (allowQueue && game != null && savesDir != null && CloudSyncManager.isRetryableError(kind)) {
            manager.enqueuePending(new CloudSyncManager.PendingTarget(
                    game.id, titleIdFor(game), game.profile().getId(), game.language, savesDir.getAbsolutePath()));
            queued = true;
            host.refreshLibraryIfVisible();
        }
        host.notifyUser(localizedError(kind, error, queued));
    }

    private String queuedExitMessage(String code) {
        if ("busy".equals(code)) {
            return host.tr(
                    "Google Drive is busy right now. Save queued and will auto-resume later.",
                    "Layanan Google Drive sedang sibuk. Save masuk antrean dan akan dilanjutkan otomatis nanti.",
                    "Googleドライブが混雑しています。保留キューに追加し後で自動再開します。");
        }
        if ("wifi_only".equals(code)) {
            return host.tr(
                    "Waiting for Wi-Fi. Save queued and will sync automatically when Wi-Fi connects.",
                    "Menunggu Wi-Fi. Save masuk antrean dan akan sinkron otomatis saat Wi-Fi tersambung.",
                    "Wi-Fi待機中：接続時に自動同期します。");
        }
        if ("network".equals(code)) {
            return host.tr(
                    "Connection issue during upload. Save queued and will auto-resume later.",
                    "Koneksi internet bermasalah saat upload. Save masuk antrean untuk dilanjutkan nanti.",
                    "通信エラーのため保留しました。接続回復後に自動再開します。");
        }
        return host.tr(
                "Offline: Cloud Save queued and will sync automatically when back online.",
                "Offline: Cloud Save masuk antrean dan akan dilanjutkan otomatis saat online.",
                "オフライン：接続回復時に自動同期します。");
    }

    private String localizedError(CloudSyncManager.ErrorKind kind, IOException error, boolean queued) {
        switch (kind) {
            case OFFLINE_WIFI_ONLY:
                return queued
                        ? host.tr("Wi-Fi only is enabled. Save queued and will sync when Wi-Fi connects (or allow mobile data in Cloud Save).",
                                  "Mode Hanya Wi-Fi aktif. Save masuk antrean untuk dilanjutkan saat ada Wi-Fi (atau izinkan paket data di Cloud Save).",
                                  "Wi-Fiのみ設定中です。Wi-Fi接続時に自動再開するよう保留しました。")
                        : host.tr("Waiting for Wi-Fi (you can allow mobile data in Cloud Save settings).",
                                  "Menunggu Wi-Fi (kamu bisa izinkan paket data di pengaturan Cloud Save).",
                                  "Wi-Fi待機中です（設定でモバイル通信も許可できます）。");
            case OFFLINE_NO_INTERNET:
                return queued
                        ? host.tr("No internet connection. Save queued and will resume automatically when online.",
                                  "Tidak ada koneksi internet. Save masuk antrean dan akan dilanjutkan otomatis saat online.",
                                  "インターネット未接続です。接続回復時に自動再開するよう保留しました。")
                        : host.tr("No internet connection. Please check Wi-Fi or mobile data and try again.",
                                  "Tidak ada koneksi internet. Periksa Wi-Fi atau paket data lalu coba lagi.",
                                  "インターネットに接続されていません。通信状態を確認してください。");
            case SERVER_BUSY:
                return queued
                        ? host.tr("Google Drive service is currently busy (high traffic). Save queued and will resume later.",
                                  "Layanan Google Drive sedang sibuk (traffic tinggi). Save masuk antrean dan bisa dilanjutkan otomatis nanti.",
                                  "Googleドライブが混雑しています。保留キューに追加し後で自動再開します。")
                        : host.tr("Google Drive service is busy right now. Please try again shortly.",
                                  "Layanan Google Drive sedang sibuk. Silakan coba lagi beberapa saat lagi.",
                                  "Googleドライブが混雑しています。しばらくしてから再試行してください。");
            case NETWORK_ERROR:
                return queued
                        ? host.tr("Upload interrupted by unstable internet. Save queued to continue later.",
                                  "Upload terhenti karena internet bermasalah. Save masuk antrean untuk dilanjutkan lain kali.",
                                  "通信が不安定なため中断しました。後で自動再開できるよう保留しました。")
                        : host.tr("Network error communicating with Google Drive. Please try again.",
                                  "Koneksi internet bermasalah saat menghubungi Google Drive. Silakan coba lagi.",
                                  "Googleドライブとの通信に失敗しました。再試行してください。");
            case QUOTA_FULL:
                return host.tr("Your Google Drive storage is full. Free up space and retry.",
                        "Penyimpanan Google Drive kamu penuh. Kosongkan ruang Drive lalu coba lagi.",
                        "Googleドライブの空き容量が不足しています。");
            default:
                return error != null && error.getMessage() != null ? error.getMessage() : "Cloud sync failed.";
        }
    }

    private String localizedOutcome(CloudSyncManager.SyncResult res) {
        switch (res.outcome) {
            case UPLOADED:
                return host.tr("Uploaded " + res.fileCount + " save file(s) to Google Drive.",
                        res.fileCount + " berkas save diunggah ke Google Drive.",
                        res.fileCount + "件のセーブをGoogleドライブにアップロードしました。");
            case DOWNLOADED:
                return host.tr("Downloaded " + res.fileCount + " save file(s) from Google Drive.",
                        res.fileCount + " berkas save diunduh dari Google Drive.",
                        res.fileCount + "件のセーブをGoogleドライブから復元しました。");
            case UP_TO_DATE:
                return host.tr("Cloud Save is already up to date.",
                        "Cloud Save sudah terbaru.",
                        "クラウドセーブは最新です。");
            default:
                return res.message;
        }
    }

    private static String titleIdFor(GameLibrary.Entry game) {
        return game.gameTitle != null ? game.gameTitle.id : game.profile().getId();
    }

    private static String formatTime(long millis) {
        if (millis <= 0L) return "-";
        return DateFormat.getDateTimeInstance(DateFormat.MEDIUM, DateFormat.SHORT).format(new Date(millis));
    }

    void dispose() {
        pendingAuthEmail = null;
        pendingReconnect = false;
        pendingConsentRetry = null;
    }
}
