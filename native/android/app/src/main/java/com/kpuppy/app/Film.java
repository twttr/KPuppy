package com.kpuppy.app;

import android.app.Activity;
import android.graphics.Color;
import android.os.Handler;
import android.os.Looper;
import android.view.SurfaceView;
import android.view.ViewGroup;
import android.widget.FrameLayout;

import androidx.media3.common.AudioAttributes;
import androidx.media3.common.C;
import androidx.media3.common.Format;
import androidx.media3.common.MediaItem;
import androidx.media3.common.PlaybackException;
import androidx.media3.common.Player;
import androidx.media3.common.TrackSelectionOverride;
import androidx.media3.common.Tracks;
import androidx.media3.common.VideoSize;
import androidx.media3.datasource.DefaultDataSource;
import androidx.media3.datasource.DefaultHttpDataSource;
import androidx.media3.exoplayer.ExoPlayer;
import androidx.media3.exoplayer.source.DefaultMediaSourceFactory;

/** A film under SDL's surface, for platform/android/video.c, which calls play(), pause()... on its own thread. The player lives on the main one. */
final class Film {
    /** VideoState in video.h. */
    static final int LOADING = 1, PLAYING = 2, PAUSED = 3, ENDED = 4, FAILED = 5;
    static final Handler main = new Handler(Looper.getMainLooper());
    private static Activity activity;
    private static FrameLayout under;
    private static SurfaceView picture;
    private static ExoPlayer player;
    private static int number, voice; // the film's, as platform/android/video.c counts them; the track to take once they're known, or -1
    private static float form; // the picture's width by its height, 0: not known yet
    private static boolean shown, away; // away: it's on a TV, and Cast has it
    private static String address; // the film's; null: there's none
    private static int chosen; // the track that was asked for
    private static int place; // where it was last, ms
    private static final Runnable tick = Film::tell;

    /** What the film does. Of an earlier film's number it's not heeded. */
    private static native void told(int number, int state, boolean shown, boolean buffering, int position, int duration, String error, String tv);

    /** The audio tracks: "ru:6,en:2", a language and the channels of each. */
    private static native void voices(int number, String all);

    /** Before SDL's surface is there, which lies over this one. */
    static FrameLayout view(Activity a) {
        activity = a;
        under = new FrameLayout(a);
        under.setBackgroundColor(Color.BLACK);
        under.addOnLayoutChangeListener((v, l, t, r, b, wasL, wasT, wasR, wasB) -> {
            if (r - l != wasR - wasL || b - t != wasB - wasT) main.post(Film::fit); // a phone was turned
        });
        Cast.start(a);
        return under;
    }

    static void play(int its, String url, int from, int track) {
        main.post(() -> {
            drop();
            number = its;
            chosen = track;
            address = url;
            begin(from, false);
        });
    }

    /** The film on the TV that was chosen, else here. */
    private static void begin(int from, boolean paused) {
        place = from;
        voice = chosen;
        away = Cast.on();
        if (away) {
            Cast.load(address, from, paused); // shortcut: with the voice the stream has first, if they aren't files of their own
            tell();
            return;
        }
        String url = address;
        DefaultHttpDataSource.Factory http = new DefaultHttpDataSource.Factory().setUserAgent("KPuppy/" + BuildConfig.VERSION_NAME).setAllowCrossProtocolRedirects(true);
        player = new ExoPlayer.Builder(activity).setMediaSourceFactory(new DefaultMediaSourceFactory(new DefaultDataSource.Factory(activity, http))).build();
        player.setAudioAttributes(new AudioAttributes.Builder().setUsage(C.USAGE_MEDIA).setContentType(C.AUDIO_CONTENT_TYPE_MOVIE).build(), true);
        player.setHandleAudioBecomingNoisy(true);
        // the subtitles are drawn by the app
        player.setTrackSelectionParameters(player.getTrackSelectionParameters().buildUpon().setTrackTypeDisabled(C.TRACK_TYPE_TEXT, true).build());
        player.addListener(new Heard());
        picture = new SurfaceView(activity);
        picture.setKeepScreenOn(true);
        under.addView(picture, new FrameLayout.LayoutParams(-1, -1, 17 /* the middle */));
        player.setVideoSurfaceView(picture);
        if (from > 0) player.setMediaItem(MediaItem.fromUri(url), from);
        else player.setMediaItem(MediaItem.fromUri(url)); // a channel begins where it is now
        player.setPlayWhenReady(!paused);
        player.prepare();
        tell();
    }

