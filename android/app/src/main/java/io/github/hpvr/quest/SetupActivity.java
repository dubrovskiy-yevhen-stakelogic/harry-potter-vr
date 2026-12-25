package io.github.hpvr.quest;

import android.app.Activity;
import android.content.ActivityNotFoundException;
import android.content.Intent;
import android.net.Uri;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.provider.DocumentsContract;
import android.view.Gravity;
import android.view.View;
import android.view.WindowManager;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.ScrollView;
import android.widget.TextView;
import java.io.File;
import java.io.IOException;

/** The first start without a PC: a normal window that asks for the player's game folder and prepares it. */
public final class SetupActivity extends Activity {
    private static final String INTRO = "This app needs your own US PC copy of Harry Potter and the Sorcerer's Stone (2001).\n\n"
        + "1. Copy the whole installed game folder to the headset, for example to Download/HP.\n"
        + "2. Press the button, open that folder and press \"Use this folder\".\n\n"
        + "The app copies the game and prepares it once. It takes about 10 minutes and 3.5 GB.";
    private final Handler ui = new Handler(Looper.getMainLooper());
    private GameFiles files;
    private TextView note, detail;
    private ProgressBar bar;
    private Button action;
    private boolean started;

    @Override public void onCreate(Bundle state) {
        super.onCreate(state);
        int pad = (int) (28 * getResources().getDisplayMetrics().density);
        ScrollView page = new ScrollView(this);
        page.setBackgroundColor(0xff14182b);
        page.setFillViewport(true);
        LinearLayout panel = new LinearLayout(this);
        panel.setOrientation(LinearLayout.VERTICAL);
        panel.setGravity(Gravity.CENTER);
        panel.setPadding(pad, pad, pad, pad);
        page.addView(panel);
        text(panel, 30, 0xffe9c877).setText(R.string.app_name);
        note = text(panel, 18, 0xffffffff);
        note.setPadding(0, pad / 2, 0, pad / 2);
        bar = new ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal);
        panel.addView(bar, new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, pad));
        detail = text(panel, 15, 0xffb9bfd6);
        detail.setPadding(0, pad / 3, 0, pad / 2);
        action = new Button(this);
        action.setTextSize(18);
        action.setAllCaps(false);
        panel.addView(action);
        setContentView(page);
        File external = getExternalFilesDir(null);
        try {
            if (external == null) throw new IOException("The headset storage is not available.");
            files = new GameFiles(external);
        } catch (IOException failure) {
            show(failure.getMessage(), "", -1, null, null);
        }
    }

    private TextView text(LinearLayout panel, int size, int color) {
        TextView view = new TextView(this);
        view.setTextSize(size);
        view.setTextColor(color);
        view.setGravity(Gravity.CENTER);
        panel.addView(view);
        return view;
    }

    @Override protected void onResume() {
        super.onResume();
        if (files != null) refresh();
    }

    @Override protected void onPause() {
        ui.removeCallbacksAndMessages(null);
        super.onPause();
    }

    private void refresh() {
        ui.removeCallbacksAndMessages(null);
        SetupJob job = SetupJob.current();
        boolean running = job != null && !job.finished;
        if (running) getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        else getWindow().clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        if (running) {
            show("Preparing your game", job.status + "\nKeep the headset on and this window open.", job.percent, null, null);
            ui.postDelayed(this::refresh, 300);
        } else if (job != null && !job.error.isEmpty()) {
            if (job.needsFolder) show(job.error, "", -1, "Choose the game folder", this::choose);
            else show(job.error, "The finished part is kept.", -1, "Try again", () -> begin(null));
        } else if (!files.needsSetup()) {
            play();
        } else if (files.filesReady()) {
            begin(null);  // the files are already in place, or an interrupted setup continues
        } else {
            show(INTRO, "", -1, "Choose the game folder", this::choose);
        }
    }

    private void show(String main, String small, int percent, String button, Runnable press) {
        note.setText(main);
        detail.setText(small);
        detail.setVisibility(small.isEmpty() ? View.GONE : View.VISIBLE);
        bar.setVisibility(percent < 0 ? View.GONE : View.VISIBLE);
        bar.setProgress(Math.max(0, percent));
        action.setVisibility(button == null ? View.GONE : View.VISIBLE);
        action.setText(button);
        action.setOnClickListener(press == null ? null : view -> press.run());
    }

    private void begin(Uri tree) {
        SetupJob.start(this, files, tree);
        refresh();
    }

    private void choose() {
        Intent pick = new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE).putExtra(DocumentsContract.EXTRA_INITIAL_URI,
            DocumentsContract.buildDocumentUri("com.android.externalstorage.documents", "primary:Download"));
        try { startActivityForResult(pick, 1); }
        catch (ActivityNotFoundException none) {
            show("This headset has no folder window. Copy the game folder with a cable to\nAndroid/data/" + getPackageName()
                + "/files/HP\nand start the app again.", "", -1, "Check again", this::refresh);
        }
    }

    @Override protected void onActivityResult(int request, int result, Intent data) {
        super.onActivityResult(request, result, data);
        if (request == 1 && result == RESULT_OK && data != null && data.getData() != null) begin(data.getData());
    }

    private void play() {
        if (started) return;
        started = true;
        startActivity(new Intent(this, HPVRActivity.class).setAction(Intent.ACTION_MAIN)
            .addCategory("com.oculus.intent.category.VR").addCategory("org.khronos.openxr.intent.category.IMMERSIVE_HMD")
            .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));
        finish();
    }
}
