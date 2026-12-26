#ifndef PORT_AURORA_H
#define PORT_AURORA_H

/**
 * @brief The functions that the port adds to aurora.dll
 * @details src/port_aurora/PortAurora.cpp has them. tools/aurora_build.py puts
 * them into the DLL. They use the plain types of C, so that this header fits
 * the types of the game as well as those of Aurora.
 */

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    PORT_AURORA_OK,
    PORT_AURORA_CLOSE,      // The user wants to close the window
    PORT_AURORA_CLOSE_NOW,  // The same, and there is no frame to go on with
} PortAuroraResult;

/**
 * @brief Opens the window and the first frame
 * @param hidden Draw without a window, for tests
 */
void PortAuroraStart(int hidden);

/**
 * @brief Settings for each frame. GXInit has to run before it.
 */
void PortAuroraSetup(void);

/**
 * @brief Ends the program's use of the window. Only for the thread that opened it
 */
void PortAuroraStop(void);

/**
 * @brief Shows the last copy of the picture and opens the next frame
 * @details Waits as long as the window is minimized.
 */
PortAuroraResult PortAuroraPresent(void);

/**
 * @brief Handles what happened to the window
 */
PortAuroraResult PortAuroraUpdate(void);

/**
 * @brief Makes the picture in work black
 */
void PortAuroraClearBlack(void);

/**
 * @brief Draws into a new buffer from here on, instead of the picture
 * @details These two are functions of Aurora itself. GXCopyTex copies from the
 * buffer too. Its frame buffer ends with the picture. The one of the Wii has 528
 * lines, and the game draws small things into the lines below the picture.
 */
void GXCreateFrameBuffer(unsigned int width, unsigned int height);

/**
 * @brief Goes back to the picture, with its old viewport and scissor box
 */
void GXRestoreFrameBuffer(void);

/**
 * @brief Makes GXCopyTex copy at the size of the Wii, also in a larger window
 * @details For a blur. It takes samples a few dots apart. In a larger copy the
 * samples no longer touch, and the picture looks doubled.
 */
void PortAuroraCopySmall(int on);

/**
 * @brief Writes bytes to the graphics pipe, or to the display list that the
 * game records at the moment
 */
void PortAuroraWrite(const void* data, unsigned int size);

/**
 * @brief Lets Aurora start with everything that is in the pipe
 */
void PortAuroraPublish(void);

/**
 * @brief Takes the place of a Wii Remote, for tests
 * @details Keyboard, mouse and gamepad have no effect on it after that.
 *
 * @param channel Wii Remote, 0 to 3
 * @param buttons WPAD_BUTTON_...
 * @param x Pointer, from -1 (left) to 1. Anything else is outside of the screen
 * @param y Pointer, from -1 (top) to 1
 * @param acc What the sensor feels, in G
 * @param nunchuk The same for the Nunchuk, or NULL if there is none
 */
void PortAuroraSetRemote(int channel, unsigned int buttons, float x, float y,
                         const float acc[3], const float nunchuk[3]);

/**
 * @brief Looks for real Wii Remotes from now on, on threads of its own
 * @details The first one takes the place of mouse and keyboard until it is gone.
 *
 * @param barBelow Whether the sensor bar is below the screen
 */
void PortAuroraOpenRemotes(int barBelow);

/**
 * @brief Switches the rumble of a real Wii Remote
 *
 * @return 0 if this player has no real remote
 */
int PortAuroraSetMotor(int player, int on);

/**
 * @brief Pairs a Wii Remote with Windows, with the code that it wants
 * @details First removes remotes that Windows knows without a code.
 *
 * @return 0 if none was paired
 */
int PortAuroraPairRemote(int seconds);

/**
 * @brief Shows the window that pairs Wii Remotes
 * @details It takes its pictures and letters from the disc, so the disc has to be
 * open. The remotes stay connected for the game, and turn off if the player closes
 * the window.
 *
 * @return 0 if the player closed the window, not 0 to start the game
 */
int PortAuroraRemoteWindow(int hidden, int barBelow);

/**
 * @brief Prints what real Wii Remotes send, without the game
 *
 * @return 0 if no remote answered
 */
int PortAuroraTestRemote(int seconds, int barBelow);

/**
 * @brief Lets the clock of the game run faster, for tests
 * @details The Wii Remotes get as many samples per second of the game as before.
 *
 * @param speed 1 is normal, 16 the most
 */
void PortAuroraSetSpeed(int speed);

#ifdef __cplusplus
}
#endif

#endif
