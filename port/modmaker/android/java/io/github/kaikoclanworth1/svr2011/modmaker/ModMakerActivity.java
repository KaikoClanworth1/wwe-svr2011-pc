// SvR2011 Mod Maker on the phone (port/modmaker/android): its own app. SDL's activity with the Mod Maker's library
// (libmodmaker.so, SDL built in). Not in the game's APK; it works on the game's folder in shared storage.
package io.github.kaikoclanworth1.svr2011.modmaker;

import android.content.Intent;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Matrix;
import android.media.ExifInterface;
import android.net.Uri;
import android.os.Build;
import android.os.Environment;
import android.provider.Settings;

import org.libsdl.app.SDLActivity;

public class ModMakerActivity extends SDLActivity {
    @Override
    protected String[] getLibraries() {
        // SDL is built into libmodmaker.so itself (with OpenGL ES); libmspack.so is the LZX reader (LGPL), its own file.
        return new String[] { "c++_shared", "mspack", "modmaker" };
    }

    @Override
    protected String getMainSharedObject() {
        return getApplicationInfo().nativeLibraryDir + "/libmodmaker.so";
    }

    // Called from shell.cpp (PictureToPng): a photo as the phone stores it (JPEG, HEIC, WebP) written as a PNG, turned
    // the way its rotation tag says, so the pages and the converters get a picture every one of them reads.
    public boolean pictureToPng(String in, String out) {
        try {
            // (a phone's photo can have 48 to 200 megapixels: its size is read first, and it is decoded at half, a
            // quarter ... so that the longer side stays at about 4096 - more than any page uses)
            BitmapFactory.Options o = new BitmapFactory.Options();
            o.inJustDecodeBounds = true;
            BitmapFactory.decodeFile(in, o);
            if (o.outWidth <= 0 || o.outHeight <= 0) return false;
            int sample = 1;
            while (Math.max(o.outWidth, o.outHeight) / (sample * 2) >= 4096) sample *= 2;
            o = new BitmapFactory.Options();
            o.inSampleSize = sample;
            Bitmap b = BitmapFactory.decodeFile(in, o);
            if (b == null) return false;
            int turn = 0;
            boolean mirror = false;
            try {
                switch (new ExifInterface(in).getAttributeInt(ExifInterface.TAG_ORIENTATION, ExifInterface.ORIENTATION_NORMAL)) {
                    case ExifInterface.ORIENTATION_ROTATE_90: turn = 90; break;
                    case ExifInterface.ORIENTATION_ROTATE_180: turn = 180; break;
                    case ExifInterface.ORIENTATION_ROTATE_270: turn = 270; break;
                    case ExifInterface.ORIENTATION_FLIP_HORIZONTAL: mirror = true; break;
                    case ExifInterface.ORIENTATION_FLIP_VERTICAL: mirror = true; turn = 180; break;
                    case ExifInterface.ORIENTATION_TRANSPOSE: mirror = true; turn = 90; break;
                    case ExifInterface.ORIENTATION_TRANSVERSE: mirror = true; turn = 270; break;
                    default: break;
                }
            } catch (Exception e) {
                // (no tag to read: as stored)
            }
            if (turn != 0 || mirror) {
                Matrix m = new Matrix();
                if (mirror) m.postScale(-1, 1);
                if (turn != 0) m.postRotate(turn);
                b = Bitmap.createBitmap(b, 0, 0, b.getWidth(), b.getHeight(), m, true);
            }
            java.io.File part = new java.io.File(out + ".part");
            java.io.FileOutputStream f = new java.io.FileOutputStream(part);
            boolean ok = b.compress(Bitmap.CompressFormat.PNG, 100, f);
            f.close();
            return ok && part.renameTo(new java.io.File(out));
        } catch (Throwable e) {  // (also OutOfMemoryError on a very large photo)
            return false;
        }
    }

    // Called from report_android.cpp: a report made by the Mod Maker handed to the game's launcher, which shows it
    // at its own Report a problem and sends it. 1 started, 0 the game is installed but knows no such action (too
    // old), -1 no game on this phone.
    // The intent carries nothing but the action ("there is one"): the game looks in its own folder
    // <game>/Reports/modmaker by its own path. A game that lists no activity for the action is too old.
    public int startGameReport(String gamePackage, String action, String gameActivity) {
        try {
            getPackageManager().getPackageInfo(gamePackage, 0);
        } catch (Exception e) {
            return -1;
        }
        try {
            Intent ask = new Intent(action);
            ask.setPackage(gamePackage);
            if (getPackageManager().queryIntentActivities(ask, 0).isEmpty()) return 0;
            Intent report = new Intent(action);
            report.setClassName(gamePackage, gameActivity);
            report.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
            startActivity(report);
            return 1;
        } catch (Exception e) {
            return 0;
        }
    }

    // Called from shell.cpp (StartGameApp): the game's own app, brought to the front.
    public void startGame() {
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                try {
                    Intent game = getPackageManager().getLaunchIntentForPackage("io.github.kaikoclanworth1.svr2011");
                    if (game != null) startActivity(game);
                } catch (Exception e) {
                    // (not installed, or it refused: the page's own line says to open it from the home screen)
                }
            }
        });
    }

    // Called from shell.cpp (AskStorage): Android's page where the user allows access to all files, as
    // the game's app does for itself.
    public void askStorage() {
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                try {
                    if (Build.VERSION.SDK_INT >= 30 && !Environment.isExternalStorageManager()) {
                        startActivity(new Intent(Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION,
                                Uri.parse("package:" + getPackageName())));
                    } else if (Build.VERSION.SDK_INT < 30) {
                        requestPermissions(new String[] { android.Manifest.permission.WRITE_EXTERNAL_STORAGE }, 1);
                    }
                } catch (Exception e) {
                    startActivity(new Intent(Settings.ACTION_MANAGE_ALL_FILES_ACCESS_PERMISSION));
                }
            }
        });
    }
}
