#ifndef PORT_SIDE_DATA_H
#define PORT_SIDE_DATA_H
#include <types.h>

/**
 * @brief Memory that belongs to a place in game data
 * @details Some game files have room for objects that the game creates after
 * loading. Objects that are larger on the PC do not fit there. They are kept
 * here, and the address of the place in the file finds them.
 *
 * The memory comes from the C library and not from a heap of the game. The game
 * replaces operator new, and its heaps end with the scene.
 *
 * All functions can be called from any thread.
 */

/**
 * @brief Gets the memory of a place, or creates it filled with zeros
 * @details The memory stays at the same address until it is freed. Every call
 * for a place needs the same size. Stops the program if there is no memory.
 */
void* PortSideDataGet(const void* pPlace, size_t size);

/**
 * @brief Frees the memory of all places in a block of game data
 */
void PortSideDataFree(const void* pBase, size_t size);

#endif
