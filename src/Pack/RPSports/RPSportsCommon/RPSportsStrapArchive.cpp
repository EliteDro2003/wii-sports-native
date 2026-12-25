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

const u8* RPSportsGetStrapArchive() {
    return static_cast<const u8*>(PortDiscGetProgramData(0x80355280, 0x20500));
}
