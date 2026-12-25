#ifndef PORT_ADDRESS_H
#define PORT_ADDRESS_H
#include <types.h>

/**
 * @brief Numbers with 32 bits that stand for places in memory
 * @details Some formats of the Wii have 32 bits for a physical address: display
 * lists, the sound addresses of the DSP and the name tables of effects. A
 * pointer of the PC does not fit there, so they hold one of these numbers.
 *
 * The platform code has to register the memory that game data can be in (the
 * arenas of the game, and data that is part of the program) before the game
 * starts. After that the functions can be called from any thread.
 */

/**
 * @brief Gives a block of memory its addresses
 * @details An address has the same offset from a multiple of 32 as the pointer.
 * All addresses are below 0x80000000, because the DSP counts in half bytes.
 */
void PortAddressRegister(const void* pBase, size_t size);

/**
 * @brief Gives the data of the program its addresses
 * @details Some buffers of the game are variables, not blocks of a heap.
 */
void PortAddressRegisterProgram();

/**
 * @brief Gets the address of a pointer, or 0 for NULL
 * @details Stops the program if the pointer is not in registered memory.
 */
u32 PortAddressFromPointer(const void* pPtr);

/**
 * @brief Gets the pointer of an address, or NULL for 0
 * @details Stops the program if no memory has the address.
 */
void* PortPointerFromAddress(u32 address);

#endif
