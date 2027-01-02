package org.dc4engine;

import android.app.Activity;
import android.app.AlertDialog;
import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.content.Context;
import android.content.Intent;
import android.graphics.Typeface;
import android.net.Uri;
import android.os.Build;
import android.util.Log;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;
import android.widget.Toast;
import java.io.BufferedReader;
import java.io.IOException;
import java.io.InputStreamReader;
import java.net.HttpURLConnection;
import java.net.URL;
import java.nio.charset.StandardCharsets;
import org.json.JSONArray;
import org.json.JSONObject;

final class AppUpdateController {
    static final String ACTION_UPDATE = "org.dc4engine.CHECK_UPDATE";
    private static final String TAG = "arisa32";
    private static boolean updateCheckedThisSession = false;

    interface Host {
        String appLanguage();
        boolean destroyed();
        String tr(String en, String id, String jp);
        void notifyUser(String message);
        int dp(float value);
        TextView text(String label, int size, int color);
        AlertDialog.Builder dialog();
    }

    private final Activity activity;
    private final UpdateUi updateUi;
    private final Host host;
    private boolean checkingUpdate;
    private AlertDialog updateOffer;

    AppUpdateController(Activity activity, UpdateUi updateUi, Host host) {
        this.activity = activity;
        this.updateUi = updateUi;
        this.host = host;
    }

    void dispose() {
        if (updateOffer != null) updateOffer.dismiss();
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

    void checkForUpdates(boolean manual) {
        if (updateUi != null && updateUi.showIfBusy()) return;
        if (checkingUpdate || (updateOffer != null && updateOffer.isShowing())) return;
        if (!manual && updateCheckedThisSession) return;
        checkingUpdate = true;
        final String notesLanguage = ReleaseNotes.language(host.appLanguage());
        if (manual) {
            host.notifyUser(host.tr("Checking for updates...", "Memeriksa pembaruan...", "更新を確認中..."));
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

                activity.runOnUiThread(() -> {
                    checkingUpdate = false;
                    if (host.destroyed() || activity.isFinishing()) return;
                    if (!notesLanguage.equals(ReleaseNotes.language(host.appLanguage()))) {
                        checkForUpdates(manual);
                        return;
                    }
                    updateCheckedThisSession = true;
                    if (isNewer) {
                        String releaseName = notes == null ? "Arisa32 " + tagName : notes.title;
                        String body = notes == null ? host.tr(
                                "Release notes could not be loaded. Tap View Release to read them online.",
                                "Catatan rilis belum dapat dimuat. Ketuk Lihat Rilis untuk membacanya secara online.",
                                "リリースノートを読み込めませんでした。「リリースを見る」からオンラインで確認できます。") : notes.body;
                        Toast.makeText(activity,
                                host.tr("New update available: " + tagName,
                                   "Pembaruan baru tersedia: " + tagName,
                                   "新しいアップデートがあります: " + tagName),
                                Toast.LENGTH_LONG).show();
                        showSystemNotification(tagName, releaseName, body);
                        if (!updateUi.showIfBusy()) showUpdateDialog(tagName, releaseName, body, download, htmlUrl);
                    } else if (manual) {
                        host.notifyUser(host.tr("Arisa32 is up to date (v" + BuildConfig.VERSION_NAME + ").",
                                "Arisa32 sudah versi terbaru (v" + BuildConfig.VERSION_NAME + ").",
                                "Arisa32 は最新バージョンです (v" + BuildConfig.VERSION_NAME + ")。"));
                    }
                });
            } catch (Exception e) {
                Log.e(TAG, "check update failed", e);
                activity.runOnUiThread(() -> {
                    checkingUpdate = false;
                    if (manual && !host.destroyed() && !activity.isFinishing()) host.notifyUser(host.tr("Update check error: " + e.getMessage(),
                            "Gagal cek pembaruan: " + e.getMessage(),
                            "更新確認エラー: " + e.getMessage()));
                });
            }
        }, "Arisa32-Updates").start();
    }

    static String readUpdateText(String address, String accept) throws IOException {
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

    AlertDialog showUpdateDialog(String tag, String name, String body, AppUpdate.Asset download, String releaseUrl) {
        if (updateOffer != null) updateOffer.dismiss();
        LinearLayout content = ArisaUi.column(activity);
        content.setPadding(host.dp(20), host.dp(4), host.dp(20), host.dp(12));
        content.addView(ArisaUi.badge(activity, tag));
        ArisaUi.gap(content, 6);
        TextView titleView = host.text(name, 18, ArisaUi.TEXT);
        titleView.setTypeface(Typeface.create("sans-serif-bold", Typeface.BOLD));
        content.addView(titleView);
        ArisaUi.gap(content, 8);

        String changelog = body == null || body.trim().isEmpty()
                ? host.tr("No release notes were provided for this version.",
                     "Tidak ada catatan rilis untuk versi ini.", "このバージョンのリリースノートはありません。")
                : body.trim();
        TextView bodyView = host.text(changelog, 14, ArisaUi.MUTED);
        content.addView(bodyView);
        ArisaUi.LimitedScroll scroll = new ArisaUi.LimitedScroll(activity);
        scroll.setFillViewport(true);
        scroll.setVerticalScrollBarEnabled(true);
        scroll.setScrollbarFadingEnabled(false);
        scroll.addView(content, new ScrollView.LayoutParams(-1, -2));

        updateOffer = host.dialog().setTitle(host.tr("New Version Available", "Versi Baru Tersedia", "新しいバージョンが利用可能です"))
                .setView(scroll)
                .setPositiveButton(host.tr("Update now", "Perbarui", "更新する"), (d, w) -> updateUi.start(download))
                .setNeutralButton(host.tr("View Release", "Lihat Rilis", "リリースを見る"), (d, w) -> {
                    try {
                        activity.startActivity(new Intent(Intent.ACTION_VIEW, Uri.parse(releaseUrl)));
                    } catch (Exception ignored) {}
                })
                .setNegativeButton(host.tr("Later", "Nanti", "後で"), null)
                .show();
        return updateOffer;
    }


    private void showSystemNotification(String tag, String name, String body) {
        try {
            NotificationManager nm = (NotificationManager) activity.getSystemService(Context.NOTIFICATION_SERVICE);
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
            Intent intent = new Intent(activity, Arisa32Activity.class).setAction(ACTION_UPDATE)
                    .addFlags(Intent.FLAG_ACTIVITY_CLEAR_TOP | Intent.FLAG_ACTIVITY_SINGLE_TOP);
            PendingIntent pi = PendingIntent.getActivity(
                activity, 0, intent,
                Build.VERSION.SDK_INT >= Build.VERSION_CODES.M ? PendingIntent.FLAG_IMMUTABLE : 0
            );
            Notification.Builder builder;
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
                builder = new Notification.Builder(activity, channelId);
            } else {
                builder = new Notification.Builder(activity);
            }
            builder.setSmallIcon(R.mipmap.ic_launcher)
                   .setContentTitle(host.tr("Arisa32 Update Available: " + tag, "Pembaruan Arisa32 Tersedia: " + tag, "Arisa32 アップデート: " + tag))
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
