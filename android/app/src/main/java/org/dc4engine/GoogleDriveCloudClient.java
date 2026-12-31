package org.dc4engine;

import android.accounts.Account;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import com.google.android.gms.auth.GoogleAuthException;
import com.google.android.gms.auth.GoogleAuthUtil;
import com.google.android.gms.auth.UserRecoverableAuthException;
import com.google.android.gms.auth.api.signin.GoogleSignInOptions;
import com.google.android.gms.common.api.Scope;
import com.google.android.gms.common.ConnectionResult;
import com.google.android.gms.common.GoogleApiAvailability;
import java.io.*;
import java.net.HttpURLConnection;
import java.net.URL;
import java.net.URLEncoder;
import java.nio.charset.StandardCharsets;
import java.security.SecureRandom;
import java.util.*;
import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

/** Google Drive backups stay in the app's private appDataFolder. */
final class GoogleDriveCloudClient implements CloudSaveStorage {
    static final String SCOPE_APPDATA = "https://www.googleapis.com/auth/drive.appdata";
    private static final String OAUTH_SCOPE = "oauth2:" + SCOPE_APPDATA;
    private static final String DRIVE_API = "https://www.googleapis.com/drive/v3";
    private static final String DRIVE_UPLOAD_API = "https://www.googleapis.com/upload/drive/v3";
    private static final String PREFS = "arisa32_cloud_auth";
    private static final int CONNECT_TIMEOUT_MS = 15_000;
    private static final int READ_TIMEOUT_MS = 45_000;

    static final class CloudHttpException extends IOException {
        final int statusCode;
        final String responseBody;

        CloudHttpException(int statusCode, String responseBody) {
            super("HTTP " + statusCode + (responseBody != null && !responseBody.isEmpty() ? ": " + responseBody : ""));
            this.statusCode = statusCode;
            this.responseBody = responseBody != null ? responseBody : "";
        }

        boolean isBusyOrRateLimited() {
            if (statusCode == 429 || statusCode == 500 || statusCode == 502 || statusCode == 503 || statusCode == 504) {
                return true;
            }
            if (statusCode == 403) {
                String lower = responseBody.toLowerCase(Locale.ROOT);
                return lower.contains("ratelimitexceeded") || lower.contains("userratelimitexceeded")
                        || lower.contains("backenderror") || lower.contains("internalerror");
            }
            return false;
        }

        boolean isStorageQuotaExceeded() {
            if (statusCode != 403 && statusCode != 507) return false;
            return responseBody.toLowerCase(Locale.ROOT).contains("storagequotaexceeded");
        }
    }

    static final class ConsentRequiredException extends IOException {
        final Intent consentIntent;

        ConsentRequiredException(Intent consentIntent, Throwable cause) {
            super("Google Drive permission required.", cause);
            this.consentIntent = consentIntent;
        }
    }

    static final class AccountInfo {
        final String accountId;
        final String email;
        final String displayName;

        AccountInfo(String accountId, String email, String displayName) {
            this.accountId = accountId != null ? accountId : "";
            this.email = email != null ? email : "";
            this.displayName = displayName != null ? displayName : "";
        }

        boolean isValid() { return !email.isEmpty() || !accountId.isEmpty(); }
        String key() { return !accountId.isEmpty() ? accountId : email; }
        String label() {
            if (!displayName.isEmpty() && !email.isEmpty()) return displayName + " (" + email + ")";
            return !email.isEmpty() ? email : displayName;
        }
    }

    static final class RemoteFile {
        final String id;
        final String name;
        final long size;
        final String modifiedTime;
        final Map<String, String> appProperties;

        RemoteFile(String id, String name, long size, String modifiedTime, Map<String, String> appProperties) {
            this.id = id;
            this.name = name;
            this.size = size;
            this.modifiedTime = modifiedTime;
            this.appProperties = appProperties;
        }

        String prop(String key) {
            String v = appProperties.get(key);
            return v != null ? v : "";
        }

