#ifndef PORT_INTERRUPT_H
#define PORT_INTERRUPT_H
#include <types.h>

/**
 * @brief Work that arrives from outside of the game, like an interrupt
 * @details Only one thread of the game runs at a time, see
 * src/port/PortThread.cpp. Threads of other libraries must not call functions
 * of the game or of the OS. They hand the work over here, for example when the
 * disc or the screen is done.
 */

typedef void (*PortInterruptFunc)(void* pArg);

/**
 * @brief Runs a function between two OS calls of the game
 * @details The function runs with interrupts disabled and cannot wait. It can
 * wake threads and send messages. Calls run in the order in which they arrive.
 *
 * Can be called from any thread.
 */
void PortInterruptPost(PortInterruptFunc pFunc, void* pArg);

/**
 * @brief Runs a function that waits for something outside of the game, such as the
 * graphics card
 * @details Interrupts and more important threads of the game go on in the meantime,
 * above all the sound. The function runs on the calling thread. It must not call
 * the game or the OS.
 *
 * If interrupts are disabled, nothing else runs until the function returns.
 */
void PortInterruptWait(PortInterruptFunc pFunc, void* pArg);

/**
 * @brief How many times faster than the PC the clock of the game runs, for tests
 * @details Without this number, a wait for an alarm would take too long.
 */
extern int gPortSpeed;

#endif
