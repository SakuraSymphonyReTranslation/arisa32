package org.dc4engine;

import android.app.job.JobParameters;
import android.app.job.JobService;
import android.util.Log;

/**
 * Background JobService (API 21+) that automatically syncs queued offline saves
 * as soon as an eligible network (Wi-Fi or any internet) becomes available.
 */
public final class CloudSyncJobService extends JobService {
    private static final String TAG = "Arisa32CloudSync";
    private volatile boolean cancelled;

    @Override
    public boolean onStartJob(JobParameters params) {
        cancelled = false;
        new Thread(() -> {
            boolean needsRetry = false;
            try {
                CloudSyncManager manager = new CloudSyncManager(getApplicationContext());
                if (!cancelled) {
                    int synced = manager.drainPendingQueue();
                    int remaining = manager.pendingCount();
                    Log.i(TAG, "Background cloud sync finished: synced=" + synced + " remaining=" + remaining);
                    needsRetry = remaining > 0 && manager.isEnabled() && manager.drive().isSignedIn();
                }
            } catch (Throwable error) {
                Log.w(TAG, "Background cloud sync failed", error);
                needsRetry = true;
            } finally {
                jobFinished(params, needsRetry);
            }
        }, "arisa32-cloud-job").start();
        return true;
    }

    @Override
    public boolean onStopJob(JobParameters params) {
        cancelled = true;
        return true;
    }
}