        long propLong(String key, long fallback) {
            String v = appProperties.get(key);
            if (v == null || v.isEmpty()) return fallback;
            try { return Long.parseLong(v); } catch (NumberFormatException ignored) { return fallback; }
        }
    }

    private final Context appContext;
    private final SharedPreferences prefs;

    GoogleDriveCloudClient(Context context) {
        this.appContext = context.getApplicationContext();
        this.prefs = appContext.getSharedPreferences(PREFS, Context.MODE_PRIVATE);
    }

    boolean isPlayServicesAvailable() {
        return GoogleApiAvailability.getInstance().isGooglePlayServicesAvailable(appContext)
                == ConnectionResult.SUCCESS;
    }

    static GoogleSignInOptions signInOptions(String email) {
        var builder = new GoogleSignInOptions.Builder().requestEmail().requestIdToken(BridgeCode.WEB_CLIENT)
                .requestScopes(new Scope(SCOPE_APPDATA));
        if (email != null) builder.setAccountName(email);
        return builder.build();
    }

    public boolean isSignedIn() {
        return !prefs.getString("account_email", "").isEmpty();
    }

    public AccountInfo currentAccount() {
        String email = prefs.getString("account_email", "");
        if (email.isEmpty()) return null;
        return new AccountInfo(
                prefs.getString("account_id", email),
                email,
                prefs.getString("account_name", ""));
    }

    public void signOut() {
        String cachedToken = prefs.getString("cached_token", "");
        prefs.edit().clear().apply();
        if (!cachedToken.isEmpty()) {
            try { GoogleAuthUtil.clearToken(appContext, cachedToken); } catch (Exception ignored) { }
        }
    }

    AccountInfo authorizeAccount(String email) throws IOException {
        if (email == null || email.trim().isEmpty()) {
            throw new IOException("No Google account selected.");
        }
        AccountInfo account = readDriveAccount(email.trim());
        prefs.edit().putString("account_id", account.accountId)
                .putString("account_email", account.email)
                .putString("account_name", account.displayName)
                .remove("cached_token").apply();
        return account;
    }

    static final class AccountRequiredException extends IOException {
        AccountRequiredException() { super("Reconnect your Google account in Cloud Save."); }
    }

    boolean isCurrent(AccountInfo expected) {
        AccountInfo current = currentAccount();
        return expected != null && current != null && current.accountId.equals(expected.accountId)
                && current.email.equalsIgnoreCase(expected.email);
    }

    void verifyForBridge(AccountInfo expected) throws IOException {
        if (!isCurrent(expected)) throw new AccountRequiredException();
        AccountInfo verified;
        try {
            verified = readDriveAccount(expected.email);
        } catch (ConsentRequiredException | UnauthorizedException e) {
            throw new AccountRequiredException();
        } catch (CloudHttpException e) {
            if (e.statusCode == 403 && !e.isBusyOrRateLimited()) throw new AccountRequiredException();
            throw e;
        }
        if (!isCurrent(verified) || !isCurrent(expected)) throw new AccountRequiredException();
    }

    private String fetchTokenForEmail(String email) throws IOException {
        if (!isPlayServicesAvailable()) {
            throw new IOException("Google Play Services is required for Google Drive sign-in.");
        }
        try {
            Account account = new Account(email, "com.google");
            return GoogleAuthUtil.getToken(appContext, account, OAUTH_SCOPE);
        } catch (UserRecoverableAuthException e) {
            Intent intent = e.getIntent();
            if (intent != null) throw new ConsentRequiredException(intent, e);
            throw new IOException("Google Drive permission was denied.", e);
        } catch (GoogleAuthException e) {
            throw new AccountRequiredException();
        }
    }

    private synchronized String requireAccessToken() throws IOException {
        String email = prefs.getString("account_email", "");
        if (email.isEmpty()) throw new IOException("Not signed in to Google Drive.");
        String token = fetchTokenForEmail(email);
        prefs.edit().putString("cached_token", token).apply();
        return token;
    }

