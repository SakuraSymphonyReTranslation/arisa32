package org.dc4engine;

import static com.google.android.gms.auth.api.signin.GoogleSignInStatusCodes.*;

final class CloudSignIn {
    interface Text {
        String tr(String en, String id, String jp);
    }

    private CloudSignIn() { }

    static String problem(Text text, boolean resultOk, Integer errorCode, String email,
                          boolean reconnect, String currentEmail) {
        if (errorCode != null) {
            return googleMessage(text, errorCode) + text.tr(" (Google code " + errorCode + ")",
                    " (Kode Google " + errorCode + ")", "（Google コード " + errorCode + "）");
        }
        if (!resultOk || email == null || email.trim().isEmpty()) {
            return text.tr("Sign-in didn’t finish. Select your Google account again.",
                    "Proses masuk belum selesai. Pilih kembali akun Google Anda.",
                    "ログインが完了しませんでした。Googleアカウントをもう一度選んでください。");
        }
        if (reconnect && !email.equalsIgnoreCase(currentEmail)) {
            return text.tr("To reconnect, choose the account shown in Cloud Save.",
                    "Untuk menghubungkan ulang, pilih akun yang tertera di Cloud Save.",
                    "再接続するには、クラウドセーブに表示されているアカウントを選んでください。");
        }
        return null;
    }

    private static String googleMessage(Text text, int status) {
        return switch (status) {
            case DEVELOPER_ERROR -> text.tr(
                    "Google rejected Arisa32’s sign-in settings. Send the developer this code and your app version.",
                    "Google menolak pengaturan login Arisa32. Laporkan kode ini dan versi aplikasi kepada pengembang.",
                    "Googleがアプリのログイン設定を拒否しました。このコードとArisa32のバージョンを開発者にお知らせください。");
            case SIGN_IN_CANCELLED, CANCELED -> text.tr(
                    "Sign-in was canceled. Select your account again to sign in.",
                    "Proses masuk dibatalkan. Pilih kembali akun Anda untuk masuk.",
                    "ログインをキャンセルしました。ログインするにはアカウントをもう一度選んでください。");
            case NETWORK_ERROR, TIMEOUT -> text.tr(
                    "Couldn’t reach Google. Check your internet connection and try again.",
                    "Arisa32 tidak bisa menghubungi Google. Periksa koneksi internet lalu coba lagi.",
                    "Googleに接続できませんでした。通信環境を確認して、もう一度お試しください。");
            case SIGN_IN_CURRENTLY_IN_PROGRESS -> text.tr(
                    "A Google sign-in is already in progress. Finish that step first.",
                    "Anda sedang masuk ke Google. Selesaikan proses itu dulu.",
                    "Googleへのログイン処理が進行中です。完了するまでお待ちください。");
            default -> text.tr(
                    "Google sign-in failed. Try again. If this keeps happening, report this code to the developer.",
                    "Gagal masuk ke Google. Coba lagi. Jika masih gagal, laporkan kode ini kepada pengembang.",
                    "Googleへのログインに失敗しました。再試行しても失敗する場合は、このコードを開発者にお知らせください。");
        };
    }
}
