package io.github.eladerino.jsrfencore;

import android.app.AlertDialog;
import android.content.pm.ActivityInfo;
import android.hardware.input.InputManager;
import android.os.Bundle;
import android.util.Log;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.ViewGroup;
import android.widget.RelativeLayout;
import android.widget.Toast;

import java.io.File;

import org.libsdl.app.SDLActivity;

/**
 * The game: SDL's activity, which loads libSDL2.so and libmain.so (the
 * engine) and calls its SDL_main with the folders below
 * (port/android/jsrf_android.c reads them). On top of SDL's surface, the
 * on-screen controls (TouchPadView) while no controller is connected, and
 * the settings button.
 */
public class JsrfActivity extends SDLActivity
        implements TouchPadView.Listener, InputManager.InputDeviceListener {

    /* port/android/jsrf_android.c */
    static native void nativeTouch(int buttons, int analog, int x, int y, boolean stick, boolean shown);
    static native boolean nativeWidescreen();
    static native void nativeSetWidescreen(boolean on);
    static native boolean nativeRstickCamera();
    static native void nativeSetRstickCamera(boolean on);
    /* The touch camera (TouchPadView): a drag's turn in radians, or a recentre;
     * and the floating right stick, -32767..32767 each way, y up. */
    static native void nativeTouchLook(float dyaw, float dpitch, boolean recentre);
    static native void nativeTouchRstick(int x, int y, boolean on);
    static native String nativeVersion();
    static native void nativeLog(String line);
    /* The Encore menu (src/nv2a_dk/gl): opened from the gear; while it is
     * open the pad hands it every finger. */
    static native boolean nativeHasMenu();
    static native boolean nativeMenuIsOpen();
    static native void nativeMenuOpen(boolean on);
    static native void nativeMenuTouch(float fx, float fy, boolean down);

    private TouchPadView mPad;
    /* The phone's own menu panel (EncoreMenu.java); null in a build
     * without the Encore menu, which keeps the touch settings dialog. */
    private EncoreMenu mMenu;
    /* The stock-widget phone panel (EncoreMenu, 0.2.5) is parked: it lost
     * the menu's look and its taps never reached the core on the phone.
     * Encore's own menu draws instead, sized for a finger
     * (dk_ui_touch_scale), with drag and fling scrolling. */
    private static final boolean PHONE_PANEL = false;
    private InputManager mInput;
    private String mPadsSaid = "";

    @Override
    protected String[] getLibraries() {
        return new String[] { "SDL2", "main" };
    }

    @Override
    protected String[] getArguments() {
        File data = getExternalFilesDir(null);
        return new String[] {
            new File(data, "game").getAbsolutePath(),   /* default.xbe and Media/ */
            data.getAbsolutePath(),                      /* Logs/, settings, save/ */
            getCacheDir().getAbsolutePath(),             /* temporary files */
        };
    }

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        if (mLayout == null) return;        /* SDL could not load the engine: it says so */
        mPad = new TouchPadView(this, this);
        mLayout.addView(mPad, new RelativeLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
        if (PHONE_PANEL && EncoreMenu.available()) {
            mMenu = new EncoreMenu(this, mLayout, shown -> { if (mPad != null) mPad.setMenu(shown); });
            mMenu.start();
        }
        mInput = (InputManager) getSystemService(INPUT_SERVICE);
        if (mInput != null) mInput.registerInputDeviceListener(this, null);
        updateControls();
        updateCamera();
    }

    @Override
    protected void onPause() {
        if (mPad != null) mPad.reset();
        super.onPause();
    }

    @Override
    protected void onDestroy() {
        if (mInput != null) mInput.unregisterInputDeviceListener(this);
        if (mMenu != null) mMenu.stop();
        super.onDestroy();
    }

    /** Landscape, either way up. SDL would let a resizable window turn with
     *  the phone, into portrait too. */
    @Override
    public void setOrientationBis(int w, int h, boolean resizable, String hint) {
        setRequestedOrientation(ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE);
    }

    /* ---- controllers and the on-screen controls ---- */

    @Override public void onInputDeviceAdded(int id)   { updateControls(); }
    @Override public void onInputDeviceRemoved(int id) { updateControls(); }
    @Override public void onInputDeviceChanged(int id) { updateControls(); }

    /** Android calls it a gamepad or a joystick. */
    private static boolean looksLikePad(InputDevice d) {
        if (d == null || d.isVirtual()) return false;
        int s = d.getSources();
        return (s & InputDevice.SOURCE_GAMEPAD) == InputDevice.SOURCE_GAMEPAD
            || (s & InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK;
    }

    /** Its sticks' and triggers' axes, and its d-pad's when it reports one as
     *  axes: {axes, hat axes}, counted as SDL counts them. */
    private static int[] axesOf(InputDevice d) {
        int axes = 0, hats = 0;
        for (InputDevice.MotionRange r : d.getMotionRanges()) {
            if ((r.getSource() & InputDevice.SOURCE_CLASS_JOYSTICK) == 0) continue;
            if (r.getAxis() == MotionEvent.AXIS_HAT_X || r.getAxis() == MotionEvent.AXIS_HAT_Y) hats++;
            else axes++;
        }
        return new int[] { axes, hats };
    }

    /** A controller: a gamepad with a stick or a d-pad that reports as axes.
     *
     *  Being called a gamepad is not enough. Phones list some of their own
     *  parts as gamepads -- the fingerprint reader's or the side buttons'
     *  device declares gamepad buttons -- and counting those hid the on-screen
     *  controls on such a phone with nothing connected. They have no axes.
     *  SDL is told the same (SDL_TV_REMOTE_AS_JOYSTICK in
     *  port/android/jsrf_android.c), so the engine does not take one for
     *  player 1's controller either. */
    private static boolean isController(InputDevice d) {
        if (!looksLikePad(d)) return false;
        int[] a = axesOf(d);
        return a[0] >= 2 || a[1] >= 2;
    }

    private static final String[] TOUCH_CAM = { "swipe", "stick", "off" };

    /** The touch camera's settings, out to the pad. */
    private void updateCamera() {
        if (mPad == null) return;
        mPad.setCamera(nativeRstickCamera(),
                Settings.get(this, "touchcam", TouchPadView.CAM_SWIPE),
                Settings.get(this, "lookspeed", TouchLook.DEFAULT_SPEED),
                Settings.get(this, "lookinvx", 0) != 0,
                Settings.get(this, "lookinvy", 0) != 0);
    }

    private boolean touchPref() {
        return Settings.get(this, "touch", 1) != 0;
    }

    /** The on-screen controls while no controller is connected (and the
     *  player has not turned them off). */
    private void updateControls() {
        if (mPad == null) return;
        boolean pad = false;
        StringBuilder said = new StringBuilder();
        for (int id : InputDevice.getDeviceIds()) {
            InputDevice d = InputDevice.getDevice(id);
            if (!looksLikePad(d)) continue;
            boolean c = isController(d);
            int[] a = axesOf(d);
            if (c) pad = true;
            /* Into the log: what each device Android calls a gamepad was
             * taken for. Its name and counts only -- a descriptor can carry
             * a Bluetooth address, and logs end up in public issues. */
            said.append(String.format(java.util.Locale.ROOT, "[PAD] Android: %s: %d axes, %d hat axes -- %s\n",
                    d.getName(), a[0], a[1], c ? "a controller" : "no stick or d-pad, not a controller"));
        }
        boolean want = !pad && touchPref();
        mPad.setControls(want);
        said.append("[PAD] Android: on-screen controls ").append(pad ? "hidden (a controller)" : want ? "shown" : "hidden (the setting)");
        String line = said.toString();
        if (!line.equals(mPadsSaid)) {
            mPadsSaid = line;
            Log.i("JSRF", line);
            for (String l : line.split("\n")) nativeLog(l);
        }
    }

    /* ---- settings ---- */

    private AlertDialog.Builder dialog() {
        return new AlertDialog.Builder(this, android.R.style.Theme_DeviceDefault_Dialog_Alert);
    }

    /** The gear: the Encore menu, the same one the Switch build has. A build
     *  without it falls back to the touch settings. */
    @Override
    public void onSettings() {
        if (!nativeHasMenu()) {
            onTouchSettings();
            return;
        }
        if (mMenu != null) {
            mPad.reset();
            mMenu.open();
            return;
        }
        mPad.setMenu(true);
        nativeMenuOpen(true);
    }

    /** While the phone's menu panel is up, keys and the controller are its:
     *  Back steps back, the d-pad moves, A picks, L1 and R1 change page. */
    @Override
    public boolean dispatchKeyEvent(KeyEvent e) {
        if (mMenu != null && mMenu.isShown() && mMenu.onKey(e)) return true;
        return super.dispatchKeyEvent(e);
    }

    /** The app's own settings: the touch controls and camera, the
     *  resolution and widescreen (until the menu carries all of them). */
    @Override
    public void onTouchSettings() {
        final boolean wide = nativeWidescreen();
        final boolean touch = touchPref();
        final boolean rcam = nativeRstickCamera();
        final int scale = Settings.get(this, "scale", 2);
        final int cam = Math.max(0, Math.min(2, Settings.get(this, "touchcam", TouchPadView.CAM_SWIPE)));
        final int speed = Settings.get(this, "lookspeed", TouchLook.DEFAULT_SPEED);
        final boolean invx = Settings.get(this, "lookinvx", 0) != 0;
        final boolean invy = Settings.get(this, "lookinvy", 0) != 0;
        String[] items = {
            "Widescreen: " + (wide ? "on" : "off"),
            "On-screen controls: " + (touch ? "shown" : "hidden"),
            "Resolution: " + scale + "x",
            "Camera on the right stick: " + (rcam ? "on" : "off"),
            "Touch camera: " + TOUCH_CAM[cam] + (rcam ? "" : " (with the camera on the right stick)"),
            "Look speed: " + speed,
            "Invert look left and right: " + (invx ? "on" : "off"),
            "Invert look up and down: " + (invy ? "on" : "off"),
            "Controls",
        };
        mPad.reset();
        dialog().setTitle("JSRF Encore " + nativeVersion())
            .setItems(items, (d, which) -> {
                switch (which) {
                case 0:
                    nativeSetWidescreen(!wide);
                    break;
                case 1:
                    Settings.set(this, "touch", touch ? 0 : 1);
                    updateControls();
                    break;
                case 2:
                    pickScale(scale);
                    break;
                case 3:
                    nativeSetRstickCamera(!rcam);
                    updateCamera();
                    break;
                case 4:
                    Settings.set(this, "touchcam", (cam + 1) % 3);
                    updateCamera();
                    break;
                case 5:
                    Settings.set(this, "lookspeed", speed % TouchLook.SPEED.length + 1);
                    updateCamera();
                    break;
                case 6:
                    Settings.set(this, "lookinvx", invx ? 0 : 1);
                    updateCamera();
                    break;
                case 7:
                    Settings.set(this, "lookinvy", invy ? 0 : 1);
                    updateCamera();
                    break;
                default:
                    showControls();
                    break;
                }
            })
            .setNegativeButton("Close", null)
            .show();
    }

    private void pickScale(int now) {
        String[] items = new String[4];
        for (int s = 1; s <= 4; s++)
            items[s - 1] = s + "x (" + 640 * s + " x " + 480 * s + ")" + (s == now ? "  ✓" : "");
        dialog().setTitle("Resolution")
            .setItems(items, (d, which) -> {
                Settings.set(this, "scale", which + 1);
                if (which + 1 != now)
                    Toast.makeText(this, "Used the next time the game starts.", Toast.LENGTH_LONG).show();
            })
            .setNegativeButton("Cancel", null)
            .show();
    }

    private void showControls() {
        dialog().setTitle("Controls")
            .setMessage("A controller works as on the console (Xbox, PlayStation, Switch Pro and "
                + "others, over Bluetooth or USB): A jump, R trigger talk and spray, Start, "
                + "Back/Select Back.\n\n"
                + "On screen: put your left thumb anywhere on the left half to steer; A B X Y are "
                + "the pad's, R and L its triggers, the hollow and filled circles White and Black; "
                + "Start and Back are at the top.\n\n"
                + "With the camera on the right stick (the settings), a controller's right stick "
                + "turns the camera around you and it eases back behind you when let go; "
                + "L trigger puts it straight behind at once.\n\n"
                + "On screen, with the camera on the right stick, the right half turns it too "
                + "(Touch camera in the settings): Swipe drags the view round, and a double tap "
                + "puts it straight behind; Stick gives a right stick where your thumb lands; "
                + "Off leaves the right half to the buttons. Look speed and the invert switches "
                + "are in the settings as well.\n\n"
                + "A keyboard: WASD (by position) moves, arrows the camera, Space jump, E spray, "
                + "Enter Start, Esc Back.\n\n"
                + "A new resolution is used the next time the game starts.")
            .setPositiveButton("OK", null)
            .show();
    }
}