    private synchronized String refreshTokenAfterUnauthorized(String staleToken) throws IOException {
        if (staleToken != null && !staleToken.isEmpty()) {
            try { GoogleAuthUtil.clearToken(appContext, staleToken); } catch (Exception ignored) { }
        }
        return requireAccessToken();
    }

    private AccountInfo readDriveAccount(String selectedEmail) throws IOException {
        String url = DRIVE_API + "/about?fields=user(emailAddress,displayName,permissionId)";
        String token = fetchTokenForEmail(selectedEmail);
        JSONObject json;
        try {
            json = getJsonOnce(url, token);
        } catch (UnauthorizedException e) {
            // The previous account stays active until Drive confirms the new one.
            try { GoogleAuthUtil.clearToken(appContext, token); } catch (Exception ignored) { }
            json = getJsonOnce(url, fetchTokenForEmail(selectedEmail));
        }
        JSONObject user = json.optJSONObject("user");
        String id = user != null ? user.optString("permissionId", "") : "";
        String email = user != null ? user.optString("emailAddress", "") : "";
        String name = user != null ? user.optString("displayName", "") : "";
        if (id.isEmpty() || !selectedEmail.equalsIgnoreCase(email)) throw new AccountRequiredException();
        return new AccountInfo(id, email, name);
    }

    public RemoteFile findAppDataFile(String fileName) throws IOException {
        String query = "name='" + fileName.replace("'", "\\'") + "' and trashed=false";
        String url = DRIVE_API + "/files?spaces=appDataFolder&pageSize=5"
                + "&q=" + URLEncoder.encode(query, "UTF-8")
                + "&fields=" + URLEncoder.encode("files(id,name,size,modifiedTime,appProperties)", "UTF-8");
        JSONObject json = getJsonWithRetry(url, requireAccessToken());
        JSONArray files = json.optJSONArray("files");
        if (files == null || files.length() == 0) return null;
        return parseRemoteFile(files.optJSONObject(0));
    }

    /** Lists all non-trashed cloud save files stored in Google Drive's private appDataFolder. */
    public List<RemoteFile> listAppDataFiles() throws IOException {
        List<RemoteFile> out = new ArrayList<>();
        String token = requireAccessToken();
        String pageToken = "";
        int guard = 0;
        while (guard++ < 20) {
            StringBuilder url = new StringBuilder(DRIVE_API)
                    .append("/files?spaces=appDataFolder&pageSize=100")
                    .append("&q=").append(URLEncoder.encode("trashed=false", "UTF-8"))
                    .append("&fields=").append(URLEncoder.encode("nextPageToken,files(id,name,size,modifiedTime,appProperties)", "UTF-8"));
            if (!pageToken.isEmpty()) {
                url.append("&pageToken=").append(URLEncoder.encode(pageToken, "UTF-8"));
            }
            JSONObject json = getJsonWithRetry(url.toString(), token);
            JSONArray files = json.optJSONArray("files");
            if (files != null) {
                for (int i = 0; i < files.length(); i++) {
                    RemoteFile rf = parseRemoteFile(files.optJSONObject(i));
                    if (rf != null) out.add(rf);
                }
            }
            pageToken = json.optString("nextPageToken", "");
            if (pageToken.isEmpty()) break;
        }
        return out;
    }

    /** Deletes a single file from Google Drive appDataFolder (404 treated as already deleted). */
    public void deleteAppDataFile(String fileId) throws IOException {
        if (fileId == null || fileId.isEmpty()) return;
        String token = requireAccessToken();
        try {
            deleteOnce(token, fileId);
        } catch (UnauthorizedException e) {
            deleteOnce(refreshTokenAfterUnauthorized(token), fileId);
        }
    }

