#ifndef PORT_MII_H
#define PORT_MII_H

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Puts the Miis of the folder "miis" into the Mii database
 *
 * The folder is next to the program. It can hold files with one Mii of a Wii
 * (74 bytes, or 76 with a checksum) and the database of a Wii (RFL_DB.dat).
 *
 * The game saves the records of a Mii by its place in the database and deletes
 * them if the Mii is not there any more. So a Mii keeps its place for as long as
 * its file is in the folder. Without the folder the database stays as it is.
 *
 * Works only the first time. Call it before the face library loads the database.
 */
void PortMiiUpdateDatabase(void);

/**
 * @brief Turns the Miis from the memory of a Wii Remote into the order of the PC
 * @param pData Both copies (RFLiCtrlBuf). One with a wrong checksum becomes empty,
 * and the library then takes the other one
 */
void PortMiiTurnRemote(void* pData);

#ifdef __cplusplus
}
#endif

#endif
