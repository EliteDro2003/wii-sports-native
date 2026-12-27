#ifndef PORT_WINDOW_HPP
#define PORT_WINDOW_HPP

// The window of the game from the settings, for the window before it. See PortAuroraSetWindow
struct PortWindowPlace {
    int type; // One of PortAuroraWindowType
    int width;
    int height;
    int screenX; // Place of the screen on the desktop
    int screenY;
};

PortWindowPlace PortWindowGetPlace();

#endif
