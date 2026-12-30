package com.kpuppy.app;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.app.Service;
import android.content.Context;
import android.content.Intent;
import android.content.pm.ServiceInfo;
import android.net.ConnectivityManager;
import android.net.NetworkCapabilities;
import android.os.Build;
import android.os.IBinder;
import android.os.PowerManager;
import android.util.Log;

import org.libsdl.app.SDLActivity;

/** While films are fetched (platform/loader.c, on threads of the native code) this keeps the app alive behind another. */
public class Loads extends Service {
    private static PowerManager.WakeLock awake;
    private static boolean busy;

    /** Called on the loader's threads, about once a second and before each piece: films come only where data costs nothing. Without that the device may sleep. */
    static synchronized boolean may() {
        Context c = SDLActivity.getContext();
        if (c == null) return false;
        ConnectivityManager all = c.getSystemService(ConnectivityManager.class);
        NetworkCapabilities now = all.getNetworkCapabilities(all.getActiveNetwork());
        boolean may = now != null && now.hasCapability(NetworkCapabilities.NET_CAPABILITY_INTERNET) && now.hasCapability(NetworkCapabilities.NET_CAPABILITY_NOT_METERED);
        stayAwake(c, may && busy);
        return may;
    }

    /** What the notification says; null: there's nothing to fetch any more. */
    static synchronized void busy(String about) {
        Context c = SDLActivity.getContext();
        busy = about != null;
        if (c == null) return;
        Intent its = new Intent(c, Loads.class).putExtra("about", about);
        try {
            if (!busy) {
                stayAwake(c, false);
                c.stopService(its);
            } else if (Build.VERSION.SDK_INT >= 26) c.startForegroundService(its);
            else c.startService(its);
        } catch (RuntimeException e) { // Android allows no such start from behind another app: the films come while it's in front
            Log.w("KPuppy", "loads: " + e);
        }
    }

    private static void stayAwake(Context c, boolean on) {
        if (awake == null) {
            awake = c.getSystemService(PowerManager.class).newWakeLock(PowerManager.PARTIAL_WAKE_LOCK, "KPuppy:films");
            awake.setReferenceCounted(false);
        }
        if (on) awake.acquire(10 * 60 * 1000); // (at most till then, if nobody asks again)
        else if (awake.isHeld()) awake.release();
    }

    @Override
    public int onStartCommand(Intent intent, int flags, int id) {
        Notification.Builder note = Build.VERSION.SDK_INT >= 26 ? new Notification.Builder(this, "films") : new Notification.Builder(this);
        if (Build.VERSION.SDK_INT >= 26)
            getSystemService(NotificationManager.class).createNotificationChannel(new NotificationChannel("films", "KPuppy", NotificationManager.IMPORTANCE_LOW));
        String about = intent == null ? "" : intent.getStringExtra("about");
        note.setSmallIcon(android.R.drawable.stat_sys_download).setContentTitle("KPuppy").setContentText(about).setStyle(new Notification.BigTextStyle().bigText(about)).setOngoing(true)
                .setContentIntent(PendingIntent.getActivity(this, 0, new Intent(this, KPuppyActivity.class), PendingIntent.FLAG_IMMUTABLE));
        try {
            if (Build.VERSION.SDK_INT >= 29) startForeground(1, note.build(), ServiceInfo.FOREGROUND_SERVICE_TYPE_DATA_SYNC);
            else startForeground(1, note.build());
        } catch (RuntimeException e) {
            Log.w("KPuppy", "loads: " + e);
            stopSelf();
        }
        return START_NOT_STICKY;
    }

    /** From Android 15 on: six hours a day are the most. The rest comes while the app is in front. */
    @Override
    public void onTimeout(int id, int type) {
        stopSelf();
    }

    @Override
    public IBinder onBind(Intent intent) {
        return null;
    }
}
