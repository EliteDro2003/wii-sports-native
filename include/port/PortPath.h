#ifndef PORT_PATH_H
#define PORT_PATH_H

/**
 * @brief Files of the port, next to the program
 */

// With the zero at the end
#define PORT_PATH_MAX 1024

/**
 * @brief Makes the full path of a file next to the program
 * @return Whether the path fits
 */
bool PortPathNextToProgram(wchar_t (&rOut)[PORT_PATH_MAX],
                           const wchar_t* pName);

/**
 * @brief Reads a whole file next to the program
 * @details Its memory stays until the program ends.
 *
 * @return NULL if there is no such file
 */
const void* PortPathReadFile(const wchar_t* pName, unsigned int& rSize);

#endif
