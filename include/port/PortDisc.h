#ifndef PORT_DISC_H
#define PORT_DISC_H
#include <types.h>

/**
 * @brief Opens the player's disc image
 * @details Without a path it takes game.iso next to the program. Without a suitable
 * image it shows a message and ends the program. main calls it first.
 */
void PortDiscOpen(const char* pPath);

/**
 * @brief Gets data that is a part of the program on the Wii, not a file
 *
 * @param address Address of the data on the Wii
 * @param size Size of the data. If it is not all there, the program ends
 */
const void* PortDiscGetProgramData(u32 address, u32 size);

#endif
