// WWE SmackDown vs. Raw 2011 - the game (SDL's activity running the port's
// native code; InstallActivity starts it once the game files are in place).

package io.github.kaikoclanworth1.svr2011;

import android.os.Bundle;
import android.system.ErrnoException;
import android.system.Os;
import android.util.Log;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;

import org.libsdl.app.SDLActivity;
import org.libsdl.app.SDLControllerManager;

public class GameActivity extends SDLActivity {
    // While the game runs (the launcher's Saves / Paint Tool tabs wait: it keeps its saves open).
    static volatile boolean running;

    // A controller's sticks, whichever view has the focus. SDL reads them only
    // in its game view's motion listener, and only for events whose source is
    // exactly SOURCE_JOYSTICK. When the phone keyboard's hidden text field has
    // the focus (the game's keyboard, the online overlay, a phone keyboard
    // tap), or a source carries more bits, the motion goes unhandled, and
    // Android turns an unhandled stick into D-pad key presses (ViewRootImpl's
    // synthetic joystick keys) that SDL takes as the controller's D-pad: the
    // left stick "becomes the D-pad" until the focus comes back
    // (bug 2.1.1: Galaxy S26 Ultra, Xbox Series X / PS5 controllers).
    @Override
    public boolean dispatchGenericMotionEvent(MotionEvent event) {
        if ((event.getSource() & InputDevice.SOURCE_CLASS_JOYSTICK) != 0 &&
            event.getActionMasked() == MotionEvent.ACTION_MOVE) {
            try {
                SDLControllerManager.handleJoystickMotionEvent(event);
                return true;  // (handled: no synthetic D-pad keys from it)
            } catch (RuntimeException e) {  // (SDL not set up: its libraries didn't load)
                Log.w("SvR2011", "joystick motion: " + e);
            }
        }
        return super.dispatchGenericMotionEvent(event);
    }

    // Belt and braces: D-pad keys Android made up from a stick (FLAG_FALLBACK,
    // from a joystick-class device) never reach the game - neither as the
    // controller's D-pad nor, while the controller is between a removal and
    // its re-add, as the arrow keys of the keyboard binds.
    @Override
    public boolean dispatchKeyEvent(KeyEvent event) {
        if ((event.getFlags() & KeyEvent.FLAG_FALLBACK) != 0 && IsDpad(event.getKeyCode()) &&
            FromJoystick(event)) {
            return true;
        }
        return super.dispatchKeyEvent(event);
    }

    private static boolean IsDpad(int key) {
        return key == KeyEvent.KEYCODE_DPAD_UP || key == KeyEvent.KEYCODE_DPAD_DOWN ||
               key == KeyEvent.KEYCODE_DPAD_LEFT || key == KeyEvent.KEYCODE_DPAD_RIGHT ||
               key == KeyEvent.KEYCODE_DPAD_UP_LEFT || key == KeyEvent.KEYCODE_DPAD_UP_RIGHT ||
               key == KeyEvent.KEYCODE_DPAD_DOWN_LEFT || key == KeyEvent.KEYCODE_DPAD_DOWN_RIGHT;
    }

    private static boolean FromJoystick(KeyEvent event) {
        if ((event.getSource() & InputDevice.SOURCE_CLASS_JOYSTICK) != 0) return true;
        InputDevice device = InputDevice.getDevice(event.getDeviceId());
        return device != null && (device.getSources() & InputDevice.SOURCE_CLASS_JOYSTICK) != 0;
    }

    // The device's own vibrator for player 1's rumble when the controller can't rumble (pad_types.cpp:
    // a handheld's built-in pad - AYN Thor / Odin, Retroid ... - has no vibrator on its InputDevice; its
    // motor is the device's). low / high: the game's two motor speeds, 0-65535; 0 and 0 stop it. An Xbox
    // 360 rumble holds until the game changes it: a long one-shot, cancelled or replaced on the next call.
    private int rumbleAmplitude;

