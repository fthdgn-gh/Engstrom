package com.fthdgn.engstrom;

import org.libsdl.app.SDLActivity;

/**
 * Engstrom's activity: SDL's, with SDL linked into the game's own library
 * (libmain.so, the "engstrom" CMake target), so that is the only one loaded.
 */
public class EngstromActivity extends SDLActivity {
    @Override
    protected String[] getLibraries() {
        return new String[] {"main"};
    }
}
