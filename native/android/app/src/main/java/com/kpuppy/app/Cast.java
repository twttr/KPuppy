package com.kpuppy.app;

import android.app.Activity;
import android.content.Context;
import android.view.ContextThemeWrapper;

import androidx.mediarouter.app.MediaRouteChooserDialog;
import androidx.mediarouter.app.MediaRouteControllerDialog;

import com.google.android.gms.cast.CastMediaControlIntent;
import com.google.android.gms.cast.MediaInfo;
import com.google.android.gms.cast.MediaLoadRequestData;
import com.google.android.gms.cast.MediaSeekOptions;
import com.google.android.gms.cast.MediaStatus;
import com.google.android.gms.cast.framework.CastContext;
import com.google.android.gms.cast.framework.CastOptions;
import com.google.android.gms.cast.framework.CastSession;
import com.google.android.gms.cast.framework.OptionsProvider;
import com.google.android.gms.cast.framework.SessionManagerListener;
import com.google.android.gms.cast.framework.SessionProvider;
import com.google.android.gms.cast.framework.media.CastMediaOptions;
import com.google.android.gms.cast.framework.media.RemoteMediaClient;

import java.io.IOException;
import java.util.List;
import java.util.concurrent.Executors;

/** A film on a Chromecast, which fetches it by itself, with Google's own app there. Film.java's part for when it isn't shown here; on the main thread, but casts() and level(). */
public final class Cast implements OptionsProvider {
    private static volatile CastContext all; // null: a device without Google's services
    private static volatile float loud = -1;
    private static CastSession tv;
    private static int number, begins; // of the film asked for, so that an earlier one's answer is known as late; where that begins, ms
    private static boolean loaded, seen;
    private static String wrong;

    @Override
    public CastOptions getCastOptions(Context c) {
        // shortcut: no notification with buttons, so with the app away the next episode waits for its return; give it one if that's missed
        CastMediaOptions quiet = new CastMediaOptions.Builder().setNotificationOptions(null).setMediaSessionEnabled(false).build();
        return new CastOptions.Builder().setReceiverApplicationId(CastMediaControlIntent.DEFAULT_MEDIA_RECEIVER_APPLICATION_ID).setCastMediaOptions(quiet).build();
    }

    @Override
    public List<SessionProvider> getAdditionalSessionProviders(Context c) {
        return null;
    }

    static void start(Activity a) {
        if (all != null) return;
        try {
            CastContext.getSharedInstance(a.getApplicationContext(), Executors.newSingleThreadExecutor()).addOnSuccessListener(a, found -> {
                found.getSessionManager().addSessionManagerListener(new Heard(), CastSession.class);
                tv = found.getSessionManager().getCurrentCastSession();
                all = found;
            });
        } catch (RuntimeException e) { // no Google services, or too old ones
            all = null;
        }
    }

    static boolean casts() {
        return all != null;
    }

    /** The list of devices, or what can be done with the one it's on. */
    static void choose(Activity a) {
        if (all == null) return;
        Context look = new ContextThemeWrapper(a, androidx.appcompat.R.style.Theme_AppCompat); // the dialogs can't do without
        if (on()) {
            new MediaRouteControllerDialog(look).show();
            return;
        }
        MediaRouteChooserDialog list = new MediaRouteChooserDialog(look);
        list.setRouteSelector(all.getMergedSelector());
        list.show();
    }

    static boolean on() {
        return tv != null && tv.isConnected() && tv.getRemoteMediaClient() != null;
    }

    static String name() {
        String its = tv == null || tv.getCastDevice() == null ? null : tv.getCastDevice().getFriendlyName();
        return its == null || its.isEmpty() ? "Chromecast" : its;
    }

