#ifndef PORT_OPTIONS_H
#define PORT_OPTIONS_H
#include <types.h>

/**
 * @brief Reads the parameters of the program, see src/port/PortOptions.cpp
 * @details These are for tests:
 * --hidden            runs the game without a window
 * --pictures SECONDS  saves the picture on the screen again and again
 * --play FILE         takes the place of the first Wii Remote. Each line of the
 *                     file has a time in seconds, the buttons from then on, and
 *                     the position of the pointer from -1 to 1. "35.5 AB 0 0.2"
 *                     holds A and B. The letters are AB12PMHUDLR (P, M, H: plus,
 *                     minus, home), and a dot means no button.
 *
 * @return Path of the disc image, or NULL if there is none
 */
const char* PortOptionsRead(int argc, char** argv);

/**
 * @brief Does what the options ask for, before a picture goes to the screen
 */
void PortOptionsUpdate(void);

#endif
