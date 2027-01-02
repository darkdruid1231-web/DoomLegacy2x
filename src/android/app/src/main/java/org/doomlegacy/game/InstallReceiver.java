package org.doomlegacy.game;

import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageInstaller;
import android.util.Log;

/** Hears how UpdateActivity's install goes, and when the new build is there. */
public class InstallReceiver extends BroadcastReceiver {
    @Override
    public void onReceive(Context context, Intent i) {
        if (Intent.ACTION_MY_PACKAGE_REPLACED.equals(i.getAction())) {
            // Android 10 and later refuse this to an app that is not on the screen
            try {
                context.startActivity(
                    new Intent(context, UpdateActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));
            } catch (Exception e) {
                Log.i("DoomLegacy", "not opened again: " + e.getMessage());
            }
            return;
        }
        UpdateActivity screen = UpdateActivity.shown;
        int status = i.getIntExtra(PackageInstaller.EXTRA_STATUS, PackageInstaller.STATUS_FAILURE);
        if (status == PackageInstaller.STATUS_PENDING_USER_ACTION) {
            Intent question = i.getParcelableExtra(Intent.EXTRA_INTENT);
            if (screen != null && question != null)
                screen.startActivity(question);
        } else if (status != PackageInstaller.STATUS_SUCCESS && screen != null) {
            screen.failed(status == PackageInstaller.STATUS_FAILURE_ABORTED
                ? "Not updated. You are asked again at the next start."
                : "The newer build could not be installed: " + i.getStringExtra(PackageInstaller.EXTRA_STATUS_MESSAGE));
        }
    }
}
