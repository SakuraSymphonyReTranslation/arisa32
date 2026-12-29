package org.dc4engine;

import android.content.res.ColorStateList;
import android.view.View;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.TextView;

import java.text.NumberFormat;
import java.util.Locale;

final class BridgePreparation {
    final ArisaUi.LimitedScroll view;
    private final Arisa32Activity host;
    private final NumberFormat numbers;
    private final TextView status, counts;
    private final ProgressBar bar;
    private BridgeProgress previous;
    private boolean locked;

    BridgePreparation(Arisa32Activity host) {
        this.host = host;
        numbers = NumberFormat.getIntegerInstance(Locale.forLanguageTag(host.tr("en", "id", "ja")));
        LinearLayout body = ArisaUi.column(host);
        int pad = ArisaUi.dp(host, 20);
        body.setPadding(pad, pad / 2, pad, pad / 2);
        status = ArisaUi.text(host, host.tr("Waiting for Bridge…", "Menunggu Bridge…", "Bridgeの応答を待っています…"), 15, ArisaUi.TEXT);
        status.setAccessibilityLiveRegion(View.ACCESSIBILITY_LIVE_REGION_POLITE);
        body.addView(status);
        ArisaUi.gap(body, 10);
        bar = new ProgressBar(host, null, android.R.attr.progressBarStyleHorizontal);
        bar.setProgressTintList(ColorStateList.valueOf(ArisaUi.CYAN));
        bar.setIndeterminateTintList(ColorStateList.valueOf(ArisaUi.CYAN));
        bar.setIndeterminate(true);
        body.addView(bar, new LinearLayout.LayoutParams(-1, ArisaUi.dp(host, 12)));
        counts = ArisaUi.text(host, "", 14, ArisaUi.MUTED);
        counts.setPadding(0, ArisaUi.dp(host, 7), 0, 0);
        counts.setFontFeatureSettings("tnum");
        counts.setVisibility(View.GONE);
        body.addView(counts);
        view = new ArisaUi.LimitedScroll(host);
        view.addView(body);
    }

    void stage(String text) { status.setText(text); }

    void update(BridgeProgress p) {
        if (locked || !p.follows(previous)) return;
        if (previous == null || previous.counting != p.counting) {
            stage(p.counting ? host.tr("Counting files and folders on your PC…", "Menghitung berkas dan folder di PC…", "PCのファイルとフォルダーを集計中…")
                    : host.tr("Checking game files on your PC…", "Memeriksa berkas game di PC…", "PCのゲームファイルを確認中…"));
        }
        previous = p;
        bar.setIndeterminate(p.counting);
        if (!p.counting) {
            bar.setMax(p.files + p.folders);
            bar.setProgress(p.checkedFiles + p.checkedFolders);
        }
        counts.setVisibility(View.VISIBLE);
        counts.setText(host.tr("Files", "Berkas", "ファイル") + "  " + count(p.counting, p.checkedFiles, p.files)
                + "\n" + host.tr("Folders", "Folder", "フォルダー") + "  " + count(p.counting, p.checkedFolders, p.folders));
    }

    private String count(boolean counting, int done, int total) {
        return (counting ? "" : numbers.format(done) + " / ") + numbers.format(total);
    }

    void readingIndex() {
        locked = true;
        stage(host.tr("Reading the game file list from your PC…", "Membaca daftar berkas game dari PC…", "PCからゲームファイルの一覧を取得中…"));
    }
}
