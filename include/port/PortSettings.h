#ifndef PORT_SETTINGS_H
#define PORT_SETTINGS_H
#include <port/PortPath.h>

/**
 * The settings of the player, in "settings.ini" next to the program. The program
 * wii-sports-config.exe changes them, and the game reads them when it starts.
 */

// Kind of the window. Borderless is a window without a frame, on the chosen screen
enum PortWindowType {
    PORT_WINDOW_NORMAL,
    PORT_WINDOW_BORDERLESS,
    PORT_WINDOW_FULLSCREEN,

    PORT_WINDOW_MAX
};

// Shape of the picture. The game itself knows only 16:9 and 4:3
enum PortAspect {
    PORT_ASPECT_WIDE,    // 16:9, with black bars if the window has another shape
    PORT_ASPECT_STD,     // 4:3, the same
    PORT_ASPECT_STRETCH, // 16:9, pulled to the shape of the window

    PORT_ASPECT_MAX
};

// What is in the file. window is a PortWindowType, and aspect a PortAspect
struct PortSettings {
    bool found; // whether there is a file
    int window;
    int aspect;
    // Place of the screen on the desktop. The main one is at 0, 0, and the game takes
    // that one too if no screen is at this place
    int screenX;
    int screenY;
    // Size of the window. In full screen the size of the picture, which the screen
    // then shows larger or smaller. 0 there is the size of the screen
    int width;
    int height;
    bool smooth; // anti-aliasing, with 4 samples for each dot
    bool terminal; // a window for the messages of the game
};

// Limits for width and height. Other values count as wrong
const int PORT_SIZE_MIN_X = 640;
const int PORT_SIZE_MIN_Y = 480;
const int PORT_SIZE_MAX = 7680;

/**
 * @brief Reads the settings. Everything that is missing or wrong gets its default
 */
void PortSettingsLoad(PortSettings& rSettings);

/**
 * @brief Writes all settings
 * @returns false if the file cannot be written
 */
bool PortSettingsSave(const PortSettings& rSettings);

/**
 * @brief The part of the chosen screen that has no taskbar, for the other windows
 * @details In the coordinates that the thread uses now. Takes the main screen if the
 * chosen one is gone
 */
void PortSettingsGetRoom(const PortSettings& rSettings, long (&rRoom)[4]);

/**
 * @brief The disc image that the player chose in wii-sports-config.exe
 * @returns whether there is one. An empty path removes it
 */
bool PortSettingsGetDisc(wchar_t (&rPath)[PORT_PATH_MAX]);
bool PortSettingsSetDisc(const wchar_t* pPath);

/**
 * @brief Looks for game.iso next to the program. If it is not there, a disc image of
 * this game with another name gets that name
 * @details The size alone is not enough, because most games of the Wii have the same.
 * So this looks at the start of the file too. If the file cannot get the name, its path
 * goes into the settings
 * @returns Whether there is one, as game.iso or in the settings
 */
bool PortSettingsFindDisc();

/**
 * @brief Opens wii-sports-config.exe and waits for it, at the first start
 * @param hasDisc Whether the game knows its disc image already
 * @returns Whether to start the game. Also if the program is not there
 */
bool PortSettingsShow(bool hasDisc);

/**
 * @brief Opens a terminal of its own for the messages of the game, or closes the one
 * that Windows opened only for the game
 * @details wii-sports-config.exe --hold keeps it open after an error. Messages that go
 * into a file still go there.
 */
void PortSettingsTerminal(bool on);

// Result of wii-sports-config.exe --first after a click on "Launch"
const int PORT_SETTINGS_LAUNCH = 10;

#endif