    private void deleteOnce(String token, String fileId) throws IOException {
        String url = DRIVE_API + "/files/" + URLEncoder.encode(fileId, "UTF-8");
        HttpURLConnection conn = open(url, "DELETE");
        conn.setRequestProperty("Authorization", "Bearer " + token);
        try {
            int status = conn.getResponseCode();
            if (status == 401) throw new UnauthorizedException();
            if (status == 404 || (status >= 200 && status < 300)) return;
            throw new CloudHttpException(status, readError(conn));
        } finally {
            conn.disconnect();
        }
    }

    public RemoteFile uploadAppDataFile(String existingFileId, String fileName, byte[] payload,
                                 Map<String, String> appProperties) throws IOException {
        String token = requireAccessToken();
        try {
            return uploadOnce(token, existingFileId, fileName, payload, appProperties);
        } catch (UnauthorizedException e) {
            return uploadOnce(refreshTokenAfterUnauthorized(token), existingFileId, fileName, payload, appProperties);
        }
    }

    private RemoteFile uploadOnce(String token, String existingFileId, String fileName, byte[] payload,
                                  Map<String, String> appProperties) throws IOException {
        boolean update = existingFileId != null && !existingFileId.isEmpty();
        String endpoint = update
                ? DRIVE_UPLOAD_API + "/files/" + URLEncoder.encode(existingFileId, "UTF-8")
                  + "?uploadType=multipart&fields=" + URLEncoder.encode("id,name,size,modifiedTime,appProperties", "UTF-8")
                : DRIVE_UPLOAD_API + "/files?uploadType=multipart&fields="
                  + URLEncoder.encode("id,name,size,modifiedTime,appProperties", "UTF-8");
        String boundary = "arisa32_" + randomHex(12);
        JSONObject meta = new JSONObject();
        try {
            meta.put("name", fileName);
            if (!update) {
                JSONArray parents = new JSONArray();
                parents.put("appDataFolder");
                meta.put("parents", parents);
            }
            if (appProperties != null && !appProperties.isEmpty()) {
                JSONObject props = new JSONObject();
                for (Map.Entry<String, String> e : appProperties.entrySet()) {
                    if (e.getKey() != null && e.getValue() != null) props.put(e.getKey(), e.getValue());
                }
                meta.put("appProperties", props);
            }
        } catch (JSONException e) {
            throw new IOException("Cannot encode Drive metadata.", e);
        }

        HttpURLConnection conn = open(endpoint, update ? "PATCH" : "POST");
        conn.setRequestProperty("Authorization", "Bearer " + token);
        conn.setRequestProperty("Content-Type", "multipart/related; boundary=" + boundary);
        conn.setDoOutput(true);
        try (OutputStream out = new BufferedOutputStream(conn.getOutputStream())) {
            String part1 = "--" + boundary + "\r\nContent-Type: application/json; charset=UTF-8\r\n\r\n"
                    + meta.toString() + "\r\n--" + boundary
                    + "\r\nContent-Type: application/octet-stream\r\n\r\n";
            out.write(part1.getBytes(StandardCharsets.UTF_8));
            out.write(payload);
            out.write(("\r\n--" + boundary + "--\r\n").getBytes(StandardCharsets.UTF_8));
            out.flush();
        }
        String body = readResponseString(conn);
        try {
            return parseRemoteFile(new JSONObject(body));
        } catch (JSONException e) {
            throw new IOException("Invalid Google Drive upload response.", e);
        }
    }

    public byte[] downloadFile(String fileId) throws IOException {
        String token = requireAccessToken();
        try {
            return downloadOnce(token, fileId);
        } catch (UnauthorizedException e) {
            return downloadOnce(refreshTokenAfterUnauthorized(token), fileId);
        }
    }

