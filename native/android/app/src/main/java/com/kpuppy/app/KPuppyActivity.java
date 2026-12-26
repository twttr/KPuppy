package com.kpuppy.app;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.PixelFormat;
import android.os.Bundle;
import android.system.ErrnoException;
import android.system.Os;
import android.widget.RelativeLayout;

import org.libsdl.app.SDLActivity;
import org.libsdl.app.SDLSurface;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;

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
        if (mSurface == null) return; // SDL's libraries didn't load, and it has said so
        RelativeLayout.LayoutParams middle = new RelativeLayout.LayoutParams(-1, -1);
        middle.addRule(RelativeLayout.CENTER_IN_PARENT);
        mSurface.setLayoutParams(middle);
        // the film under it, seen where nothing is drawn
        mSurface.setZOrderMediaOverlay(true);
        mSurface.getHolder().setFormat(PixelFormat.TRANSLUCENT);
        mLayout.addView(Film.view(this), 0, new RelativeLayout.LayoutParams(-1, -1));
    }

    /** The native code reads files, not what's inside the package. */
    private void unpack(String name) throws IOException {
        File to = new File(getFilesDir(), "assets/" + name);
        to.getParentFile().mkdirs();
        try (InputStream in = getAssets().open(name); OutputStream out = new FileOutputStream(to)) {
            byte[] some = new byte[65536];
            for (int n; (n = in.read(some)) > 0; ) out.write(some, 0, n);
        }
    }

    /** The screens are drawn for 16:9 and higher, up to 4:3. Elsewhere there are bars. */
    @Override
    protected SDLSurface createSDLSurface(Context context) {
        return new SDLSurface(context) {
            @Override
            protected void onMeasure(int width, int height) {
                int w = MeasureSpec.getSize(width), h = MeasureSpec.getSize(height);
                setMeasuredDimension(Math.min(w, h * 16 / 9), Math.min(h, w * 3 / 4));
            }
        };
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
