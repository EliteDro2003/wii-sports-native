#include "PortRemoteSound.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>

// Makes a sound of the game before the game runs, for the pages before it. The sound library of the
// game is not started then, so this reads the archive (BRSAR) itself. It knows only what these few
// sounds need: short lists of notes (RSEQ) with the instruments of a bank (RBNK).

namespace {

const double TICK = 60.0 / (120 * 48); // Seconds. 120 beats per minute, and 48 ticks each
const int TIME_MAX = 6;                // Seconds, for a sample that repeats
const uint32_t ENTRY_MAX = 1000;        // The archives have fewer than 200 of anything
const int FRAME = 96;                  // Samples in 3 ms. The game changes volumes that often

// All numbers have the high byte first. Gives 0 behind the end
class Data {
public:
    explicit Data(const std::vector<uint8_t>& rData) : mData(rData) {}

    uint32_t Get8(size_t at) const {
        return at < mData.size() ? mData[at] : 0;
    }
    uint32_t Get16(size_t at) const {
        return Get8(at) << 8 | Get8(at + 1);
    }
    uint32_t Get32(size_t at) const {
        return Get16(at) << 16 | Get16(at + 2);
    }
    int GetSigned16(size_t at) const {
        return static_cast<int16_t>(Get16(at));
    }
    float GetFloat(size_t at) const {
        const uint32_t bits = Get32(at);
        float value;
        std::memcpy(&value, &bits, sizeof(value));
        return value;
    }
    // Whether this text is there, with its zero
    bool IsText(size_t at, const char* pText) const {
        const size_t length = std::strlen(pText) + 1;
        return at + length <= mData.size() && std::memcmp(&mData[at], pText, length) == 0;
    }

private:
    const std::vector<uint8_t>& mData;
};

/******************************************************************************
 * The archive
 ******************************************************************************/
struct File {
    size_t data = 0;
    size_t waves = 0;
};

// The tables of a sound archive
class Archive {
public:
    explicit Archive(const Data& in) : mIn(in), mInfo(in.Get32(0x18) + 8), mNames(in.Get32(0x10) + 8) {}

    enum Table { SOUNDS, BANKS, PLAYERS, FILES, GROUPS };

    // 0 if there is no such entry
    size_t GetEntry(Table table, uint32_t i) const {
        const size_t at = mInfo + mIn.Get32(mInfo + 4 + 8 * table);
        return i < std::min(mIn.Get32(at), ENTRY_MAX) ? mInfo + mIn.Get32(at + 8 + 8 * i) : 0;
    }

    // The entry of a sound, or 0. The names are in a list of their own
    size_t FindSound(const char* pName) const {
        const size_t names = mNames + mIn.Get32(mNames);
        const uint32_t num = mIn.Get32(names);
        for (uint32_t i = 0;; i++) {
            const size_t sound = GetEntry(SOUNDS, i);
            if (sound == 0) {
                return 0;
            }
            const uint32_t name = mIn.Get32(sound);
            if (name < num && mIn.IsText(mNames + mIn.Get32(names + 4 + 4 * name), pName)) {
                return sound;
            }
        }
    }

    // The files lie in groups, with their samples behind them
    File FindFile(uint32_t file) const {
        for (uint32_t i = 0;; i++) {
            const size_t group = GetEntry(GROUPS, i);
            if (group == 0) {
                return {};
            }
            const size_t items = mInfo + mIn.Get32(group + 0x24);
            for (uint32_t j = 0; j < std::min(mIn.Get32(items), ENTRY_MAX); j++) {
                const size_t item = mInfo + mIn.Get32(items + 8 + 8 * j);
                if (mIn.Get32(item) == file) {
                    return {mIn.Get32(group + 0x10) + mIn.Get32(item + 4),
                            mIn.Get32(group + 0x18) + mIn.Get32(item + 12)};
                }
            }
        }
    }