    public synchronized void deviceRumble(int low, int high) {
        int amplitude = Math.round((low * 0.6f + high * 0.4f) / 65535f * 255f);
        amplitude = Math.max(0, Math.min(255, amplitude));
        if (amplitude == rumbleAmplitude) return;
        rumbleAmplitude = amplitude;
        try {
            android.os.Vibrator vibrator = DeviceVibrator();
            if (vibrator == null || !vibrator.hasVibrator()) return;
            if (amplitude == 0) {
                vibrator.cancel();
            } else if (android.os.Build.VERSION.SDK_INT >= 26) {
                vibrator.vibrate(android.os.VibrationEffect.createOneShot(60000,
                    vibrator.hasAmplitudeControl() ? amplitude : android.os.VibrationEffect.DEFAULT_AMPLITUDE));
            } else {
                vibrator.vibrate(60000);
            }
        } catch (Exception e) {
            Log.w("SvR2011", "rumble: device vibrator failed", e);
        }
    }

    private android.os.Vibrator DeviceVibrator() {
        if (android.os.Build.VERSION.SDK_INT >= 31) {
            android.os.VibratorManager manager =
                (android.os.VibratorManager) getSystemService(android.content.Context.VIBRATOR_MANAGER_SERVICE);
            if (manager != null) return manager.getDefaultVibrator();
        }
        return (android.os.Vibrator) getSystemService(android.content.Context.VIBRATOR_SERVICE);
    }

    @Override
    protected void onPause() {
        deviceRumble(0, 0);  // (no rumble left running behind another app)
        super.onPause();
    }

    @Override
    protected void onDestroy() {
        deviceRumble(0, 0);
        running = false;
        super.onDestroy();
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        running = true;
        InstallActivity.init(this);
        NoMedia.ensure(InstallActivity.gameFolder());  // (the movies out of the Gallery: NoMedia.java)
        // The native side's "program folder" (settings, saves, logs, disc
        // files): rex::filesystem::GetExecutableFolder() reads it. Set before
        // SDLActivity loads the libraries and starts the game's main.
        try {
            Os.setenv("REX_APP_FOLDER", InstallActivity.gameFolder().getAbsolutePath(), true);
            // Custom GPU drivers (src/gpu_driver.cpp): libadrenotools' hooks are with the app's libraries.
            Os.setenv("SVR2011_NATIVE_LIB_DIR", getApplicationInfo().nativeLibraryDir, true);
            Os.setenv("SVR2011_CACHE_DIR", getCacheDir().getAbsolutePath(), true);
            // Automated tests over USB debugging (tools/phone_session.ps1):
            // am start ... --es SVR2011_INPUT_FILE <file> --es SVR2011_USER_DATA <folder>
            // become the environment the game reads, as on the PC.
            Bundle extras = getIntent().getExtras();
            if (extras != null) {
                for (String key : extras.keySet()) {
                    Object value = extras.get(key);
                    if (key.startsWith("SVR2011_") && value != null) Os.setenv(key, value.toString(), true);
                }
            }
        } catch (ErrnoException e) {
            Log.e("SvR2011", "setenv failed", e);
        }
        super.onCreate(savedInstanceState);
        ProblemReport.ctx = getApplicationContext();  // (report.txt's "last exit" lines)
        current_ = this;
        PreferRate();
        GameModeSetup();
    }

