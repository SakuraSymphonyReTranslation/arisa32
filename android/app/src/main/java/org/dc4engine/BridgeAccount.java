package org.dc4engine;

import android.content.Context;
import android.util.Base64;
import com.google.android.gms.auth.api.signin.GoogleSignIn;
import com.google.android.gms.auth.api.signin.GoogleSignInAccount;
import com.google.android.gms.common.api.ApiException;
import com.google.android.gms.common.api.CommonStatusCodes;
import com.google.android.gms.tasks.Tasks;
import java.io.IOException;
import java.util.concurrent.ExecutionException;
import java.util.concurrent.TimeUnit;
import java.util.concurrent.TimeoutException;
import org.dc4engine.GoogleDriveCloudClient.AccountInfo;
import org.dc4engine.GoogleDriveCloudClient.AccountRequiredException;

final class BridgeAccount {
    private final Context context;
    private final GoogleDriveCloudClient drive;
    private final AccountInfo selected;

    BridgeAccount(Context context, GoogleDriveCloudClient drive) {
        this.context = context.getApplicationContext();
        this.drive = drive;
        selected = drive.currentAccount();
    }

    boolean current() { return drive.isCurrent(selected); }

    static final class Unavailable extends IOException { }

    void verify() throws IOException {
        try {
            drive.verifyForBridge(selected);
        } catch (AccountRequiredException e) {
            throw e;
        } catch (IOException e) {
            throw new Unavailable();
        }
    }

    private String silentIdToken() throws IOException, InterruptedException {
        if (!current()) throw new AccountRequiredException();
        GoogleSignInAccount signed;
        try {
            signed = Tasks.await(GoogleSignIn.getClient(context, GoogleDriveCloudClient.signInOptions(selected.email)).silentSignIn(),
                    20, TimeUnit.SECONDS);
        } catch (ExecutionException e) {
            if (e.getCause() instanceof ApiException api && (api.getStatusCode() == CommonStatusCodes.NETWORK_ERROR
                    || api.getStatusCode() == CommonStatusCodes.TIMEOUT)) throw new Unavailable();
            throw new AccountRequiredException();
        } catch (TimeoutException e) {
            throw new Unavailable();
        }
        if (signed == null || !selected.email.equalsIgnoreCase(signed.getEmail())
                || signed.getIdToken() == null || signed.getIdToken().isEmpty() || !current())
            throw new AccountRequiredException();
        return signed.getIdToken();
    }

    void checkBeforePairing() throws IOException, InterruptedException {
        verify();
        silentIdToken();
    }

    String proof(String nonce) throws Exception {
        String token = silentIdToken();
        int flags = Base64.URL_SAFE | Base64.NO_WRAP | Base64.NO_PADDING;
        return Base64.encodeToString(BridgeCode.seal(token, Base64.decode(nonce, flags)), flags);
    }
}