    private byte[] downloadOnce(String token, String fileId) throws IOException {
        String url = DRIVE_API + "/files/" + URLEncoder.encode(fileId, "UTF-8") + "?alt=media";
        HttpURLConnection conn = open(url, "GET");
        conn.setRequestProperty("Authorization", "Bearer " + token);
        try {
            int status = conn.getResponseCode();
            if (status == 401) throw new UnauthorizedException();
            if (status < 200 || status >= 300) {
                throw new CloudHttpException(status, readError(conn));
            }
            try (InputStream in = new BufferedInputStream(conn.getInputStream())) {
                ByteArrayOutputStream out = new ByteArrayOutputStream();
                byte[] buf = new byte[65536];
                int n;
                while ((n = in.read(buf)) >= 0) out.write(buf, 0, n);
                return out.toByteArray();
            }
        } finally {
            conn.disconnect();
        }
    }

    private JSONObject getJsonWithRetry(String url, String token) throws IOException {
        try {
            return getJsonOnce(url, token);
        } catch (UnauthorizedException e) {
            return getJsonOnce(url, refreshTokenAfterUnauthorized(token));
        }
    }

    private JSONObject getJsonOnce(String url, String token) throws IOException {
        HttpURLConnection conn = open(url, "GET");
        conn.setRequestProperty("Authorization", "Bearer " + token);
        String body = readResponseString(conn);
        try { return new JSONObject(body); }
        catch (JSONException e) { throw new IOException("Invalid JSON from Google Drive.", e); }
    }

    private RemoteFile parseRemoteFile(JSONObject obj) {
        if (obj == null) return null;
        String id = obj.optString("id", "");
        String name = obj.optString("name", "");
        if (id.isEmpty()) return null;
        long size = 0L;
        try { size = Long.parseLong(obj.optString("size", "0")); } catch (NumberFormatException ignored) { }
        String mod = obj.optString("modifiedTime", "");
        Map<String, String> props = new HashMap<>();
        JSONObject p = obj.optJSONObject("appProperties");
        if (p != null) {
            Iterator<String> it = p.keys();
            while (it.hasNext()) {
                String k = it.next();
                props.put(k, p.optString(k, ""));
            }
        }
        return new RemoteFile(id, name, size, mod, props);
    }

    private static final class UnauthorizedException extends IOException { }

    private static HttpURLConnection open(String url, String method) throws IOException {
        HttpURLConnection conn = (HttpURLConnection) new URL(url).openConnection();
        if ("PATCH".equals(method)) {
            conn.setRequestMethod("POST");
            conn.setRequestProperty("X-HTTP-Method-Override", "PATCH");
        } else {
            conn.setRequestMethod(method);
        }
        conn.setConnectTimeout(CONNECT_TIMEOUT_MS);
        conn.setReadTimeout(READ_TIMEOUT_MS);
        conn.setUseCaches(false);
        return conn;
    }

    private static String readResponseString(HttpURLConnection conn) throws IOException {
        try {
            int status = conn.getResponseCode();
            if (status == 401) throw new UnauthorizedException();
            if (status < 200 || status >= 300) {
                throw new CloudHttpException(status, readError(conn));
            }
            try (InputStream in = conn.getInputStream()) {
                return readText(in);
            }
        } finally {
            conn.disconnect();
        }
    }

    private static String readError(HttpURLConnection conn) {
        try (InputStream err = conn.getErrorStream()) {
            return err != null ? readText(err) : "";
        } catch (IOException ignored) {
            return "";
        }
    }

    private static String readText(InputStream in) throws IOException {
        ByteArrayOutputStream out = new ByteArrayOutputStream();
        byte[] buf = new byte[8192];
        int n;
        while ((n = in.read(buf)) >= 0) out.write(buf, 0, n);
        return out.toString("UTF-8");
    }

    private static String randomHex(int bytes) {
        byte[] b = new byte[bytes];
        new SecureRandom().nextBytes(b);
        StringBuilder sb = new StringBuilder(bytes * 2);
        for (byte x : b) {
            sb.append(Character.forDigit((x >>> 4) & 0xF, 16));
            sb.append(Character.forDigit(x & 0xF, 16));
        }
        return sb.toString();
    }
}