    // Android 13+ Game Mode: the phone's game dashboard mode (logged: a measurement aid) and the game's state
    // (playing - the phone's game services may then favour it). Setting android_sustained_performance: the
    // clocks the phone can hold for long (lower peaks, no throttling dips) - for phones that support it.
    private void GameModeSetup() {
        try {
            if (android.os.Build.VERSION.SDK_INT >= 33) {
                android.app.GameManager gm = getSystemService(android.app.GameManager.class);
                if (gm != null) {
                    gm.setGameState(new android.app.GameState(false, android.app.GameState.MODE_GAMEPLAY_UNINTERRUPTIBLE));
                    Log.i("SvR2011", "game mode: " + gm.getGameMode() + " (1 standard, 2 performance, 3 battery, 4 custom)");
                }
            }
            // (tests: --es SVR2011_TEST_SUSTAINED 1)
            if (new GameSettings(InstallActivity.gameFolder()).getBool("android_sustained_performance", false)
                || "1".equals(Os.getenv("SVR2011_TEST_SUSTAINED"))) {
                android.os.PowerManager pm = getSystemService(android.os.PowerManager.class);
                boolean ok = pm != null && pm.isSustainedPerformanceModeSupported();
                if (ok) getWindow().setSustainedPerformanceMode(true);
                Log.i("SvR2011", "game mode: sustained performance " + (ok ? "on" : "not supported"));
            }
        } catch (Exception e) {
            Log.w("SvR2011", "game mode: setup failed", e);
        }
    }

    // The game runs at 60 fps; on a 120 Hz screen its frames land on 2 or 3
    // of the screen's refreshes in turn (8 / 25 ms: a steady judder). Asks for
    // the screen's 60 Hz mode (same size) while the game is in front - or, while
    // the game draws in-between frames (native_frame_interp: displayRate), the
    // mode nearest to their rate (120 for one a frame).
    private static volatile GameActivity current_;
    private static volatile int wantHz_ = 60;
    private static volatile android.view.SurfaceHolder holder_;

    private void PreferRate() {
        final int want = wantHz_;
        try {
            android.view.Display display = getWindowManager().getDefaultDisplay();
            android.view.Display.Mode current = display.getMode();
            android.view.Display.Mode best = null;
            for (android.view.Display.Mode m : display.getSupportedModes()) {
                if (m.getPhysicalWidth() != current.getPhysicalWidth() ||
                    m.getPhysicalHeight() != current.getPhysicalHeight()) continue;
                // (the nearest rate; of two as near, the higher)
                if (best == null || Math.abs(m.getRefreshRate() - want) < Math.abs(best.getRefreshRate() - want) - 0.5f ||
                    (Math.abs(Math.abs(m.getRefreshRate() - want) - Math.abs(best.getRefreshRate() - want)) <= 0.5f &&
                     m.getRefreshRate() > best.getRefreshRate()))
                    best = m;
            }
            if (best != null && Math.abs(best.getRefreshRate() - want) >= 1f && want == 60) best = null;  // (as before)
            android.view.WindowManager.LayoutParams lp = getWindow().getAttributes();
            lp.preferredDisplayModeId = best != null ? best.getModeId() : 0;
            lp.preferredRefreshRate = want;
            getWindow().setAttributes(lp);
            Log.i("SvR2011", "display: asked for " + want + " Hz (mode " + (best != null ? best.getModeId() + " at " +
                  best.getRefreshRate() + " Hz" : "-1") + ")");
        } catch (Exception e) {
            Log.w("SvR2011", "display: " + want + " Hz request failed", e);
        }
    }

    // (the game: the screen's highest rate at its size now - the in-between frames' room; 0: not known)
    public static int displayMaxHz() {
        GameActivity a = current_;
        if (a == null) return 0;
        try {
            android.view.Display display = a.getWindowManager().getDefaultDisplay();
            android.view.Display.Mode current = display.getMode();
            float best = 0;
            for (android.view.Display.Mode m : display.getSupportedModes()) {
                if (m.getPhysicalWidth() == current.getPhysicalWidth() &&
                    m.getPhysicalHeight() == current.getPhysicalHeight())
                    best = Math.max(best, m.getRefreshRate());
            }
            return Math.round(best);
        } catch (Exception e) {
            return 0;
        }
    }

    // (the game: in-between frames start or stop - the screen's rate for them, 60 without)
    public static void displayRate(int hz) {
        final GameActivity a = current_;
        wantHz_ = hz;
        if (a == null) return;
        a.runOnUiThread(() -> {
            a.PreferRate();
            android.view.SurfaceHolder h = holder_;
            if (h != null) Rate(h);
        });
    }