    /** A TV was chosen: it goes on there. */
    static void there() {
        if (address == null || away) return;
        boolean paused = player != null && !player.getPlayWhenReady();
        release();
        begin(place, paused);
    }

    /** The TV is off or was let go of: it waits here where it was. */
    static void here() {
        if (address == null || !away) return;
        begin(place, true);
    }

    static boolean casts() {
        return Cast.casts();
    }

    static void cast() {
        main.post(() -> Cast.choose(activity));
    }

    static void pause(boolean paused) {
        main.post(() -> {
            if (away) Cast.pause(paused);
            if (player == null) return;
            player.setPlayWhenReady(!paused);
            picture.setKeepScreenOn(!paused);
        });
    }

    static void seek(int ms) {
        main.post(() -> {
            if (away) Cast.seek(ms);
            if (player != null) player.seekTo(ms);
            tell();
        });
    }

    static void voice(int k) {
        main.post(() -> {
            chosen = voice = k;
            if (player != null) take(player.getCurrentTracks());
        });
    }

    static void stop() {
        main.post(Film::drop);
    }

    private static void drop() {
        if (away) Cast.stop();
        away = false;
        address = null;
        release();
    }

    private static void release() {
        main.removeCallbacks(tick);
        if (player == null) return;
        player.release();
        player = null;
        shown = false;
        form = 0;
        under.removeView(picture);
        picture = null;
    }

    private static void tell() {
        main.removeCallbacks(tick);
        if (away) {
            int state = Cast.state();
            place = Cast.position();
            told(number, state, Cast.seen(), Cast.buffers(), place, Cast.duration(), Cast.wrong(), Cast.name());
            if (state != FAILED) main.postDelayed(tick, 200);
            return;
        }
        if (player == null) return;
        PlaybackException wrong = player.getPlayerError();
        int is = player.getPlaybackState();
        long length = player.getDuration();
        int state = wrong != null ? FAILED : is == Player.STATE_ENDED ? ENDED : !shown && is == Player.STATE_BUFFERING ? LOADING
                : player.getPlayWhenReady() && player.getPlaybackSuppressionReason() == Player.PLAYBACK_SUPPRESSION_REASON_NONE ? PLAYING : PAUSED;
        place = (int) player.getCurrentPosition();
        told(number, state, shown, is == Player.STATE_BUFFERING, place, length == C.TIME_UNSET ? 0 : (int) length,
                wrong == null ? null : wrong.getErrorCodeName(), null);
        if (wrong == null) main.postDelayed(tick, 200);
    }

    /** One of the audio tracks, in the order that voices() named them. */
    private static void take(Tracks tracks) {
        int k = 0;
        for (Tracks.Group g : tracks.getGroups()) {
            if (g.getType() != C.TRACK_TYPE_AUDIO || k++ != voice) continue;
            voice = -1;
            player.setTrackSelectionParameters(player.getTrackSelectionParameters().buildUpon().setOverrideForType(new TrackSelectionOverride(g.getMediaTrackGroup(), 0)).build());
            return;
        }
    }

    private static final class Heard implements Player.Listener {
        @Override
        public void onEvents(Player p, Player.Events events) {
            tell();
        }

        @Override
        public void onRenderedFirstFrame() {
            shown = true;
        }

        @Override
        public void onTracksChanged(Tracks tracks) {
            StringBuilder all = new StringBuilder();
            for (Tracks.Group g : tracks.getGroups()) {
                if (g.getType() != C.TRACK_TYPE_AUDIO) continue;
                Format f = g.getTrackFormat(0);
                all.append(all.length() > 0 ? "," : "").append(f.language == null ? "" : f.language).append(':').append(Math.max(0, f.channelCount));
            }
            voices(number, all.toString());
            take(tracks);
        }

        @Override
        public void onVideoSizeChanged(VideoSize size) {
            if (size.width == 0 || size.height == 0) return;
            form = size.width * size.pixelWidthHeightRatio / size.height;
            fit();
        }
    }

    /** The whole picture, with bars where its form isn't the screen's. */
    private static void fit() {
        if (picture == null || form == 0) return;
        int w = under.getWidth(), h = under.getHeight();
        ViewGroup.LayoutParams to = picture.getLayoutParams();
        to.width = Math.min(w, Math.round(h * form));
        to.height = Math.min(h, Math.round(w / form));
        picture.setLayoutParams(to);
    }
}
