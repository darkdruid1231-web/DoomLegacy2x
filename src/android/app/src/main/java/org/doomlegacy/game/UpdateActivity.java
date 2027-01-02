package org.doomlegacy.game;

import android.app.Activity;
import android.app.PendingIntent;
import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageInfo;
import android.content.pm.PackageInstaller;
import android.graphics.Color;
import android.net.ConnectivityManager;
import android.os.Build;
import android.os.Bundle;
import android.util.Log;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.TextView;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.security.MessageDigest;

import org.json.JSONObject;

/**
 * What the phone starts: fetches and installs a newer build from main when there is one, then starts the game.
 * It comes before the game and not beside it, because Android ends an app to replace it.
 *
 * .github/workflows/android.yml publishes the builds: android.json names the newest one.
 */
public class UpdateActivity extends Activity {
    private static final String TAG = "DoomLegacy";

    /** Where the install's outcome goes, see InstallReceiver. */
    static UpdateActivity shown;

    private TextView text;
    private ProgressBar bar;
    private Button play, update;
    /** The game has been started, or this is closed: whatever still comes in is too late. */
    private volatile boolean over;

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        if (DoomActivity.running) { // it was only in the background
            finish();
            return;
        }
        if (BuildConfig.UPDATES.isEmpty()) {
            play();
            return;
        }
        shown = this;
        build();
        new Thread(this::look).start();
        // no connection, or a slow one, must not keep anybody from playing
        text.postDelayed(() -> {
            if (bar.getVisibility() != View.VISIBLE && update.getVisibility() != View.VISIBLE)
                play();
        }, 5000);
    }

    @Override
    protected void onDestroy() {
        over = true;
        if (shown == this)
            shown = null;
        super.onDestroy();
    }

    private void build() {
        LinearLayout all = new LinearLayout(this);
        all.setOrientation(LinearLayout.VERTICAL);
        all.setGravity(Gravity.CENTER);
        all.setBackgroundColor(Color.BLACK);
        int pad = (int) (24 * getResources().getDisplayMetrics().density);
        all.setPadding(pad, pad, pad, pad);
        text = new TextView(this);
        text.setTextColor(Color.LTGRAY);
        text.setTextSize(18);
        text.setGravity(Gravity.CENTER);
        text.setText("Looking for a newer build...");
        bar = new ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal);
        bar.setVisibility(View.INVISIBLE);
        update = new Button(this);
        update.setText("Update");
        update.setVisibility(View.GONE);
        play = new Button(this);
        play.setText("Play without updating");
        play.setOnClickListener(v -> play());
        all.addView(text);
        all.addView(bar, new LinearLayout.LayoutParams(pad * 16, ViewGroup.LayoutParams.WRAP_CONTENT));
        all.addView(update, new LinearLayout.LayoutParams(pad * 12, ViewGroup.LayoutParams.WRAP_CONTENT));
        all.addView(play, new LinearLayout.LayoutParams(pad * 12, ViewGroup.LayoutParams.WRAP_CONTENT));
        setContentView(all);
    }

    private void play() {
        if (over)
            return;
        over = true;
        startActivity(new Intent(this, DoomActivity.class));
        finish();
    }

    /** Does this where the views may be touched, unless the game has started. */
    private void show(Runnable what) {
        runOnUiThread(() -> {
            if (!over)
                what.run();
        });
    }

    /** What went wrong stays to be read; the game is one button away. */
    void failed(String why) {
        show(() -> {
            text.setText(why);
            bar.setVisibility(View.INVISIBLE);
            play.setText("Play");
            play.setVisibility(View.VISIBLE);
        });
    }

    private void look() {
        try {
            HttpURLConnection c = open(BuildConfig.UPDATES + "android.json");
            final JSONObject newest;
            try (InputStream in = c.getInputStream()) {
                ByteArrayOutputStream all = new ByteArrayOutputStream();
                byte[] part = new byte[4096];
                for (int n; (n = in.read(part)) >= 0 && all.size() < 65536;)
                    all.write(part, 0, n);
                newest = new JSONObject(all.toString("UTF-8"));
            }
            PackageInfo me = getPackageManager().getPackageInfo(getPackageName(), 0);
            if (newest.getInt("build") <= me.versionCode) {
                for (File f : getCacheDir().listFiles((dir, name) -> name.endsWith(".apk")))
                    f.delete();
                show(this::play);
                return;
            }
            ConnectivityManager net = (ConnectivityManager) getSystemService(Context.CONNECTIVITY_SERVICE);
            if (net.isActiveNetworkMetered())
                show(() -> ask(newest));
            else
                show(() -> start(newest));
        } catch (Exception e) {
            Log.w(TAG, "no news of newer builds", e);
            show(this::play);
        }
    }

    /** Where data costs money. */
    private void ask(JSONObject newest) {
        text.setText("There is a newer build: " + newest.optLong("size") / 1000000 + " MB, and this is not Wi-Fi.");
        update.setVisibility(View.VISIBLE);
        update.setOnClickListener(v -> start(newest));
    }

    private void start(JSONObject newest) {
        update.setVisibility(View.GONE);
        text.setText("Downloading build " + newest.optInt("build") + "...");
        bar.setMax((int) newest.optLong("size"));
        bar.setVisibility(View.VISIBLE);
        new Thread(() -> {
            try {
                File apk = fetch(newest);
                if (apk != null)
                    install(apk);
            } catch (Exception e) {
                Log.e(TAG, "updating", e);
                failed("The newer build could not be fetched: " + e.getMessage());
            }
        }).start();
    }

    private static HttpURLConnection open(String url) throws IOException {
        HttpURLConnection c = (HttpURLConnection) new URL(url).openConnection();
        c.setConnectTimeout(5000);
        c.setReadTimeout(20000);
        c.setUseCaches(false);
        return c;
    }

    private static String sum(File f) throws Exception {
        MessageDigest d = MessageDigest.getInstance("SHA-256");
        try (InputStream in = new FileInputStream(f)) {
            byte[] part = new byte[1 << 16];
            for (int n; (n = in.read(part)) >= 0;)
                d.update(part, 0, n);
        }
        StringBuilder s = new StringBuilder();
        for (byte b : d.digest())
            s.append(String.format("%02x", b));
        return s.toString();
    }

    /** The APK, also one that was fetched the last time and not installed. Null when the game has started instead. */
    private File fetch(JSONObject newest) throws Exception {
        String want = newest.getString("sha256");
        File apk = new File(getCacheDir(), "newest.apk");
        if (apk.exists() && sum(apk).equals(want))
            return apk;
        HttpURLConnection c = open(BuildConfig.UPDATES + newest.getString("apk"));
        try (InputStream in = c.getInputStream(); OutputStream out = new FileOutputStream(apk)) {
            byte[] part = new byte[1 << 16];
            int done = 0;
            for (int n; (n = in.read(part)) >= 0;) {
                if (over)
                    return null;
                out.write(part, 0, n);
                done += n;
                bar.setProgress(done);
            }
        }
        if (!sum(apk).equals(want)) {
            apk.delete();
            throw new IOException("it arrived damaged");
        }
        return apk;
    }

    private void install(File apk) throws IOException {
        PackageInstaller installer = getPackageManager().getPackageInstaller();
        PackageInstaller.SessionParams params =
            new PackageInstaller.SessionParams(PackageInstaller.SessionParams.MODE_FULL_INSTALL);
        params.setAppPackageName(getPackageName());
        params.setSize(apk.length());
        if (Build.VERSION.SDK_INT >= 31) // an app may replace itself without a question, once it may install at all
            params.setRequireUserAction(PackageInstaller.SessionParams.USER_ACTION_NOT_REQUIRED);
        int id = installer.createSession(params);
        try (PackageInstaller.Session session = installer.openSession(id)) {
            try (InputStream in = new FileInputStream(apk); OutputStream out = session.openWrite("app", 0, apk.length())) {
                byte[] part = new byte[1 << 16];
                for (int n; (n = in.read(part)) >= 0;)
                    out.write(part, 0, n);
                session.fsync(out);
            }
            Intent outcome = new Intent(this, InstallReceiver.class);
            int flags = PendingIntent.FLAG_UPDATE_CURRENT
                | (Build.VERSION.SDK_INT >= 31 ? PendingIntent.FLAG_MUTABLE : 0); // the system adds the outcome
            PendingIntent tell = PendingIntent.getBroadcast(this, id, outcome, flags);
            runOnUiThread(() -> {
                if (over) { // the game would be ended under the player's hands
                    installer.abandonSession(id);
                    return;
                }
                text.setText("Installing. The app closes for this: open it again when it has.");
                bar.setVisibility(View.INVISIBLE);
                play.setVisibility(View.INVISIBLE);
                try (PackageInstaller.Session s = installer.openSession(id)) {
                    s.commit(tell.getIntentSender());
                } catch (Exception e) {
                    Log.e(TAG, "installing", e);
                    failed("The newer build could not be installed: " + e.getMessage());
                }
            });
        }
    }
}