    // Offsets in the tables start here
    size_t GetInfo(uint32_t offset) const {
        return mInfo + offset;
    }

private:
    const Data& mIn;
    size_t mInfo;
    size_t mNames;
};

/******************************************************************************
 * The samples of an instrument
 ******************************************************************************/
struct Instrument {
    std::vector<float> samples;
    int loop = -1; // Where it repeats, or -1
    double rate = 0;
    int key = 60;
    float volume = 1.0f;
    float tune = 1.0f;
    int attack = 127;
    int decay = 127;
    int sustain = 127;
    int release = 127;
};

// An instrument can have parts for ranges of keys, and those for ranges of velocities
size_t FindPart(const Data& in, size_t base, size_t place, int value) {
    const uint32_t kind = in.Get8(place + 1);
    const size_t at = base + in.Get32(place + 4);
    if (kind == 2) {
        const uint32_t num = in.Get8(at);
        for (uint32_t i = 0; i < num; i++) {
            if (value <= static_cast<int>(in.Get8(at + 1 + i))) {
                return at + ((num + 1 + 3) & ~3u) + i * 8;
            }
        }
    } else if (kind == 3) {
        const int first = static_cast<int>(in.Get8(at));
        if (value >= first && value <= static_cast<int>(in.Get8(at + 1))) {
            return at + 4 + (value - first) * 8;
        }
    }
    return 0;
}

// Format 0 has 8 bits, 1 has 16 bits, and 2 is ADPCM. "codes" is where its factors are
std::vector<float> ReadSamples(const Data& in, size_t at, uint32_t format, size_t codes, int num) {
    std::vector<float> samples(num);
    if (format != 2) {
        for (int i = 0; i < num; i++) {
            samples[i] = format == 1 ? in.GetSigned16(at + 2 * i) / 32768.0f
                                     : static_cast<int8_t>(in.Get8(at + i)) / 128.0f;
        }
        return samples;
    }
    // ADPCM: 14 samples in 8 bytes, each from the two before it
    int last = in.GetSigned16(codes + 0x24);
    int older = in.GetSigned16(codes + 0x26);
    for (int i = 0; i < num; i++) {
        const size_t block = at + i / 14 * 8;
        const uint32_t head = in.Get8(block);
        const uint32_t byte = in.Get8(block + 1 + i % 14 / 2);
        int value = i % 2 == 0 ? byte >> 4 : byte & 15;
        value = value >= 8 ? value - 16 : value;
        const size_t pair = codes + (head >> 4 & 7) * 4;
        const int sum = (value * (1 << (head & 15)) * 2048 + 1024 + in.GetSigned16(pair) * last +
                         in.GetSigned16(pair + 2) * older) >> 11;
        older = last;
        last = std::clamp(sum, -32768, 32767);
        samples[i] = last / 32768.0f;
    }
    return samples;
}

// How many samples are before an address
int GetSampleNum(uint32_t address, uint32_t format) {
    // An address of ADPCM counts half bytes, and the first two of 16 are no samples
    return static_cast<int>(format == 2 ? address / 16 * 14 + std::max<int>(address % 16, 2) - 2 : address);
}

// Finds the wave that a program (instrument) uses for this key and loudness
bool ReadInstrument(const Data& in, const File& rBank, int program, int key, int velocity, Instrument* pOut) {
    const size_t base = rBank.data + in.Get32(rBank.data + 0x10) + 8;
    if (program >= static_cast<int>(in.Get32(base))) {
        return false;
    }
    size_t place = base + 4 + program * 8;
    for (const int value : {key, velocity}) {
        if (place != 0 && in.Get8(place + 1) != 1) {
            place = FindPart(in, base, place, value);
        }
    }
    if (place == 0 || in.Get8(place + 1) != 1) {
        return false;
    }
    const size_t param = base + in.Get32(place + 4);
    pOut->attack = in.Get8(param + 4) & 127;
    pOut->decay = in.Get8(param + 5) & 127;
    pOut->sustain = in.Get8(param + 6) & 127;
    pOut->release = in.Get8(param + 7) & 127;
    pOut->key = in.Get8(param + 12);
    if (in.Get16(rBank.data + 6) >= 0x0101) {
        pOut->volume = in.Get8(param + 13) / 127.0f;
        pOut->tune = in.GetFloat(param + 16);
    }

    const size_t waves = rBank.data + in.Get32(rBank.data + 0x18) + 8;
    const uint32_t wave = in.Get32(param);
    if (wave >= in.Get32(waves)) {
        return false;
    }
    const size_t info = waves + in.Get32(waves + 8 + wave * 8);
    const uint32_t format = in.Get8(info);
    const size_t channel = info + in.Get32(info + in.Get32(info + 0x10)); // Only the first one
    const int num = GetSampleNum(in.Get32(info + 12), format) + 1;
    if (num <= 0 || num > 10 * 48000) {
        return false;
    }
    pOut->rate = in.Get8(info + 3) << 16 | in.Get16(info + 4);
    pOut->loop = in.Get8(info + 1) != 0 ? GetSampleNum(in.Get32(info + 8), format) : -1;
    if (pOut->loop >= num) {
        return false;
    }
    pOut->samples = ReadSamples(in, rBank.waves + in.Get32(info + 0x14) + in.Get32(channel), format,
                                info + in.Get32(channel + 4), num);
    return pOut->rate > 0;
}

/******************************************************************************
 * Notes
 ******************************************************************************/
// Volumes in tenths of a decibel, as in EnvGenerator
class Envelope {
public:
    // How the loudness of a note goes up, down to a level, and out at its end
    explicit Envelope(const Instrument& r)
        : mAttack(GetAttack(r.attack)), mDecay(GetFall(r.decay)), mRelease(GetFall(r.release)),
          // The table of the game follows this curve closely
          mSustain(r.sustain == 0 ? -723.0f : std::max(-723.0f, 400 * std::log10(r.sustain / 127.0f))) {}

