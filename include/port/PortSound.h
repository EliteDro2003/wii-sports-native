#ifndef PORT_SOUND_H
#define PORT_SOUND_H
#include <types.h>

#include <revolution/AX.h>

/**
 * @brief The parts of the sound library, see src/port/PortSound.cpp
 * @details One frame is 96 samples at 32 kHz, or 3 ms. All sound on the way to
 * the PC has two channels with 16 bits.
 */

//! Buses for effects: A, B and C
#define PORT_SOUND_AUX_MAX 3

typedef struct PortSoundAux {
    AXAuxCallback pCallback; //!< The effect, or NULL if the bus is off
    void* pContext;
    u16 volume; //!< Of what comes back from the effect
} PortSoundAux;

/**
 * @brief Hands the changes of the game to the mixer, and the progress of the mixer
 * to the game
 * @details Reads the sync flags of the voice, and clears them.
 */
void PortSoundMixerSync(AXVPB* pVoice);

/**
 * @brief Plays one frame of all voices
 * @param mode AX_OUTPUT_...
 * @param volume Master volume, up to AX_MAX_VOLUME
 * @param pAux Buses for effects. This calls their callbacks
 * @param pOut Samples of the frame: left, right, left, ...
 */
void PortSoundMixerRun(u32 mode, u16 volume, const PortSoundAux* pAux,
                       s16* pOut);

/**
 * @brief Gets what the last frame has for the speaker of a Wii Remote
 * @param pOut AX_SAMPLES_PER_FRAME_RMT samples at 6 kHz
 */
void PortSoundMixerGetRemote(int chan, s16* pOut);

/**
 * @brief Starts to play on the default device of Windows
 * @details Without this, the game runs in silence. A missing device is no error:
 * the sound starts when there is one.
 */
void PortSoundOutputOpen(void);

/**
 * @brief Writes everything that the game plays to a WAV file
 */
void PortSoundOutputRecord(const char* pPath);

/**
 * @brief Plays one frame, if there is a place for it
 */
void PortSoundOutputWrite(const s16* pSamples);

#endif
