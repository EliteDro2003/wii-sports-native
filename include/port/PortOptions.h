#ifndef PORT_OPTIONS_H
#define PORT_OPTIONS_H
#include <types.h>

/**
 * @brief Reads the parameters of the program, see src/port/PortOptions.cpp
 * @details Without a settings.ini, the game first opens wii-sports-config.exe, see
 * PortSettingsShow. Not with --hidden, --play or --speed.
 *
 * A parameter without "--" is the path of the disc image. The others are mostly for
 * tests:
 * --hidden            runs the game without a window and without sound
 * --pictures SECONDS  saves the picture on the screen again and again
 * --play FILE         takes the place of the first Wii Remote. Each line of the
 *                     file has a time in seconds, the buttons from then on, and
 *                     the position of the pointer from -1 to 1. "35.5 AB 0 0.2"
 *                     holds A and B. The letters are AB12PMHUDLR (P, M, H: plus,
 *                     minus, home), and a dot means no button.
 *                     Three more numbers move the remote. They are what its
 *                     sensor feels, in G: X to the left and right, Y up and
 *                     down, Z toward the end with the plug (-) or the tip (+).
 *                     Without them the remote lies flat, "0 -1 0". The values
 *                     change evenly from one line to the next.
 *                     Three more after those plug in a Nunchuk and move it the
 *                     same way. Its buttons are C and Z.
 *                     tools/bowling_steps.py writes such a file with a swing.
 * --play-remotes N    lets N Wii Remotes do these steps, up to 4, for a game with
 *                     a remote for each player
 * --speed N           lets the clock of the game run N times faster, up to 16.
 *                     The times above are those of this clock. If the PC is
 *                     too slow for it, the game misses frames. There is no
 *                     sound above 1.
 * --scale N           draws the picture N times as large as the Wii in both
 *                     directions. Without it, a window has the size of the
 *                     window, and a hidden game that of the Wii
 * --debug-menu        shows the debug menu of the developers when Bowling starts,
 *                     or one of its training games. The game never opens it
 *                     itself. The D-pad chooses a line and changes it, A starts a
 *                     game
 * --remotes           shows a window that pairs Wii Remotes, before the game
 * --notices           shows the notices before the game also in a test, which has nobody
 *                     to press A. Without a test they are always there
 * --pair-remote       pairs a Wii Remote with Windows while 1 and 2 are held,
 *                     or for good after its red button. Then starts the game,
 *                     or without a disc image the same as --test-remote
 * --test-remote       prints what a real Wii Remote sends, for a minute, and does
 *                     not start the game
 * --test-speaker      plays notes on the speaker of a real Wii Remote with several
 *                     speeds, prints how the sending went, and does not start the
 *                     game
 * --shaders           prints each picture that took long, and how many shaders are
 *                     left to make
 * --pair-helper       pairs for another program of ours. Nobody should use it by hand
 * --wait-remotes FILE PROGRAM  pairs Wii Remotes and can copy their Miis into a
 *                     file, until the program with this number ends. It does not
 *                     start the game. wii-sports-config.exe uses it
 * --remote-miis FILE  takes such a file as the Miis of all remotes, for tests
 * --no-remote         does not look for real Wii Remotes
 * --bar-below         the sensor bar is below the screen, not above it
 * --sound FILE        writes the sound to a WAV file, also with the two options
 *                     that turn the sound off
 *
 * @return Path of the disc image, or NULL if there is none
 */
const char* PortOptionsRead(int argc, char** argv);

//! Whether Bowling starts with its debug menu, from --debug-menu
extern bool gPortDebugMenu;

//! Whether the picture is 4:3, from settings.ini
extern bool gPortStandardAspect;

/**
 * @brief Does what the options ask for, before a picture goes to the screen
 */
void PortOptionsUpdate(void);

/**
 * @brief Does what the options ask for before the game starts. Needs the disc
 * @details If the player closes the window for the remotes or the notices, the program ends.
 */
void PortOptionsBeforeGame();

#endif
