package com.kpuppy.app;

import android.app.Activity;
import android.content.Context;
import android.content.pm.ActivityInfo;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.PixelFormat;
import android.media.AudioManager;
import android.os.Build;
import android.os.Bundle;
import android.provider.Settings;
import android.system.ErrnoException;
import android.system.Os;
import android.view.DisplayCutout;
import android.view.KeyEvent;
import android.view.View;
import android.view.WindowInsets;
import android.view.WindowManager;
import android.widget.RelativeLayout;

import androidx.lifecycle.Lifecycle;

import org.libsdl.app.SDLActivity;
import org.libsdl.app.SDLSurface;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.Objects;

public class KPuppyActivity extends SDLActivity {
    @Override
    protected void onCreate(Bundle state) {
        try {
            unpack("cacert.pem");
            for (String font : getAssets().list("fonts")) unpack("fonts/" + font);
            if (BuildConfig.DEBUG && getIntent().getExtras() != null) // a stand-in cinema, a script: am start -e KPUPPY_API ...
                for (String key : getIntent().getExtras().keySet())
                    if (key.startsWith("KPUPPY_")) Os.setenv(key, getIntent().getStringExtra(key), true);
        } catch (IOException | ErrnoException e) {
            throw new RuntimeException(e);
        }
        super.onCreate(state);
        if (!isPhone()) setRequestedOrientation(ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE);
        if (mSurface == null) return; // SDL's libraries didn't load, and it has said so
        RelativeLayout.LayoutParams middle = new RelativeLayout.LayoutParams(-1, -1);
        middle.addRule(RelativeLayout.CENTER_IN_PARENT);
        mSurface.setLayoutParams(middle);
        // the film under it, seen where nothing is drawn
        mSurface.setZOrderMediaOverlay(true);
        mSurface.getHolder().setFormat(PixelFormat.TRANSLUCENT);
        mLayout.addView(Film.view(this), 0, new RelativeLayout.LayoutParams(-1, -1));
        if (isAndroidTV()) return;
        overlay = new Overlay(this, this::taken);
        overlay.at(Lifecycle.State.CREATED);
        mLayout.addView(overlay.getView(), new RelativeLayout.LayoutParams(-1, -1));
    }

    private Overlay overlay; // Views.kt's, over SDL's surface; a TV has none
    private Taken taken;     // of the window by its menu; null: nothing, all is SDL's

    @Override protected void onResume() { super.onResume(); if (overlay != null) overlay.at(Lifecycle.State.RESUMED); }
    @Override protected void onPause() { if (overlay != null) overlay.at(Lifecycle.State.STARTED); super.onPause(); }
    @Override protected void onStop() { if (overlay != null) overlay.at(Lifecycle.State.CREATED); super.onStop(); }
    @Override protected void onDestroy() { if (overlay != null) overlay.at(Lifecycle.State.DESTROYED); super.onDestroy(); }

    /** The system's bars are there with the menu, and go when a title or a film has the screen. */
    private void taken(Taken its, boolean covers) {
        bars = its != null || covers;
        mSurface.getRootView().setSystemUiVisibility(bars ? UNDER_BARS : UNDER_BARS | View.SYSTEM_UI_FLAG_FULLSCREEN | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY);
        if (bars) getWindow().clearFlags(WindowManager.LayoutParams.FLAG_FULLSCREEN);
        else getWindow().addFlags(WindowManager.LayoutParams.FLAG_FULLSCREEN);
        if (Objects.equals(taken, its)) return;
        taken = its;
        mSurface.requestLayout();
    }

    private static final int UNDER_BARS = View.SYSTEM_UI_FLAG_LAYOUT_STABLE | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION;
    private boolean bars;

    /** (else SDL hides them again after two seconds) */
    @Override public void onSystemUiVisibilityChange(int how) { if (!bars) super.onSystemUiVisibilityChange(how); }

    /** The native code reads files, not what's inside the package. */
    private void unpack(String name) throws IOException {
        File to = new File(getFilesDir(), "assets/" + name);
        to.getParentFile().mkdirs();
        try (InputStream in = getAssets().open(name); OutputStream out = new FileOutputStream(to)) {
            byte[] some = new byte[65536];
            for (int n; (n = in.read(some)) > 0; ) out.write(some, 0, n);
        }
    }

    private static boolean isPhone() {
        return !isAndroidTV() && !isTablet(); // as platform/android/platform.c has it
    }

