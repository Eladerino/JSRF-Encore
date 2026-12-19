package io.github.eladerino.jsrfencore;

import android.app.AlertDialog;
import android.content.ActivityNotFoundException;
import android.content.ClipData;
import android.content.Intent;
import android.content.pm.ActivityInfo;
import android.database.Cursor;
import android.hardware.input.InputManager;
import android.net.Uri;
import android.os.Bundle;
import android.provider.OpenableColumns;
import android.util.Log;
import android.view.InputDevice;
import android.view.MotionEvent;
import android.view.ViewGroup;
import android.widget.RelativeLayout;
import android.widget.Toast;

import java.io.File;
import java.io.InputStream;
import java.util.ArrayList;
import java.util.List;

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
    /* The menu's TOUCH page: whether its MOVE AND RESIZE CONTROLS was tapped
     * (taken once). */
    static native boolean nativeTouchEditTake();
    /* The menu's MUSIC page: whether ADD CUSTOM TRACKS was tapped (taken
     * once), and the folder the engine reads custom tracks from. */
    static native boolean nativeTracksImportTake();
    static native String nativeCustomTracksDir();

    private static final int PICK_TRACKS = 0x4A53;

    private TouchPadView mPad;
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

    /** The menu has closed: the TOUCH page's settings again, and its layout
     *  editor if MOVE AND RESIZE CONTROLS closed it, or the file picker if
     *  the MUSIC page's ADD CUSTOM TRACKS did. */
    @Override
    public void onMenuClosed() {
        if (mPad == null) return;
        mPad.loadSettings();
        updateControls();
        updateCamera();
        boolean edit = nativeTouchEditTake();
        boolean tracks = nativeTracksImportTake();
        if (edit) mPad.startEditing();
        else if (tracks) pickTracks();
    }

    /* ---- custom tracks (the menu's ADD CUSTOM TRACKS) ---- */

    /** Where the engine reads custom tracks (port/recomp_manual.c): the
     *  app's folder's custom_tracks unless options.txt names another. A
     *  phone's file manager cannot reach it (Android/data), hence the
     *  picker. */
    private File tracksDir() {
        String d = nativeCustomTracksDir();
        if (d != null && d.startsWith("/")) return new File(d);
        return new File(getExternalFilesDir(null), "custom_tracks");
    }

    /** The phone's file picker, several at once. ADX has no file type of
     *  its own to ask for, so every file is offered, and only what reads as
     *  ADX is kept (CustomTracks). */
    private void pickTracks() {
        Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        i.addCategory(Intent.CATEGORY_OPENABLE);
        i.setType("*/*");
        i.putExtra(Intent.EXTRA_ALLOW_MULTIPLE, true);
        mPad.reset();
        try {
            startActivityForResult(i, PICK_TRACKS);
        } catch (ActivityNotFoundException e) {
            dialog().setTitle("Custom tracks")
                .setMessage("This device has no file picker. A computer connected by USB can put .adx files in "
                    + tracksDir().getAbsolutePath() + ".")
                .setPositiveButton("OK", null)
                .show();
        }
    }

    @Override
    protected void onActivityResult(int request, int result, Intent data) {
        super.onActivityResult(request, result, data);
        if (request != PICK_TRACKS || result != RESULT_OK || data == null) return;
        final List<Uri> picked = new ArrayList<>();
        ClipData clip = data.getClipData();
        if (clip != null)
            for (int k = 0; k < clip.getItemCount(); k++) picked.add(clip.getItemAt(k).getUri());
        else if (data.getData() != null)
            picked.add(data.getData());
        if (picked.isEmpty()) return;
        final File dir = tracksDir();
        Toast.makeText(this, picked.size() == 1 ? "Adding the track..." : "Adding " + picked.size() + " tracks...",
                Toast.LENGTH_SHORT).show();
        /* Off the main thread: a file from a cloud drive is downloaded as
         * it is read. */
        new Thread(() -> {
            int added = 0;
            StringBuilder left = new StringBuilder();
            for (Uri u : picked) {
                String name = displayName(u);
                CustomTracks.Result r;
                try (InputStream in = getContentResolver().openInputStream(u)) {
                    r = in == null ? new CustomTracks.Result(null, "it could not be opened")
                                   : CustomTracks.copy(in, name, dir);
                } catch (Exception e) {
                    r = new CustomTracks.Result(null, "it could not be copied ("
                            + (e.getMessage() != null ? e.getMessage() : e.getClass().getSimpleName()) + ")");
                }
                if (r.saved != null) added++;
                else left.append("\n").append(name).append(": ").append(r.why);
            }
            final int n = added;
            final String why = left.toString();
            /* Counts only: logs end up in public issues, and a file's name
             * is the player's own. */
            nativeLog("[CUSTOM] app: " + n + " of " + picked.size() + " picked file(s) added to the custom_tracks folder");
            runOnUiThread(() -> tracksAdded(n, why));
        }, "JSRF custom tracks").start();
    }

    /** What the picker's files came to, said once the copy is done. */
    private void tracksAdded(int added, String left) {
        if (isFinishing() || isDestroyed()) return;
        String done = added == 0 ? "No track was added."
            : added == 1 ? "1 track added: it is on the menu's MUSIC page, under CUSTOM TRACKS."
            : added + " tracks added: they are on the menu's MUSIC page, under CUSTOM TRACKS.";
        if (left.isEmpty()) {
            Toast.makeText(this, done, Toast.LENGTH_LONG).show();
            return;
        }
        dialog().setTitle("Custom tracks")
            .setMessage(done + "\n\nLeft out:" + left
                + "\n\nOnly real CRI ADX files play: convert your audio first (VGAudio encodes ADX and "
                + "writes loop points).")
            .setPositiveButton("OK", null)
            .show();
    }

    /** A picked file's own name, as the picker shows it. */
    private String displayName(Uri u) {
        String name = u.getLastPathSegment();
        try (Cursor c = getContentResolver().query(u, new String[] { OpenableColumns.DISPLAY_NAME }, null, null, null)) {
            if (c != null && c.moveToFirst() && !c.isNull(0)) name = c.getString(0);
        } catch (Exception e) {
            /* keep what the address says */
        }
        return name == null ? "track" : name;
    }

    /** The gear: the Encore menu, the same one the Switch build has (its
     *  TOUCH page holds the on-screen controls' settings and the layout
     *  editor). A build without it falls back to the app's own dialog. */
    @Override
    public void onSettings() {
        if (!nativeHasMenu()) {
            onTouchSettings();
            return;
        }
        mPad.setMenu(true);
        nativeMenuOpen(true);
    }

    /** The app's own settings dialog, for a build without the Encore menu
     *  only: the menu's DISPLAY, CONTROLLER and TOUCH pages carry all of it. */
    private void onTouchSettings() {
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
                + "the pad's, R and L its triggers, and BLACK and WHITE the Xbox's Black and White "
                + "buttons; Start and Back are at the top, and the layout editor (the menu's TOUCH "
                + "page) moves any of them.\n\n"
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
