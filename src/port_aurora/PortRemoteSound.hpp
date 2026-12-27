#ifndef PORT_REMOTE_SOUND_HPP
#define PORT_REMOTE_SOUND_HPP

#include <cstdint>
#include <vector>

/**
 * Short sounds from a sound archive (BRSAR) of the player's disc, for the window before the
 * game. The engine of the game does not run yet at that time.
 *
 * Such a sound is not a recording. It is a list of notes, and each note plays a sample of an
 * instrument. This knows only the commands that the menu sounds need. The rules for volume,
 * pitch, envelope and filter are those of src/nw4r/snd.
 */
struct PortRemoteSound {
    static constexpr int RATE = 32000; // Of the Wii
    std::vector<float> samples;        // One channel. Empty if the sound could not be read
};

/**
 * @brief Plays one sound of the archive into memory
 *
 * @param rArchive The whole file
 * @param pName Name of the sound in the archive
 */
PortRemoteSound PortRemoteSoundMake(const std::vector<uint8_t>& rArchive, const char* pName);

#endif