    // The loudness for the next 3 ms, from 0 to 1
    float Next(bool released) {
        if (released) {
            mValue -= mRelease * 3;
        } else if (mStarts) {
            for (int i = 0; i < 3 && mStarts; i++) {
                mValue *= mAttack;
                mStarts = mValue <= -1.0f / 32;
            }
            mValue = mStarts ? mValue : 0;
        } else {
            mValue = std::max(mSustain, mValue - mDecay * 3);
        }
        return mValue <= -900 ? 0 : std::pow(10.0f, mValue / 200);
    }

private:
    // A small number is slow. The numbers are those of the game
    static float GetAttack(int attack) {
        // Part of the way that is left after one millisecond
        const float ends[] = {0.8900599f, 0.8824622f, 0.8759247f, 0.8691861f, 0.8636406f, 0.8535788f, 0.8430189f,
                              0.8286135f, 0.8149099f, 0.8002172f, 0.7780663f, 0.7554750f, 0.7242125f, 0.6828239f,
                              0.6329169f, 0.5592135f, 0.4551411f, 0.3298770f, 0.0f};
        return attack >= 109 ? ends[attack - 109] : 0.9992175f - attack * (0.9992175f - 0.8949844f) / 108;
    }

    // How much it falls in one millisecond. A small number is slow
    static float GetFall(int speed) {
        return speed == 127   ? 65535.0f
               : speed == 126 ? 24.0f
               : speed < 50   ? (speed * 2 + 1) / 128.0f / 5
                              : 60.0f / (126 - speed) / 5;
    }

    float mAttack;
    float mDecay;
    float mRelease;
    float mSustain;
    float mValue = -904;
    bool mStarts = true;
};

// Plays the tracks of one sound into a list of samples
class Player {
public:
    Player(const Data& in, const File& rBank, float volume) : mIn(in), mBank(rBank), mVolume(volume) {}

    // One track, from its first command to its end
    void Play(size_t base, size_t at, int tick) {
        int program = 0;
        int volume = 127;
        int volume2 = 127;
        int filter = 64;
        int bend = 0;
        int range = 2;
        int envelope[4] = {-1, -1, -1, -1};
        // No sound of a menu needs as many commands
        for (; mCommands < 500; mCommands++) {
            const uint32_t command = mIn.Get8(at++);
            if (command < 0x80) {
                const int velocity = mIn.Get8(at++);
                const int length = GetNumber(&at);
                const float level = volume * volume2 / 16129.0f;
                Instrument instrument;
                if (ReadInstrument(mIn, mBank, program, command, velocity, &instrument)) {
                    int* const places[4] = {&instrument.attack, &instrument.decay, &instrument.sustain,
                                            &instrument.release};
                    for (int i = 0; i < 4; i++) {
                        *places[i] = envelope[i] >= 0 ? envelope[i] & 127 : *places[i];
                    }
                    const float key = command - instrument.key + bend / 128.0f * range;
                    const float speed = velocity / 127.0f;
                    AddNote(instrument, key, level * level * speed * speed, filter, tick, length);
                    // A note without a length lasts as long as its sample
                    tick += length != 0 ? length
                                        : static_cast<int>(instrument.samples.size() / instrument.rate / TICK);
                }
                continue;
            }
            switch (command) {
            case 0x80:
                tick += GetNumber(&at);
                break;
            case 0x81:
                program = GetNumber(&at);
                break;
            case 0x88: // Another track
                Play(base, base + (mIn.Get32(at) & 0xFFFFFF), tick);
                at += 4;
                break;
            case 0x89:
                at = base + (mIn.Get32(at - 1) & 0xFFFFFF);
                break;
            case 0xC1:
                volume = mIn.Get8(at++);
                break;
            case 0xC4:
                bend = static_cast<int8_t>(mIn.Get8(at++));
                break;
            case 0xC5:
                range = mIn.Get8(at++);
                break;
            case 0xD0:
            case 0xD1:
            case 0xD2:
            case 0xD3:
                envelope[command - 0xD0] = mIn.Get8(at++);
                break;
            case 0xD5:
                volume2 = mIn.Get8(at++);
                break;
            case 0xD8:
                filter = mIn.Get8(at++);
                break;
            default:
                if (command >= 0xB0 && command < 0xE0) {
                    at++; // Such as the place between left and right
                } else if (command >= 0xE0 && command < 0xF0) {
                    at += 2;
                } else if (command == 0xFE) {
                    at += 2;
                } else {
                    return; // The end, or something that no menu sound has
                }
            }
        }
    }

