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

/**
 * @brief Stops rumble and closes all remotes
 */
void PortRemoteStop();

#endif
