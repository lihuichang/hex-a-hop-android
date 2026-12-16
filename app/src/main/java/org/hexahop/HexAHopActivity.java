package org.hexahop;

import android.content.res.AssetManager;
import android.os.Build;
import android.os.Bundle;
import android.util.Log;
import android.view.MotionEvent;
import android.view.View;
import android.view.WindowInsets;
import android.view.WindowInsetsController;

import org.libsdl.app.SDLActivity;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;

public class HexAHopActivity extends SDLActivity {
    private static final String TAG = "HexAHop";
    private static final String DATA_VERSION = "3";

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        extractAssets();
        // Let the window extend under the display cutout so no black bar is
        // left at the top of the screen.
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) {
            android.view.WindowManager.LayoutParams lp = getWindow().getAttributes();
            lp.layoutInDisplayCutoutMode =
                    android.view.WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
            getWindow().setAttributes(lp);
        }
        super.onCreate(savedInstanceState);
        hideSystemUi();
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus)
            hideSystemUi();
    }

    @SuppressWarnings("deprecation")
    private void hideSystemUi() {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            getWindow().setDecorFitsSystemWindows(false);
            WindowInsetsController controller = getWindow().getInsetsController();
            if (controller != null) {
                controller.hide(WindowInsets.Type.systemBars());
                controller.setSystemBarsBehavior(
                        WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
            }
        } else {
            getWindow().getDecorView().setSystemUiVisibility(
                    View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                            | View.SYSTEM_UI_FLAG_FULLSCREEN
                            | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                            | View.SYSTEM_UI_FLAG_LAYOUT_STABLE
                            | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                            | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION);
        }
    }

    @Override
    protected String[] getLibraries() {
        return new String[] { "main" };
    }

    /** On-screen controls are drawn in the black bars; SDL reports finger
     *  positions clamped to the game viewport, so those touches are handled
     *  natively and kept away from SDL. */
    private static native boolean nativeControlTouch(int action, float x, float y, int width, int height);

    @Override
    public boolean dispatchTouchEvent(MotionEvent ev) {
        View decor = getWindow().getDecorView();
        int w = decor.getWidth();
        int h = decor.getHeight();
        if (w > 0 && h > 0
                && nativeControlTouch(ev.getActionMasked(), ev.getX(), ev.getY(), w, h))
            return true;
        return super.dispatchTouchEvent(ev);
    }

    private void extractAssets() {
        File dataDir = new File(getFilesDir(), "data");
        File stamp = new File(dataDir, ".version");
        if (stamp.exists() && DATA_VERSION.equals(readText(stamp))) {
            return;
        }

        try {
            copyDir(getAssets(), "data", dataDir);
            writeText(stamp, DATA_VERSION);
        } catch (IOException e) {
            Log.e(TAG, "Unable to extract game data", e);
        }
    }

    private void copyDir(AssetManager assets, String path, File target) throws IOException {
        String[] children = assets.list(path);
        if (children == null)
            return;

        if (children.length == 0) {
            copyFile(assets, path, target);
            return;
        }

        if (!target.isDirectory() && !target.mkdirs())
            throw new IOException("Unable to create " + target);

        for (String child : children) {
            copyDir(assets, path + "/" + child, new File(target, child));
        }
    }

    private void copyFile(AssetManager assets, String path, File target) throws IOException {
        InputStream in = null;
        OutputStream out = null;
        try {
            in = assets.open(path, AssetManager.ACCESS_STREAMING);
            out = new FileOutputStream(target);
            byte[] buffer = new byte[32 * 1024];
            int count;
            while ((count = in.read(buffer)) > 0)
                out.write(buffer, 0, count);
        } finally {
            if (out != null)
                out.close();
            if (in != null)
                in.close();
        }
    }

    private static String readText(File file) {
        InputStream in = null;
        try {
            in = new FileInputStream(file);
            byte[] buffer = new byte[(int) file.length()];
            int total = 0;
            int count;
            while (total < buffer.length && (count = in.read(buffer, total, buffer.length - total)) > 0)
                total += count;
            return new String(buffer, 0, total, "UTF-8");
        } catch (IOException e) {
            return "";
        } finally {
            if (in != null) {
                try {
                    in.close();
                } catch (IOException ignored) {
                }
            }
        }
    }

    private static void writeText(File file, String text) throws IOException {
        OutputStream out = new FileOutputStream(file);
        try {
            out.write(text.getBytes("UTF-8"));
        } finally {
            out.close();
        }
    }
}
