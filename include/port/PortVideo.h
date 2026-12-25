#ifndef PORT_VIDEO_H
#define PORT_VIDEO_H
#include <types.h>

/**
 * @brief The window and the screen timing, see src/port/PortVideo.cpp
 */

// Draw without a window. A test sets it before the first call of GX or VI
extern BOOL gPortVideoHidden;

/**
 * @brief Opens the window once. GXInit and VIInit call it
 */
void PortVideoStart(void);

/**
 * @brief Closes the window, if this thread opened it
 */
void PortVideoStop(void);

/**
 * @brief Shows the picture that GXCopyDisp has just copied
 */
void PortVideoPresent(void);

/**
 * @brief Tests whether the game has made the screen black
 */
BOOL PortVideoIsBlack(void);

/**
 * @brief Does what the power button of the Wii does. Without a function of the
 * game for it, the program ends
 */
void PortSystemPowerButton(void);

#endif
