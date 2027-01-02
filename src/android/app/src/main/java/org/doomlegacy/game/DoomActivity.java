package org.doomlegacy.game;

import android.app.Activity;
import android.content.Context;
import android.content.Intent;
import android.database.Cursor;
import android.net.Uri;
import android.net.wifi.WifiManager;
import android.os.Build;
import android.os.Bundle;
import android.os.Process;
import android.provider.DocumentsContract;
import android.provider.OpenableColumns;
import android.util.Log;
import android.widget.Toast;

import java.io.BufferedInputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.io.FileWriter;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import java.util.Locale;
import java.util.zip.ZipEntry;
import java.util.zip.ZipInputStream;

import org.libsdl.app.SDLActivity;

/** The game. Its native side is interface/sdl/i_android.cpp. */
public class DoomActivity extends SDLActivity {
    private static final String TAG = "DoomLegacy";
    private static final int ADD_GAMES = 4711;

    /** As in engine/game_list.cpp: other names are not found. */
    private static final List<String> KNOWN = Arrays.asList(
        "doom2.wad", "doomu.wad", "doom.wad", "heretic.wad", "hexen.wad", "tnt.wad", "plutonia.wad", "doom1.wad",
        "heretic1.wad", "chex1.wad", "chex.wad", "chex3.wad", "freedoom2.wad", "freedoom1.wad");

    /** For UpdateActivity: there is a game already. */
    static boolean running;

    private WifiManager.MulticastLock lanGames;

    @Override
    protected String[] getLibraries() {
        return new String[] {"SDL3", "SDL3_mixer", "main"};
    }

    @Override
    protected String[] getArguments() {
        String[] args = getIntent().getStringArrayExtra("args");
        return args != null ? args : new String[0];
    }

    @Override
    protected void onCreate(Bundle state) {
        running = true;
        super.onCreate(state);
        // without it a phone does not hear the games on its network
        WifiManager wifi = (WifiManager) getApplicationContext().getSystemService(Context.WIFI_SERVICE);
        if (wifi != null) {
            lanGames = wifi.createMulticastLock(TAG);
            lanGames.setReferenceCounted(false);
        }
    }

    @Override
    protected void onDestroy() {
        running = false;
        super.onDestroy();
    }

    @Override
    protected void onResume() {
        super.onResume();
        if (lanGames != null)
            lanGames.acquire();
    }

    @Override
    protected void onPause() {
        if (lanGames != null)
            lanGames.release();
        super.onPause();
    }

    /** Called by the game. */
    public void restart(String[] args) {
        Intent i = new Intent(this, RestartActivity.class);
        i.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
        i.putExtra("pid", Process.myPid());
        i.putExtra("args", args);
        startActivity(i);
    }

    /** Called by the game. */
    public void quit() {
        runOnUiThread(() -> {
            finishAndRemoveTask();
            Process.killProcess(Process.myPid());
        });
    }

    /** Called by the game: the player picks WAD files, or zip files with WADs in them. */
    public void addGames() {
        runOnUiThread(() -> {
            Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
            i.addCategory(Intent.CATEGORY_OPENABLE);
            i.setType("*/*");
            i.putExtra(Intent.EXTRA_ALLOW_MULTIPLE, true);
            if (Build.VERSION.SDK_INT >= 26) // most WADs will be there
                i.putExtra(DocumentsContract.EXTRA_INITIAL_URI,
                    DocumentsContract.buildDocumentUri("com.android.externalstorage.documents", "primary:Download"));
            try {
                startActivityForResult(i, ADD_GAMES);
            } catch (Exception e) {
                say("This device has no app to choose files with.");
            }
        });
    }

    @Override
    protected void onActivityResult(int request, int result, Intent data) {
        if (request != ADD_GAMES) {
            super.onActivityResult(request, result, data);
            return;
        }
        if (result != Activity.RESULT_OK || data == null)
            return;
        List<Uri> files = new ArrayList<>();
        if (data.getClipData() != null)
            for (int i = 0; i < data.getClipData().getItemCount(); i++)
                files.add(data.getClipData().getItemAt(i).getUri());
        else if (data.getData() != null)
            files.add(data.getData());
        say("Copying...");
        new Thread(() -> copy(files)).start();
    }

    private void copy(List<Uri> files) {
        File added = null;
        String wrong = null;
        for (Uri uri : files) {
            String name = nameOf(uri);
            try (InputStream in = new BufferedInputStream(getContentResolver().openInputStream(uri))) {
                if (name.toLowerCase(Locale.ROOT).endsWith(".zip")) {
                    ZipInputStream zip = new ZipInputStream(in);
                    boolean any = false;
                    for (ZipEntry e; (e = zip.getNextEntry()) != null;) {
                        File f = e.isDirectory() ? null : keep(e.getName(), zip);
                        if (f != null) {
                            added = f;
                            any = true;
                        }
                    }
                    if (!any)
                        wrong = name + " has no game in it.";
                } else {
                    File f = keep(name, in);
                    if (f != null)
                        added = f;
                    else
                        wrong = name + " is not a game this knows. Games have names such as doom2.wad or heretic.wad.";
                }
            } catch (Exception e) {
                Log.e(TAG, "copying " + name, e);
                wrong = "Could not copy " + name + ".";
            }
        }
        if (wrong != null)
            say(wrong);
        if (added == null)
            return;
        try {
            File home = new File(home(), "legacy");
            home.mkdirs();
            try (FileWriter w = new FileWriter(new File(home, "game.cfg"))) {
                w.write(added.getPath() + "\n");
            }
        } catch (IOException e) {
            Log.e(TAG, "game.cfg", e);
        }
        restart(new String[0]); // with that game
    }

    /** Copies a game, or leaves it. Returns the new file, or null. */
    private File keep(String path, InputStream in) throws IOException {
        // browsers save a second copy as "DOOM2 (1).WAD"
        String name = path.substring(path.lastIndexOf('/') + 1).toLowerCase(Locale.ROOT)
            .replaceFirst("\\s*\\(\\d+\\)(?=\\.wad$)", "");
        if (!KNOWN.contains(name))
            return null;
        byte[] part = new byte[1 << 16];
        int n = 0;
        while (n < 4) {
            int got = in.read(part, n, part.length - n);
            if (got < 0)
                return null;
            n += got;
        }
        if (part[0] != 'I' || part[1] != 'W' || part[2] != 'A' || part[3] != 'D')
            return null;
        File to = new File(home(), name), unfinished = new File(home(), name + ".part");
        try (OutputStream out = new FileOutputStream(unfinished)) {
            for (; n >= 0; n = in.read(part))
                out.write(part, 0, n);
        } catch (IOException e) {
            unfinished.delete();
            throw e;
        }
        if (!unfinished.renameTo(to))
            throw new IOException("rename to " + to);
        return to;
    }

    /** The same as in I_AndroidStart. */
    private File home() {
        File outside = getExternalFilesDir(null);
        return outside != null ? outside : getFilesDir();
    }

    private String nameOf(Uri uri) {
        try (Cursor c = getContentResolver().query(uri, new String[] {OpenableColumns.DISPLAY_NAME}, null, null, null)) {
            if (c != null && c.moveToFirst() && c.getString(0) != null)
                return c.getString(0);
        } catch (Exception e) {
            Log.w(TAG, "no name for " + uri, e);
        }
        String last = uri.getLastPathSegment();
        return last != null ? last : "file";
    }

    private void say(String text) {
        runOnUiThread(() -> Toast.makeText(this, text, Toast.LENGTH_LONG).show());
    }
}
