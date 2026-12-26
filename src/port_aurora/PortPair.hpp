#ifndef PORT_PAIR_HPP
#define PORT_PAIR_HPP

#include <functional>

enum class PortPairStep {
    NoBluetooth,
    Search,
    Found,  // Sends the code now
    Again,  // The first code was wrong, or the remote was let go
    Once,   // Paired, until the remote turns off
    Forever // Paired, and the remote remembers the PC
};

/**
 * @brief Pairs Wii Remotes with Windows, until isDone says so
 *
 * @param report Gets every step, and the error of Windows if there was one
 */
void PortPairRemotes(const std::function<bool()>& isDone,
                     const std::function<void(PortPairStep step, unsigned long error)>& report);

/**
 * @brief Ends the Bluetooth connection of all Wii Remotes, which turns them off
 * @details Windows still knows them afterwards. Works on every thread.
 */
void PortPairDisconnect();

/**
 * @brief Does that also on Ctrl+C, and when the player closes the terminal
 */
void PortPairDisconnectAtEnd();

#endif
