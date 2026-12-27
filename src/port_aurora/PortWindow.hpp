#ifndef PORT_WINDOW_HPP
#define PORT_WINDOW_HPP

struct SDL_Window;

/**
 * @brief Opens the only window of the program, hidden, at its place from the settings
 * @details The pairing, the credits and the notices draw in it first. PortAuroraStart then
 * gives it to Aurora. Gives the same window if it is there already.
 *
 * @return nullptr if there is no screen
 */
SDL_Window* PortWindowOpen();

/**
 * @brief Closes it, if the game does not start or needs none. Not after PortAuroraStart
 */
void PortWindowClose();

#endif
