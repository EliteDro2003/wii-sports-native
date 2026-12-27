#include <Pack/RPSports/RPSportsCommon/RPSportsStrapArchive.h>

/*
 * The strap warning screen of RPSysBootScene: an archive that holds strap.arc,
 * compressed as Yaz0, in a section of its own. RPSportsPackBootScene.cpp is the
 * only user. The archive is a part of the program, not a file on the disc.
 *
 * The bytes are not in this repository. They come from the disc image of the
 * player.
 *
 * The names of the file and of the array are guesses. The section name is from
 * the original.
 */

#include <port/PortDisc.h>
#include <port/PortPath.h>

#include <cstring>

const u8* RPSportsGetStrapArchive() {
    // PORT: An archive of the player with larger pictures, from strap_pictures.py
    static unsigned int size;
    static const void* const pOwn =
        PortPathReadFile(L"pictures\\strap.szs", size);
    if (pOwn != NULL && size > 16 && std::memcmp(pOwn, "Yaz0", 4) == 0) {
        return static_cast<const u8*>(pOwn);
    }
    return static_cast<const u8*>(PortDiscGetProgramData(0x80355280, 0x20500));
}
