package org.dc4engine;

import android.app.Activity;
import android.content.Intent;
import android.net.Uri;
import android.os.Bundle;

/**
 * Helper picker Activity owned by the androidTest package.
 * Returning RESULT_OK with FLAG_GRANT_READ_URI_PERMISSION | FLAG_GRANT_PREFIX_URI_PERMISSION
 * asks Android's ActivityManagerService to grant real cross-package URI permissions for the
 * synthetic tree to the calling QA Activity.
 */
public final class SyntheticTreePickerActivity extends Activity {
    static final String EXTRA_SCENARIO = "scenario";
    static final String EXTRA_GRANT = "grant";
    static final String EXTRA_CANCEL = "cancel";

    @Override protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        Intent request = getIntent();
        if (request.getBooleanExtra(EXTRA_CANCEL, false)) {
            setResult(RESULT_CANCELED);
            finish();
            return;
        }
        String scenario = request.getStringExtra(EXTRA_SCENARIO);
        boolean grant = request.getBooleanExtra(EXTRA_GRANT, true);
        Uri uri = SyntheticSaveDocumentsProvider.treeUri(
                getPackageName() + SyntheticSaveDocumentsProvider.AUTHORITY_SUFFIX, scenario);
        Intent result = new Intent().setData(uri);
        if (grant) {
            result.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION
                    | Intent.FLAG_GRANT_PREFIX_URI_PERMISSION);
        }
        setResult(RESULT_OK, result);
        finish();
    }
}