    // The game's surface votes for 60 fps itself (a fixed-rate source): the
    // compositor then runs the screen at 60 Hz (the window's preference
    // alone left the Fold's cover screen at 120 Hz).
    @Override
    protected org.libsdl.app.SDLSurface createSDLSurface(android.content.Context context) {
        // Setting android_surface_lines (the launcher's Display -> Screen resolution; Mali mode picks 720): the game's
        // surface that many lines tall, the screen's shape kept, and stretched over the whole screen by the phone's
        // compositor (its display hardware, not the GPU). The game's last two full-screen passes - its picture
        // scaled to the output, the output painted to the screen - then cover that many pixels instead of the
        // screen's own: on a Galaxy A51 (2400 x 1080, Mali-G72) they cost the GPU about 6 ms a frame, with a scene
        // of 640 x 360 in front of them. 0 or at least the screen's own lines: the screen's own, as before.
        // A surface view of a fixed size measures itself at that size, so it is told to fill its parent; touches
        // come in the view's pixels and are scaled to the surface's, which is what SDL divides them by.
        // (tests: --es SVR2011_TEST_SURFACE_LINES <lines>)
        int lines = 0;
        try {
            String test = Os.getenv("SVR2011_TEST_SURFACE_LINES");
            lines = test != null ? Integer.parseInt(test.trim())
                                 : new GameSettings(InstallActivity.gameFolder()).getInt("android_surface_lines", 0);
        } catch (Exception e) {
            lines = 0;
        }
        final int fillLines = lines >= 240 ? lines : 0;
        org.libsdl.app.SDLSurface surface = fillLines == 0 ? super.createSDLSurface(context) : new org.libsdl.app.SDLSurface(context) {
            private boolean sized_;
            private int surfaceW_;
            @Override protected void onAttachedToWindow() {
                super.onAttachedToWindow();
                android.view.ViewGroup.LayoutParams lp = getLayoutParams();
                if (lp != null) {
                    lp.width = android.view.ViewGroup.LayoutParams.MATCH_PARENT;
                    lp.height = android.view.ViewGroup.LayoutParams.MATCH_PARENT;
                    setLayoutParams(lp);
                }
            }
            @Override protected void onSizeChanged(int w, int h, int ow, int oh) {
                super.onSizeChanged(w, h, ow, oh);
                // (landscape: the lines are the view's height. Again whenever the view's shape changes - it is
                // first laid out with the system bars' room, 2168 x 1008 on a 2400 x 1080 screen, then without)
                if (w <= 0 || h <= fillLines) return;
                int sw = Math.round((float) w * fillLines / h) & ~1;
                if (sized_ && sw == surfaceW_) return;
                sized_ = true;
                surfaceW_ = sw;
                getHolder().setFixedSize(sw, fillLines);
                Log.i("SvR2011", "display: surface " + sw + "x" + fillLines + " stretched over " + w + "x" + h);
            }
            @Override public void surfaceChanged(android.view.SurfaceHolder holder, int format, int width, int height) {
                super.surfaceChanged(holder, format, width, height);
                // SDL tells the game the screen's density, and the game's overlay (touch buttons, fps text, menus
                // of ours) is laid out in units of it. With fewer pixels on the same screen those came out bigger
                // by screen lines / surface lines (fps box over MENU / EDIT at 720 on a 1080-line screen): the
                // density is told again, less by that much, so the overlay covers the screen as at full size.
                // (SDL reads it when its video starts, after this first call)
                if (SDLActivity.mSingleton == null || mDisplay == null) return;
                try {
                    android.util.DisplayMetrics real = new android.util.DisplayMetrics();
                    mDisplay.getRealMetrics(real);
                    int screenLines = Math.min(real.widthPixels, real.heightPixels);
                    if (height <= 0 || height >= screenLines) return;
                    float density = real.densityDpi / 160.0f * height / screenLines;
                    SDLActivity.nativeSetScreenResolution(width, height, real.widthPixels, real.heightPixels, density, mDisplay.getRefreshRate());
                    Log.i("SvR2011", "display: density " + density + " for " + height + " of " + screenLines + " lines");
                } catch (Exception ignored) {
                }
            }
            @Override public boolean onTouch(android.view.View v, android.view.MotionEvent event) {
                if (!sized_ || v.getWidth() <= 0 || v.getHeight() <= 0 || mWidth <= 1 || mHeight <= 1) return super.onTouch(v, event);
                android.view.MotionEvent scaled = android.view.MotionEvent.obtain(event);
                android.graphics.Matrix m = new android.graphics.Matrix();
                m.setScale(mWidth / v.getWidth(), mHeight / v.getHeight());
                scaled.transform(m);
                boolean handled = super.onTouch(v, scaled);
                scaled.recycle();
                return handled;
            }
        };
        // (test aid: SVR2011_TEST_SURFACE=480x216 - a surface smaller than the screen, as a phone's game downscaling
        // makes it: report e69c2e)
        String fixed = Os.getenv("SVR2011_TEST_SURFACE");
        if (fixed != null && fixed.matches("\\d+x\\d+")) {
            String[] wh = fixed.split("x");
            surface.getHolder().setFixedSize(Integer.parseInt(wh[0]), Integer.parseInt(wh[1]));
            Log.i("SvR2011", "test: surface fixed at " + fixed);
        }
        surface.getHolder().addCallback(new android.view.SurfaceHolder.Callback() {
            @Override public void surfaceCreated(android.view.SurfaceHolder holder) { holder_ = holder; Rate(holder); }
            @Override public void surfaceChanged(android.view.SurfaceHolder holder, int f, int w, int h) { holder_ = holder; Rate(holder); }
            @Override public void surfaceDestroyed(android.view.SurfaceHolder holder) { holder_ = null; }
        });
        return surface;
    }

