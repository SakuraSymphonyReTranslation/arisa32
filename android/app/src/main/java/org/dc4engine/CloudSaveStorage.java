package org.dc4engine;

import java.io.IOException;
import java.util.List;
import java.util.Map;

interface CloudSaveStorage {
    boolean isSignedIn();
    GoogleDriveCloudClient.AccountInfo currentAccount();
    void signOut();
    GoogleDriveCloudClient.RemoteFile findAppDataFile(String name) throws IOException;
    List<GoogleDriveCloudClient.RemoteFile> listAppDataFiles() throws IOException;
    void deleteAppDataFile(String fileId) throws IOException;
    GoogleDriveCloudClient.RemoteFile uploadAppDataFile(String existingId, String name, byte[] data,
                                                       Map<String, String> properties) throws IOException;
    byte[] downloadFile(String fileId) throws IOException;
}