    // The result. Only once
    std::vector<float> Take() {
        return std::move(mOut);
    }

private:
    // A number of the note list: 7 bits in each byte, and the highest bit says that more follow
    int GetNumber(size_t* pAt) const {
        uint32_t value = 0;
        uint32_t byte;
        int num = 0;
        do {
            byte = mIn.Get8((*pAt)++);
            value = value << 7 | (byte & 127);
        } while ((byte & 128) != 0 && ++num < 4);
        return static_cast<int>(std::min(value, 0xFFFFu));
    }

    // Adds one note to the result. tick and length count in TICK. With length 0 it plays to its end
    void AddNote(const Instrument& r, float key, float volume, int filter, int tick, int length) {
        const double step = r.rate / PortRemoteSound::RATE * r.tune * std::pow(2.0, key / 12);
        const size_t start = static_cast<size_t>(tick * TICK * PortRemoteSound::RATE);
        const size_t end = length != 0 ? static_cast<size_t>(length * TICK * PortRemoteSound::RATE) : ~size_t(0);
        const size_t most = TIME_MAX * PortRemoteSound::RATE;
        const int num = static_cast<int>(r.samples.size());
        if (!(step > 0) || step > 64 || start >= most) {
            return;
        }

        // The low-pass filter of the Wii
        const double frequency = 32000 * std::pow(2.0, 10.0 * (std::min(filter, 64) - 64) / 64);
        const double c = 2 - std::cos(6.283185307 * frequency / PortRemoteSound::RATE);
        const float keep = frequency >= 16000 ? 0 : static_cast<float>(c - std::sqrt(c * c - 1));
        float smooth = 0;

        Envelope envelope(r);
        float from = 0;
        float to = envelope.Next(false);
        double place = 0;
        for (size_t i = 0; start + i < most; i++) {
            if (i % FRAME == 0) {
                from = to;
                to = envelope.Next(i >= end);
                if (i >= end && to == 0 && from == 0) {
                    break;
                }
            }
            while (place >= num) {
                if (r.loop < 0) {
                    return;
                }
                place -= num - r.loop;
            }
            const int at = static_cast<int>(place);
            const float next = at + 1 < num ? r.samples[at + 1] : r.loop >= 0 ? r.samples[r.loop] : 0;
            const float value = r.samples[at] + (next - r.samples[at]) * static_cast<float>(place - at);
            smooth = value * (1 - keep) + smooth * keep;
            const float level = from + (to - from) * (i % FRAME) / FRAME;
            if (start + i >= mOut.size()) {
                mOut.resize(start + i + 1);
            }
            mOut[start + i] += smooth * level * volume * r.volume * mVolume;
            place += step;
        }
    }

    const Data& mIn;
    File mBank;
    float mVolume;
    int mCommands = 0;
    std::vector<float> mOut;
};

} // namespace

// Gives an empty sound if the archive has none with this name
PortRemoteSound PortRemoteSoundMake(const std::vector<uint8_t>& rArchive, const char* pName) {
    const Data in(rArchive);
    if (in.Get32(0) != 0x52534152) { // RSAR
        return {};
    }
    const Archive archive(in);
    const size_t sound = archive.FindSound(pName);
    if (sound == 0 || in.Get8(sound + 0x16) != 1) { // Only lists of notes
        return {};
    }
    const size_t extra = archive.GetInfo(in.Get32(sound + 0x1C));
    const size_t bank = archive.GetEntry(Archive::BANKS, in.Get32(extra + 4));
    const File notes = archive.FindFile(in.Get32(sound + 4));
    const File samples = bank != 0 ? archive.FindFile(in.Get32(bank + 4)) : File();
    if (notes.data == 0 || samples.data == 0) {
        return {};
    }
    // The notes start behind the head of their block
    const size_t block = notes.data + in.Get32(notes.data + 0x10);
    const size_t base = block + in.Get32(block + 8);
    Player player(in, samples, in.Get8(sound + 0x14) / 127.0f);
    player.Play(base, base + in.Get32(extra), 0);
    return {player.Take()};
}