    private static void Rate(android.view.SurfaceHolder holder) {
        if (android.os.Build.VERSION.SDK_INT < 31) return;  // (Android 10 / 11: the display mode above only)
        try {
            holder.getSurface().setFrameRate((float) wantHz_, android.view.Surface.FRAME_RATE_COMPATIBILITY_FIXED_SOURCE,
                                             android.view.Surface.CHANGE_FRAME_RATE_ALWAYS);
        } catch (Exception e) {
            Log.w("SvR2011", "display: surface frame rate failed", e);
        }
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) PreferRate();  // (the Fold: the other screen has its own modes)
    }

    // Settings on the command line (tests: --es args "--audio_mute=true ..."); a value with spaces in double
    // quotes stays one (--dbg_match="people=EDGE,KANE cpu=all"), the quotes left out.
    @Override
    protected String[] getArguments() {
        Bundle extras = getIntent().getExtras();
        String args = extras != null ? extras.getString("args") : null;
        java.util.List<String> out = new java.util.ArrayList<>();
        if (args == null) return new String[0];
        StringBuilder word = new StringBuilder();
        boolean quoted = false, any = false;
        for (char ch : args.toCharArray()) {
            if (ch == '"') {
                quoted = !quoted;
                any = true;
            } else if (Character.isWhitespace(ch) && !quoted) {
                if (any) out.add(word.toString());
                word.setLength(0);
                any = false;
            } else {
                word.append(ch);
                any = true;
            }
        }
        if (any) out.add(word.toString());
        return out.toArray(new String[0]);
    }

    @Override
    protected String[] getLibraries() {
        // Dependencies first: libmain.so (the game, with SDL_main) needs the
        // runtime (with SDL); the GPU plugin is loaded by name at startup.
        return new String[] { "c++_shared", "rexruntime", "rexgpu-xenos", "main" };
    }
}