    /** The screens are drawn for all that's wider than 4:3, and for a phone held upright. What's under a camera stays free, and as much on the other side. */
    @Override
    protected SDLSurface createSDLSurface(Context context) {
        return new SDLSurface(context) {
            @Override
            protected void onMeasure(int width, int height) {
                int w = MeasureSpec.getSize(width), h = MeasureSpec.getSize(height);
                WindowInsets around = getRootWindowInsets();
                DisplayCutout camera = Build.VERSION.SDK_INT >= 28 && around != null ? around.getDisplayCutout() : null;
                boolean upright = h > w && isPhone();
                Taken its = taken;
                setTranslationX(its == null ? 0 : (its.getLeft() - its.getRight()) / 2f); // (it's in the middle)
                setTranslationY(its == null ? 0 : (its.getTop() - its.getBottom()) / 2f);
                if (its != null) {
                    w -= its.getLeft() + its.getRight();
                    h -= its.getTop() + its.getBottom();
                    setMeasuredDimension(w, upright ? h : Math.min(h, w * 3 / 4));
                    return;
                }
                if (camera != null && upright) h -= 2 * Math.max(camera.getSafeInsetTop(), camera.getSafeInsetBottom());
                else if (camera != null) w -= 2 * Math.max(camera.getSafeInsetLeft(), camera.getSafeInsetRight());
                setMeasuredDimension(w, upright ? h : Math.min(h, w * 3 / 4));
            }
        };
    }

    /** SDL knows of the media keys only the one that does both, as "play", and an Android remote often has no other: that's F12 here (player.c). */
    @Override public boolean dispatchKeyEvent(KeyEvent e) {
        int code = e.getKeyCode();
        code = code == KeyEvent.KEYCODE_MEDIA_PLAY_PAUSE ? KeyEvent.KEYCODE_F12 : code == KeyEvent.KEYCODE_MEDIA_PLAY ? KeyEvent.KEYCODE_MEDIA_PLAY_PAUSE
             : code == KeyEvent.KEYCODE_MEDIA_PAUSE ? KeyEvent.KEYCODE_BREAK : 0;
        return super.dispatchKeyEvent(code == 0 ? e : new KeyEvent(e.getDownTime(), e.getEventTime(), e.getAction(), code, e.getRepeatCount(), 0, e.getDeviceId(), 0, e.getFlags(), e.getSource()));
    }

    /** Of the screen's light or the sound, 0 to 1; to: below 0 only asks. Called from native code. The light is this window's own, the system's stays. */
    static float level(boolean loud, float to) {
        try {
            return levelOf(loud, to);
        } catch (RuntimeException e) { // (the sound may not be changed while "do not disturb" is on); one left to the native code would end the app
            return -1;
        }
    }

    private static float levelOf(boolean loud, float to) {
        Activity a = (Activity) getContext();
        if (loud) {
            float tv = Cast.level(to);
            if (tv >= 0) return tv;
            AudioManager sound = (AudioManager) a.getSystemService(AUDIO_SERVICE);
            int most = sound.getStreamMaxVolume(AudioManager.STREAM_MUSIC);
            if (to >= 0) sound.setStreamVolume(AudioManager.STREAM_MUSIC, Math.round(to * most), 0);
            return to >= 0 ? to : (float) sound.getStreamVolume(AudioManager.STREAM_MUSIC) / most;
        }
        if (to >= 0) {
            a.runOnUiThread(() -> {
                WindowManager.LayoutParams how = a.getWindow().getAttributes();
                how.screenBrightness = Math.max(0.01f, to);
                a.getWindow().setAttributes(how);
            });
            return to;
        }
        float own = a.getWindow().getAttributes().screenBrightness;
        return own >= 0 ? own : Math.min(1, Settings.System.getInt(a.getContentResolver(), Settings.System.SCREEN_BRIGHTNESS, 128) / 255f);
    }

    /** Called from native code (platform/android/platform.c), on its workers. */
    static Bitmap picture(byte[] file, int fitW, int fitH) {
        BitmapFactory.Options how = new BitmapFactory.Options();
        how.inJustDecodeBounds = true;
        BitmapFactory.decodeByteArray(file, 0, file.length, how);
        how.inJustDecodeBounds = false;
        how.inSampleSize = 1;
        while (how.outWidth / (how.inSampleSize * 2) >= fitW && how.outHeight / (how.inSampleSize * 2) >= fitH) how.inSampleSize *= 2;
        how.inPremultiplied = false;
        return BitmapFactory.decodeByteArray(file, 0, file.length, how);
    }
}