    static void load(String url, int from, boolean paused) {
        int its = ++number;
        begins = Math.max(0, from);
        loaded = seen = false;
        wrong = null;
        String kind = url.contains(".m3u8") ? "application/x-mpegurl" : url.contains(".mkv") ? "video/x-matroska" : "video/mp4";
        MediaInfo film = new MediaInfo.Builder(url).setStreamType(MediaInfo.STREAM_TYPE_BUFFERED).setContentType(kind).build();
        MediaLoadRequestData.Builder how = new MediaLoadRequestData.Builder().setMediaInfo(film).setAutoplay(!paused);
        if (from > 0) how.setCurrentTime(from); // a channel begins where it is now
        tv.getRemoteMediaClient().load(how.build()).setResultCallback(r -> {
            if (its != number) return;
            if (r.getStatus().isSuccess()) loaded = true;
            else wrong = "Chromecast: " + r.getStatus().getStatusCode();
        });
    }

    static void pause(boolean paused) {
        if (!on()) return;
        if (paused) tv.getRemoteMediaClient().pause();
        else tv.getRemoteMediaClient().play();
    }

    static void seek(int ms) {
        if (on()) tv.getRemoteMediaClient().seek(new MediaSeekOptions.Builder().setPosition(ms).build());
    }

    static void stop() {
        number++;
        if (on()) tv.getRemoteMediaClient().stop();
    }

    static int state() {
        RemoteMediaClient its = on() ? tv.getRemoteMediaClient() : null;
        if (its != null) loud = (float) tv.getVolume();
        MediaStatus is = its == null ? null : its.getMediaStatus();
        if (wrong != null) return Film.FAILED;
        if (!loaded || is == null) return Film.LOADING;
        switch (is.getPlayerState()) {
            case MediaStatus.PLAYER_STATE_PLAYING:
                seen = true;
                return Film.PLAYING;
            case MediaStatus.PLAYER_STATE_PAUSED:
                seen = true;
                return Film.PAUSED;
            case MediaStatus.PLAYER_STATE_BUFFERING:
                return seen ? Film.PLAYING : Film.LOADING;
            case MediaStatus.PLAYER_STATE_IDLE:
                if (is.getIdleReason() == MediaStatus.IDLE_REASON_FINISHED) return Film.ENDED;
                if (is.getIdleReason() != MediaStatus.IDLE_REASON_ERROR) return Film.PAUSED; // somebody else took the TV
                wrong = "Chromecast can't play it";
                return Film.FAILED;
            default:
                return Film.LOADING;
        }
    }

    static boolean seen() {
        return seen;
    }

    static boolean buffers() {
        return on() && tv.getRemoteMediaClient().isBuffering();
    }

    static String wrong() {
        return wrong;
    }

    static int position() {
        return seen && on() ? (int) tv.getRemoteMediaClient().getApproximateStreamPosition() : begins;
    }

    static int duration() {
        return seen && on() ? (int) Math.max(0, tv.getRemoteMediaClient().getStreamDuration()) : 0;
    }

    /** How loud the TV is, 0 to 1; to: below 0 only asks. -1: it isn't on a TV. On any thread. */
    static float level(float to) {
        if (loud < 0 || to < 0) return loud;
        loud = to;
        Film.main.post(() -> {
            try {
                if (on()) tv.setVolume(to);
            } catch (IOException | RuntimeException e) { // the TV has just gone
                loud = -1;
            }
        });
        return to;
    }

    private static final class Heard implements SessionManagerListener<CastSession> {
        private void here(CastSession s) {
            tv = s;
            Film.there();
        }

        private void gone() {
            tv = null;
            loud = -1;
            Film.here();
        }

        @Override public void onSessionStarted(CastSession s, String id) { here(s); }
        @Override public void onSessionResumed(CastSession s, boolean wasSuspended) { if (wasSuspended) tv = s; else here(s); }
        @Override public void onSessionEnded(CastSession s, int error) { gone(); }
        @Override public void onSessionStarting(CastSession s) { }
        @Override public void onSessionStartFailed(CastSession s, int error) { }
        @Override public void onSessionEnding(CastSession s) { }
        @Override public void onSessionResuming(CastSession s, String id) { }
        @Override public void onSessionResumeFailed(CastSession s, int error) { }
        @Override public void onSessionSuspended(CastSession s, int reason) { }
    }
}
