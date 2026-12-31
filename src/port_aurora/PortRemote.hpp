#ifndef PORT_REMOTE_HPP
#define PORT_REMOTE_HPP

/**
 * Real Wii Remotes, over the Bluetooth of the PC. Part of aurora.dll, like
 * PortAurora.cpp. Aurora itself only makes a Wii Remote out of a mouse, a keyboard
 * or a gamepad.
 */

/**
 * @brief Gives connected remotes to Aurora, and takes lost ones away
 * @details Call it on the thread that updates Aurora.
 */
void PortRemoteUpdate();

// What the pages before the game need to know of a remote
struct PortRemoteState {
    bool connected;
    unsigned int buttons; // Of WPAD
    int battery;          // Up to 200
    bool pointer;         // Whether it sees the sensor bar
    float x;              // On the screen, from -1 to 1
    float y;
};

/**
 * @brief Gives connected remotes to the players, without Aurora running
 */
void PortRemoteAssign();

/**
 * @brief Reads one remote. Call it often, the pointer counts on it
 */
PortRemoteState PortRemoteGet(int player);

/**
 * @brief Stops rumble and closes all remotes
 */
void PortRemoteStop();

/**
 * @brief Stops, and turns the remotes off. For the end of the program
 * @details Does nothing if this program never looked for remotes.
 */
void PortRemoteEnd();

#endif
