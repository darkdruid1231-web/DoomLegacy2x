package org.doomlegacy.game;

import android.app.Activity;
import android.content.Intent;
import android.os.Bundle;
import android.os.Process;

/** Runs in a process of its own: ends that of the game, which cannot be loaded twice, and starts a new one. */
public class RestartActivity extends Activity {
    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        Process.killProcess(getIntent().getIntExtra("pid", 0));
        Intent game = new Intent(this, DoomActivity.class);
        game.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK);
        game.putExtra("args", getIntent().getStringArrayExtra("args"));
        startActivity(game);
        finish();
        Runtime.getRuntime().exit(0);
    }
}
