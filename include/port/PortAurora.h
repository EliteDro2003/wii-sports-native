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

typedef enum {
    PORT_AURORA_NORMAL,
    PORT_AURORA_BORDERLESS,
    PORT_AURORA_FULLSCREEN,
} PortAuroraWindowType;

/**
 * @brief Sets the window and the picture. Before PortAuroraStart
 *
 * @param type One of PortAuroraWindowType
 * @param width Size of the window. In full screen and without a window, that of
 * the picture, or 0 for the one of the screen
 * @param height The same
 * @param aspect Width of the picture through its height. Black bars fill the rest
 * of the window. 0 fills the window with the picture
 * @param smooth Whether to smooth edges, with 4 samples for each dot
 */
void PortAuroraSetWindow(int type, int width, int height, float aspect,
                         int smooth);

/**
 * @brief Sets the screen for the window by its place on the desktop
 * @details The main screen is at 0, 0. Before PortAuroraStart
 */
void PortAuroraSetScreen(int x, int y);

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
 * @brief Switches the speaker of a real Wii Remote on, or off with a volume below 0
 * @details On again sets it back, so the first data after it must not depend on older data.
 *
 * @param volume Up to 127
 * @return 0 if this player has no real remote, or its speaker does not work
 */
int PortAuroraSetSpeaker(int player, int volume);

/**
 * @brief Silences the speaker of a real Wii Remote, or lets it sound again
 * @details It stays switched on, so this is quick, and the next sound needs no new start.
 *
 * @param on Whether it is silent
 */
void PortAuroraMuteSpeaker(int player, int on);

/**
 * @brief Plays notes on a real remote with several speeds, and prints how the sending went
 * @return 0 if there is no remote
 */
int PortAuroraTestSpeaker(void);

/**
 * @return Whether the speaker is on
 */
int PortAuroraHasSpeaker(int player);

/**
 * @brief Plays 40 samples, for 1/150 of a second. The remote gets PORT_AURORA_SPEAKER_SIZE bytes
 * @param samples The samples before the game turns them into ADPCM, which would add noise. NULL
 * only asks whether there is a place
 * @return 0 if there is no place for them yet
 */
#define PORT_AURORA_SPEAKER_SIZE 20
int PortAuroraPlaySpeaker(int player, const short* samples);

/**
 * @brief Reads the Miis in the memory of a real Wii Remote
 * @details Takes about a second. The first call starts it, and later calls ask for
 * the result. The remote is not changed.
 *
 * @param data Gets both copies in the order of the Wii, PORT_AURORA_MII_SIZE bytes
 * @return 1 if they are there, 0 if they are on their way, -1 if it failed
 */
#define PORT_AURORA_MII_SIZE 0x5E0
int PortAuroraReadMiis(int player, void* data);

/**
 * @brief Pairs Wii Remotes and stays connected with them, without the game, until the
 * program with the number "parent" ends
 * @details For wii-sports-config.exe. Prints a word for each step. Its events let this
 * write the Miis of a remote into a file, or hand the remotes to the game.
 *
 * @return 0 if there is no such program
 */
int PortAuroraWaitRemotes(const char* path, unsigned long parent);

/**
 * @brief Pairs Wii Remotes for another program of ours, which reads the steps
 * @details Must not be ended from outside: if a program ends while it sends the code, the
 * Bluetooth driver of Windows crashes the PC. Ends when the other one says so or is gone.
 */
void PortAuroraPairHelper(void);

/**
 * @brief Pairs a Wii Remote with Windows, with the code that it wants
 * @details First removes remotes that Windows knows without a code.
 *
 * @return 0 if none was paired
 */
int PortAuroraPairRemote(int seconds);

/**
 * @brief Shows the pages before the game: the window that pairs Wii Remotes, the
 * credits for 5 seconds, and the notices until the player presses A
 * @details The first page takes its pictures and letters from the disc, so the disc has to
 * be open. The credits come from the folder "credits" next to the program. Without it, the
 * notices follow at once. The remotes stay connected for the game, and turn off if the
 * player closes the window.
 *
 * @param pair 0 to show only the notices
 * @return 0 if the player closed the window, not 0 to start the game
 */
int PortAuroraRemoteWindow(int hidden, int barBelow, int pair);

/**
 * @brief Prints what real Wii Remotes send, without the game
 *
 * @return 0 if no remote answered
 */
int PortAuroraTestRemote(int seconds, int barBelow);

/**
 * @brief Says which part of the game is drawn from now on
 * @details Aurora keeps this for each shader in its cache.
 *
 * @param group One bit
 */
void PortAuroraShadersUsedBy(unsigned int group);

/**
 * @brief Makes the shaders of some parts of the game before all others
 *
 * @param groups Bits
 */
void PortAuroraShadersFirst(unsigned int groups);

/**
 * @brief Prints each picture that took long, and how many shaders are left
 */
void PortAuroraShowShaders(void);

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
