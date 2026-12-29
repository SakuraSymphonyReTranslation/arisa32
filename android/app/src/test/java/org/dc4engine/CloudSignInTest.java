package org.dc4engine;

import org.junit.Test;
import static org.junit.Assert.*;

public class CloudSignInTest {
    private static final CloudSignIn.Text EN = (en, id, jp) -> en;
    private static final CloudSignIn.Text ID = (en, id, jp) -> id;
    private static final CloudSignIn.Text JP = (en, id, jp) -> jp;
    private static final String EMAIL = "player@example.org";

    @Test public void canceledAndroidResultStillReportsGoogleError() {
        String message = CloudSignIn.problem(ID, false, 10, null, false, null);
        assertTrue(message.contains("pengaturan login Arisa32"));
        assertTrue(message.contains("Kode Google 10"));
    }

    @Test public void googleErrorsHaveSpecificAdviceAndKeepTheirCodes() {
        checkError(7, "internet connection");
        checkError(15, "internet connection");
        checkError(16, "canceled");
        checkError(12500, "failed");
        checkError(12501, "canceled");
        checkError(12502, "already in progress");
        checkError(99999, "report this code");
    }

    private void checkError(int code, String advice) {
        String message = CloudSignIn.problem(EN, false, code, null, false, null);
        assertTrue(message.contains(advice));
        assertTrue(message.contains("Google code " + code));
        assertTrue(CloudSignIn.problem(ID, false, code, null, false, null).contains("Kode Google " + code));
        assertTrue(CloudSignIn.problem(JP, false, code, null, false, null).contains("Google コード " + code));
    }

    @Test public void missingAccountOrIncompleteResultNeverAuthorizesDrive() {
        for (String email : new String[] {null, "", "  "}) {
            assertTrue(CloudSignIn.problem(ID, true, null, email, false, null).contains("Pilih kembali"));
        }
        assertNotNull(CloudSignIn.problem(EN, false, null, EMAIL, false, null));
        assertNotNull(CloudSignIn.problem(EN, true, 10, EMAIL, false, null));
        assertFalse(CloudSignIn.problem(ID, false, null, null, false, null).contains("Kode Google"));
    }

    @Test public void reconnectRequiresTheSavedAccountWithoutPrintingEitherEmail() {
        for (String current : new String[] {null, "other@example.org"}) {
            String message = CloudSignIn.problem(EN, true, null, EMAIL, true, current);
            assertTrue(message.contains("Cloud Save"));
            assertFalse(message.contains("@"));
        }
    }

    @Test public void allowFirstSignInSwitchAndSameAccountReconnect() {
        assertNull(CloudSignIn.problem(EN, true, null, EMAIL, false, null));
        assertNull(CloudSignIn.problem(EN, true, null, EMAIL, false, "other@example.org"));
        assertNull(CloudSignIn.problem(EN, true, null, EMAIL, true, "PLAYER@example.org"));
    }
}
