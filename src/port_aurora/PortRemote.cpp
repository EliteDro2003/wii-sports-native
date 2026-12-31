#include "PortPair.hpp"
#include "PortRemote.hpp"

#include <port/PortAurora.h>

#include <aurora/wpad.hpp>

#include "window.hpp"

#define NOMINMAX
#include <windows.h>

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_hidapi.h>
#include <SDL3/SDL_mouse.h>
#include <SDL3/SDL_timer.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <deque>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <thread>
#include <vector>

/**
 * One thread looks for remotes, and one more reads each remote. They only fill
 * a list of reports. Aurora asks for 200 samples per second of the game, on the
 * thread of the game, and gets them from that list.
 *
 * A PC gets about 100 reports per second, and not at even times. The Wii gets 200.
 * So the samples are a little late, and the values between two reports are filled
 * in. Otherwise all samples of one picture would be the same.
 */

namespace aurora::wpad::detail {
// In a header that is not public
AuroraWpadPointer map_window_pointer(SDL_FPoint position, const AuroraWindowSize& size);
} // namespace aurora::wpad::detail

namespace {

using Clock = std::chrono::steady_clock;

const unsigned short VENDOR = 0x057E;
const unsigned short PRODUCTS[] = {0x0306, 0x0330}; // The second one: "-TR", from 2011
const int REMOTE_MAX = 4;

const uint64_t MS = 1'000'000; // In nanoseconds
const uint64_t CLICK_MOVE_TIME = 50 * MS;  // The hand is at the mouse before A
const uint64_t CLICK_TIME = 80 * MS;       // The shortest press of A, a touchpad clicks in no time
const uint64_t CLICK_KEEP_TIME = 1000 * MS; // Then the sensor bar has the hand again
const float MOUSE_MOVE = 8.0f;             // From here on the mouse is in use. A table shakes too
const uint64_t MOUSE_HIDE_TIME = 5000 * MS; // Until the arrow of a mouse that does not move is gone
const uint64_t DELAY = 15 * MS;
const uint64_t SILENCE_MAX = 3000 * MS;
const uint64_t STATUS_INTERVAL = 30'000 * MS;

// The game makes 6000 samples per second for the speaker, in 150 reports. Without the short
// intervals that a Wii sets for Bluetooth, a remote gets only about 100, and then it croaks.
// Windows has no function for these intervals, so the remote gets fewer samples
const int SOUND_RATE_GAME = 6000;
const int SOUND_RATE = 3000;
const int SOUND_NUM = PORT_AURORA_SPEAKER_SIZE * 2; // Samples in one report
const size_t SOUND_WAIT_NUM = 3; // Reports before it starts. The game makes several at once
const size_t SOUND_MAX = 8;
const int SOUND_LEAD = 4; // Reports that the remote gets before it needs them. Chosen by ear

const float UNIT = 106.0f; // 1 G in the numbers of WPAD
const float ACC_MAX = 3.4f; // KPAD cuts off the rest
const float NUNCHUK_UNIT = 204.0f;
const float NUNCHUK_ACC_MAX = 2.1f;

/******************************************************************************
 * Reports
 ******************************************************************************/
struct Dot {
    bool valid;
    float x; // In the coordinates of KPAD: 2 wide, 1.5 high, 0 in the middle
    float y;
};

// What a remote sends about 100 times per second, in units that are easy to use
struct Report {
    uint64_t time;
    unsigned int buttons;
    float acc[3]; // In G, in the axes of the sensor
    std::array<Dot, 4> dots;
    bool nunchuk; // Whether there is one. Its buttons are with the others
    float nunchukAcc[3];
    int stick[2]; // From -128 to 127, 0 in the middle
};

// What the sensor gives at 0 G and at 1 G, for each axis
struct Calibration {
    int zero[3] = {530, 530, 530}; // The same as WPAD, if the remote has none
    int one[3] = {636, 636, 636};
};

const Calibration NUNCHUK_USUAL = {{512, 512, 512}, {716, 716, 716}};

// From the memory of the remote or the Nunchuk: two copies. The sum follows after
// the values that it adds
bool ReadCalibration(const uint8_t* pData, int copySize, int sumPlace, Calibration* pResult) {
    for (int copy = 0; copy < 2; copy++, pData += copySize) {
        int sum = 0x55;
        for (int i = 0; i < sumPlace; i++) {
            sum += pData[i];
        }
        if ((sum & 0xFF) != pData[sumPlace]) {
            continue;
        }

        Calibration result;
        bool good = true;
        for (int i = 0; i < 3; i++) {
            const int shift = 4 - i * 2;
            result.zero[i] = pData[i] << 2 | (pData[3] >> shift & 3);
            result.one[i] = pData[4 + i] << 2 | (pData[7] >> shift & 3);
            good = good && result.one[i] - result.zero[i] > 20;
        }
        if (good) {
            *pResult = result;
            return true;
        }
    }
    return false;
}

// x and y as the camera sends them, with 10 bits
Dot MakeDot(bool valid, int x, int y) {
    y = 767 - y;
    return {valid && x != 1023 && y >= 0 && y != 767, static_cast<float>(x) / 512.0f - 1023.0f / 1024.0f,
            static_cast<float>(y) / 512.0f - 767.0f / 1024.0f};
}

// From the numbers of the sensor to G
void ToG(const int raw[3], const Calibration& rCalibration, float acc[3]) {
    for (int i = 0; i < 3; i++) {
        acc[i] = static_cast<float>(raw[i] - rCalibration.zero[i]) /
                 static_cast<float>(rCalibration.one[i] - rCalibration.zero[i]);
    }
}

// Report 0x33: buttons, acceleration and four dots with 3 bytes
// Report 0x37: buttons, acceleration, two pairs of dots with 5 bytes, 6 bytes of the
// Nunchuk
Report ReadReport(const uint8_t* pData, const Calibration& rCalibration, uint64_t time) {
    Report report = {};
    report.time = time;
    report.buttons = (pData[1] | pData[2] << 8) & 0x9F1F;

    const int raw[3] = {pData[3] << 2 | (pData[1] >> 5 & 3), pData[4] << 2 | (pData[2] >> 4 & 2),
                        pData[5] << 2 | (pData[2] >> 5 & 2)};
    ToG(raw, rCalibration, report.acc);

    if (pData[0] == 0x33) {
        for (int i = 0; i < 4; i++) {
            const uint8_t* pDot = pData + 6 + i * 3;
            report.dots[i] = MakeDot((pDot[2] & 0xF) != 0, pDot[0] | (pDot[2] & 0x30) << 4,
                                     pDot[1] | (pDot[2] & 0xC0) << 2);
        }
    } else {
        for (int i = 0; i < 2; i++) {
            const uint8_t* pPair = pData + 6 + i * 5;
            const int high = pPair[2];
            report.dots[i * 2] = MakeDot(true, pPair[0] | (high & 0x30) << 4, pPair[1] | (high & 0xC0) << 2);
            report.dots[i * 2 + 1] = MakeDot(true, pPair[3] | (high & 0x03) << 8, pPair[4] | (high & 0x0C) << 6);
        }
    }
    return report;
}

// The 6 bytes of the Nunchuk. The buttons are 0 while they are pressed
void ReadNunchuk(const uint8_t* pData, const Calibration& rCalibration, const int center[2], Report* pReport) {
    // Without a Nunchuk, all of them are the same
    if (std::all_of(pData, pData + 6, [](uint8_t value) { return value == 0xFF; })) {
        return;
    }
    pReport->nunchuk = true;
    pReport->buttons |= (~pData[5] & 3) << 13;
    for (int i = 0; i < 2; i++) {
        pReport->stick[i] = std::clamp(pData[i] - center[i], -128, 127);
    }
    const int raw[3] = {pData[2] << 2 | (pData[5] >> 2 & 3), pData[3] << 2 | (pData[5] >> 4 & 3),
                        pData[4] << 2 | (pData[5] >> 6 & 3)};
    ToG(raw, rCalibration, pReport->nunchukAcc);
}

/******************************************************************************
 * Speaker
 ******************************************************************************/
// The ADPCM of Yamaha, see WENCGetEncodeData in PortDevice.cpp. The remote does Read
class SpeakerCode {
public:
    using Sound = std::array<uint8_t, PORT_AURORA_SPEAKER_SIZE>;

    // The sample that a code stands for, and the size of the next step
    int Read(int code) {
        static const int FACTORS[8] = {230, 230, 230, 230, 307, 409, 512, 614};
        const int move = mStep * ((code & 7) * 2 + 1) / 8;
        mLast = std::clamp(mLast + (code & 8 ? -move : move), -32768, 32767);
        mStep = std::clamp(mStep * FACTORS[code & 7] >> 8, 127, 24576);
        return mLast;
    }

    // The code that comes closest to the sample. Then goes on as the remote does
    int Write(int sample) {
        const int change = sample - mLast;
        const int code = std::min(std::abs(change) * 4 / mStep, 7) | (change < 0 ? 8 : 0);
        Read(code);
        return code;
    }

    // One report. Write takes the best code for each sample, but a step that fits now can
    // be a bad one for the next samples. So this follows the best few ways through all of
    // them, which leaves less noise
    Sound WriteAll(const int* pSamples) {
        struct Way {
            SpeakerCode code;
            double error;
            int before; // Its place among the ways of the last sample
            int value;
        };
        std::array<std::array<Way, WAY_NUM>, SOUND_NUM + 1> ways;
        std::array<Way, WAY_NUM * TRY_NUM> next;
        ways[0][0] = {*this, 0.0, 0, 0};
        size_t num = 1;
        for (int i = 0; i < SOUND_NUM; i++) {
            size_t nextNum = 0;
            for (size_t j = 0; j < num; j++) {
                const Way& rWay = ways[i][j];
                // The codes around the best one. The others are never good enough
                SpeakerCode best = rWay.code;
                const int value = best.Write(pSamples[i]);
                const int middle = value & 8 ? 7 - (value & 7) : value + 8; // From low to high
                const int first = std::clamp(middle - TRY_NUM / 2, 0, 16 - TRY_NUM);
                for (int k = first; k < first + TRY_NUM; k++) {
                    Way& rNew = next[nextNum++];
                    rNew.code = rWay.code;
                    rNew.value = k < 8 ? 15 - k : k - 8;
                    const double error = rNew.code.Read(rNew.value) - pSamples[i];
                    rNew.error = rWay.error + error * error;
                    rNew.before = static_cast<int>(j);
                }
            }
            std::sort(next.begin(), next.begin() + nextNum, [](const Way& a, const Way& b) { return a.error < b.error; });
            num = 0;
            for (size_t j = 0; j < nextNum && num < WAY_NUM; j++) {
                // Two ways to the same place go on in the same way
                const Way& rWay = next[j];
                if (std::none_of(ways[i + 1].begin(), ways[i + 1].begin() + num, [&](const Way& rOther) {
                        return rOther.code.mLast == rWay.code.mLast && rOther.code.mStep == rWay.code.mStep;
                    })) {
                    ways[i + 1][num++] = rWay;
                }
            }
        }
        Sound sound = {};
        for (int i = SOUND_NUM, place = 0; i > 0; i--) {
            const Way& rWay = ways[i][place];
            sound[(i - 1) / 2] |= static_cast<uint8_t>(rWay.value << (i % 2 ? 4 : 0));
            place = rWay.before;
        }
        *this = ways[SOUND_NUM][0].code;
        return sound;
    }

private:
    static constexpr size_t WAY_NUM = 16;
    static constexpr int TRY_NUM = 5;
    int mLast = 0;
    int mStep = 127;
};

// Makes fewer samples per second, without the tones that are too high for them
class SpeakerFilter {
public:
    explicit SpeakerFilter(int rate) : mRate(rate) {}

    // Takes one sample of the game. Adds one to pOut when the slower speed needs it
    void Add(int sample, std::vector<int>* pOut) {
        if (mRate == SOUND_RATE_GAME) {
            pOut->push_back(sample);
            return;
        }
        std::copy(mOld.begin() + 1, mOld.end(), mOld.begin());
        mOld.back() = static_cast<float>(sample);
        mPart += mRate;
        if (mPart < SOUND_RATE_GAME) {
            return;
        }
        mPart -= SOUND_RATE_GAME;
        // How far the new sample is behind the newest one
        const float behind = static_cast<float>(mPart) / mRate;
        const float width = 0.9f * mRate / SOUND_RATE_GAME;
        float sum = 0.0f;
        float all = 0.0f;
        for (int i = 0; i < SIZE; i++) {
            const float place = i - (SIZE / 2 - behind);
            const float angle = 3.14159265f * place * width;
            const float wave = std::abs(angle) < 0.001f ? 1.0f : std::sin(angle) / angle;
            const float factor = wave * (0.5f + 0.5f * std::cos(2.0f * 3.14159265f * place / (SIZE + 2)));
            sum += mOld[i] * factor;
            all += factor;
        }
        pOut->push_back(std::clamp(static_cast<int>(sum / all), -32768, 32767));
    }

private:
    static constexpr int SIZE = 64; // With 24, tones above the limit came back as wrong ones
    std::array<float, SIZE> mOld = {};
    int mRate;
    int mPart = 0;
};

/******************************************************************************
 * Pointer
 ******************************************************************************/
struct Vec2f {
    float x;
    float y;
};

// The scalar product. 1 for the same direction, if both have the length 1
float Dot2(Vec2f a, Vec2f b) {
    return a.x * b.x + a.y * b.y;
}

float Length(Vec2f v) {
    return std::sqrt(Dot2(v, v));
}

/**
 * Finds the two ends of the sensor bar among the dots, and from them the place on
 * the screen, as KPAD does. One end is enough if the other one was there before,
 * or must be outside of what the camera sees. Then the length and the direction
 * come from before and from gravity. Runs once per sample, 200 times per second.
 */
class Pointer {
public:
    // acc is in the axes of KPAD
    bool Update(const float acc[3], const std::array<Dot, 4>& rDots, Vec2f* pPos, float* pDistance) {
        UpdateGravity(acc);

        std::vector<Vec2f>& rSeen = mSeen;
        rSeen.clear();
        for (const Dot& rDot : rDots) {
            const Vec2f dot = {rDot.x, rDot.y};
            if (rDot.valid && IsInside(dot) && std::none_of(rSeen.begin(), rSeen.end(), [&](Vec2f other) {
                    return other.x == dot.x && other.y == dot.y;
                })) {
                rSeen.push_back(dot);
            }
        }

        int found = 0;
        if (mVertical.x > 0.7f) { // Not if it points far up or down
            if (rSeen.size() >= 2) {
                found = std::abs(mFound) == 2 ? FindTwoAgain() : FindTwo();
            }
            if (found == 0 && mFound != 0 && !rSeen.empty()) {
                found = FindOneAgain();
            }
            if (found == 0 && mFound == 0 && rSeen.size() == 1) {
                found = FindOne();
            }
        }

        if (found != 0) {
            const Vec2f bar = {mEnds[1].x - mEnds[0].x, mEnds[1].y - mEnds[0].y};
            mLength = Length(bar);
            mDirection = {bar.x / mLength, bar.y / mLength};
            // Lamps and windows are dots too. The bar has to fit to gravity
            if (mSteady >= STEADY_MIN && Dot2(Rolled(mDirection), mHorizon) <= 0.9f) {
                found = 0;
            }
        }
        if (mFound == 2 && found == 2) {
            if (++mSame >= 200) {
                mLengthFar = mLength;
            }
        } else {
            mSame = 0;
        }
        mFound = found;
        if (found == 0) {
            return false;
        }

        // Turns the picture of the camera back by the roll of the remote
        const Vec2f middle = {0.5f * (mEnds[0].x + mEnds[1].x), 0.5f * (mEnds[0].y + mEnds[1].y)};
        const Vec2f level = {mDirection.x * middle.x + mDirection.y * middle.y,
                             -mDirection.y * middle.x + mDirection.x * middle.y};
        const float height = sBarBelow ? -0.35f : 0.15f; // As the game sets it
        const float scale = 1.25f / (0.75f - std::abs(height));
        *pPos = {scale * -level.x, scale * (-height - level.y)};
        *pDistance = BAR / mLength;
        return true;
    }

    static inline bool sBarBelow = false;

private:
    static constexpr float BAR = 0.2f / 0.383864f; // Length of the bar at 1 m
    static constexpr float DISTANCE_MAX = 4.0f;
    static constexpr int STEADY_MIN = 100;

    // Whether the camera could see this place
    static bool IsInside(Vec2f dot) {
        return std::abs(dot.x) < 0.95f && std::abs(dot.y) < 0.70f;
    }

    // The camera and the sensor count up and down the other way around
    static Vec2f Rolled(Vec2f direction) {
        return {direction.x, -direction.y};
    }

    // How the remote is rolled and tilted. mHorizon and mVertical follow the sensor slowly, because
    // a swing is not gravity. mSteady counts how long the roll stays the same
    void UpdateGravity(const float acc[3]) {
        // The less it is like gravity alone, the less it counts
        const auto blend = [](Vec2f* pOld, Vec2f now, float length) {
            const float weight = length > 1.0f ? 2.0f - length : length;
            const float part = weight * weight * 0.05f;
            const Vec2f next = {pOld->x + part * (now.x - pOld->x), pOld->y + part * (now.y - pOld->y)};
            const float size = Length(next);
            if (size > 0.0f) {
                *pOld = {next.x / size, next.y / size};
            }
        };

        const float side = Length({acc[0], acc[1]});
        if (side > 0.0f && side < 2.0f) {
            blend(&mHorizon, {-acc[1] / side, -acc[0] / side}, side);
            mAverage.x += 0.06f * (mHorizon.x - mAverage.x);
            mAverage.y += 0.06f * (mHorizon.y - mAverage.y);
            const float off = Length({mHorizon.x - mAverage.x, mHorizon.y - mAverage.y});
            mSteady = off <= 0.07f ? std::min(mSteady + 1, STEADY_MIN) : 0;
        }
        const float all = Length({side, acc[2]});
        if (all > 0.0f && all < 2.0f) {
            blend(&mVertical, {side / all, -acc[2] / all}, all);
        }
    }

    // Looks for both ends of the bar, without knowing where they were. Takes the two dots that are
    // level, as gravity says. Returns 2, or 0 for nothing
    int FindTwo() {
        float best = 0.9f;
        int found = 0;
        ForPairs([&](Vec2f a, Vec2f b, Vec2f direction, float) {
            const float fit = Dot2(mHorizon, Rolled(direction));
            if (std::abs(fit) > best) {
                best = std::abs(fit);
                mEnds = fit < 0.0f ? std::array{b, a} : std::array{a, b};
                found = 2;
            }
        });
        return found;
    }

    // The same with a known place: the two dots that moved and turned the least
    int FindTwoAgain() {
        float best = 2.0f;
        int found = 0;
        const float oldDistance = BAR / mLength;
        ForPairs([&](Vec2f a, Vec2f b, Vec2f direction, float distance) {
            const float moved = std::abs(distance - oldDistance) / 0.04f;
            const float fit = Dot2(mDirection, direction);
            if (moved >= 1.0f || std::abs(fit) <= 0.9f) {
                return;
            }
            const float error = moved + (1.0f - std::abs(fit)) / 0.1f;
            if (error < best) {
                best = error;
                mEnds = fit < 0.0f ? std::array{b, a} : std::array{a, b};
                found = 2;
            }
        });
        return found;
    }

    // Calls func for each two dots that could be the bar, from 1 to 4 m away
    template <typename Func> void ForPairs(Func func) {
        for (size_t i = 0; i < mSeen.size(); i++) {
            for (size_t j = i + 1; j < mSeen.size(); j++) {
                const Vec2f bar = {mSeen[j].x - mSeen[i].x, mSeen[j].y - mSeen[i].y};
                const float length = Length(bar);
                const float distance = BAR / length;
                if (distance > BAR && distance < DISTANCE_MAX) {
                    func(mSeen[i], mSeen[j], Vec2f{bar.x / length, bar.y / length}, distance);
                }
            }
        }
    }

    // The camera sees only one end. The other one must then be outside of its view, and that tells
    // which end this is. Returns -1, or 0 if both could be
    int FindOne() {
        const Vec2f bar = {mLengthFar * mHorizon.x, -mLengthFar * mHorizon.y};
        const Vec2f dot = mSeen[0];
        const Vec2f left = {dot.x - bar.x, dot.y - bar.y};
        const Vec2f right = {dot.x + bar.x, dot.y + bar.y};
        if (IsInside(left) == IsInside(right)) {
            return 0; // Nobody can tell which end it is
        }
        mEnds = IsInside(right) ? std::array{left, dot} : std::array{dot, right};
        mReal = IsInside(right) ? std::array{false, true} : std::array{true, false};
        return -1;
    }

    // Follows an end that was known before
    int FindOneAgain() {
        float best = 0.1f;
        int end = -1;
        Vec2f place = {};
        for (int i = 0; i < 2; i++) {
            if (std::abs(mFound) != 2 && !mReal[i]) {
                continue;
            }
            for (const Vec2f dot : mSeen) {
                const float moved = Length({mEnds[i].x - dot.x, mEnds[i].y - dot.y});
                if (moved < best) {
                    best = moved;
                    end = i;
                    place = dot;
                }
            }
        }
        if (end < 0) {
            return 0;
        }
        const float sign = end == 0 ? 1.0f : -1.0f;
        mEnds[end] = place;
        mEnds[1 - end] = {place.x + sign * mLength * mHorizon.x, place.y - sign * mLength * mHorizon.y};
        mReal = {end == 0, end == 1};
        return mFound < 0 ? -1 : 1;
    }

    std::vector<Vec2f> mSeen;
    std::array<Vec2f, 2> mEnds = {}; // Of the bar, left and right
    std::array<bool, 2> mReal = {true, true};
    int mFound = 0; // How many ends the camera sees. Below 0 it began with one
    int mSame = 0;
    int mSteady = 0;
    float mLength = BAR;
    float mLengthFar = BAR;
    Vec2f mDirection = {1.0f, 0.0f};
    Vec2f mHorizon = {1.0f, 0.0f};
    Vec2f mAverage = {1.0f, 0.0f};
    Vec2f mVertical = {1.0f, 0.0f};
};

/******************************************************************************
 * Remote
 ******************************************************************************/
class Remote final : public aurora::wpad::ChannelProvider {
public:
    Remote(std::string path) : mPath(std::move(path)), mThread([this] { Run(); }) {}

    ~Remote() override {
        mStop = true;
        mThread.join();
    }

    // The name that Windows has for the device
    const std::string& GetPath() const {
        return mPath;
    }

    // Whether it answered and sends reports
    bool IsConnected() const {
        return mConnected;
    }

    // Whether its thread has ended. The object can go then
    bool IsDone() const {
        return mDone;
    }

    // Lights the lamp of a player
    void SetPlayer(int player) {
        mPlayer = player;
    }

    // Rumble. The next report to the remote has it
    void SetMotor(bool on) {
        mMotor = on;
    }

    // See PortAuroraSetSpeaker. twice is only for the test: it turns the sound into ADPCM
    // two times, as the port did at first
    bool SetSpeaker(int volume, int rate = SOUND_RATE, int lead = SOUND_LEAD, bool twice = false) {
        const std::lock_guard lock(mMutex);
        if (mSpeakerFailed) {
            return false;
        }
        mSounds.clear();
        mSoundRate = rate;
        mSoundLead = lead;
        mSoundLate = mSoundLongest = 0;
        mTwice = twice;
        mFrom = SpeakerCode();
        mTo = SpeakerCode();
        mFilter = SpeakerFilter(rate);
        mSamples.clear();
        mSpeaker = volume;
        mMute = false;
        mSpeakerChange++;
        return true;
    }

    // See PortAuroraMuteSpeaker
    void SetMute(bool on) {
        mMute = on;
    }

    // nullptr only asks
    bool Play(const short* pSamples) {
        const std::lock_guard lock(mMutex);
        if (mSpeaker < 0 || mSpeakerFailed || mSounds.size() >= SOUND_MAX) {
            return false;
        }
        if (pSamples != nullptr) {
            mSoundTime = SDL_GetTicksNS();
            for (int i = 0; i < SOUND_NUM; i++) {
                int sample = pSamples[i];
                if (mTwice) {
                    SpeakerCode reader = mFrom;
                    sample = reader.Read(mFrom.Write(sample));
                }
                mFilter.Add(sample, &mSamples);
            }
            PackSounds();
        }
        return true;
    }

    // For the test on the console: the longest delay of a report, and the longest time that
    // sending one took, in milliseconds
    void GetSoundTimes(double* pLate, double* pLongest) const {
        *pLate = static_cast<double>(mSoundLate) / MS;
        *pLongest = static_cast<double>(mSoundLongest) / MS;
    }

    // Whether samples still wait for the remote
    bool IsPlaying() {
        const std::lock_guard lock(mMutex);
        return !mSounds.empty() || !mSamples.empty();
    }

    // Whether the speaker is on and works
    bool HasSpeaker() const {
        return mSpeaker >= 0 && !mSpeakerFailed;
    }

    // The first call lets the thread read them. See PortAuroraReadMiis
    int ReadMiis(uint8_t* pData) {
        int state = MIIS_DONE;
        if (mMiiState.compare_exchange_strong(state, MIIS_NONE)) {
            std::memcpy(pData, mMiis, sizeof(mMiis));
            return 1;
        }
        if (state == MIIS_FAILED) {
            mMiiState = MIIS_NONE;
            return -1;
        }
        if (state == MIIS_NONE) {
            mMiiState = MIIS_WANTED;
        }
        return 0;
    }

    // Where the mouse is, for a PC without a sensor bar. A click is A at that place
    void SetMouse(const AuroraWpadPointer& rMouse, uint64_t moved, uint64_t used, uint64_t clicked, bool held) {
        const std::lock_guard lock(mMutex);
        const uint64_t now = SDL_GetTicksNS();
        mMouse = rMouse;
        mMouseTime = moved;
        if (used != 0) {
            mMouseEnd = std::max(mMouseEnd, used + CLICK_KEEP_TIME);
        }
        if (clicked != mClicked) {
            mClicked = clicked;
            // Only the hand of the sensor bar has to move first
            const bool there = mBarTime == 0 || now - mBarTime > 100 * MS || now < mMouseEnd;
            mPressStart = there ? now : now + CLICK_MOVE_TIME;
            mPressEnd = mPressStart + CLICK_TIME;
            mMouseEnd = mPressEnd + CLICK_KEEP_TIME;
        }
        if (held && now < mPressEnd) { // Not a press that began outside of the window
            mPressEnd = std::max(mPressEnd, now + 500 * MS); // Also while the game loads
            mMouseEnd = mPressEnd + CLICK_KEEP_TIME;
        } else if (mPressEnd > now && mPressEnd > mPressStart + CLICK_TIME) {
            mPressEnd = std::max(now, mPressStart + CLICK_TIME);
        }
    }

    aurora::wpad::ChannelSample sample(uint32_t, uint64_t now) override {
        const std::lock_guard lock(mMutex);
        aurora::wpad::ChannelSample result;
        result.core.err = WPAD_ERR_NO_CONTROLLER;
        result.core.dev = WPAD_DEV_NOT_FOUND;
        if (!mConnected || mReports.empty()) {
            return result;
        }

        // The newest report before this time, and the one after it
        const uint64_t time = now > DELAY ? now - DELAY : 0;
        while (mReports.size() > 1 && mReports[1].time <= time) {
            mReports.pop_front();
        }
        const Report& rOld = mReports[0];
        const Report& rNew = mReports[mReports.size() > 1 ? 1 : 0];
        float part = 0.0f;
        if (rNew.time > rOld.time && time > rOld.time) {
            part = static_cast<float>(time - rOld.time) / static_cast<float>(rNew.time - rOld.time);
        }

        s16 raw[3];
        float acc[3];
        for (int i = 0; i < 3; i++) {
            acc[i] = std::clamp(rOld.acc[i] + part * (rNew.acc[i] - rOld.acc[i]), -ACC_MAX, ACC_MAX);
            raw[i] = static_cast<s16>(std::lround(acc[i] * UNIT));
        }

        result.core.err = WPAD_ERR_NONE;
        result.core.dev = WPAD_DEV_CORE;
        result.core.button = static_cast<u16>(rOld.buttons);
        result.core.accX = raw[0];
        result.core.accY = raw[1];
        result.core.accZ = raw[2];

        if (rOld.nunchuk) {
            s16 nunchuk[3];
            for (int i = 0; i < 3; i++) {
                const float next = rNew.nunchuk ? rNew.nunchukAcc[i] : rOld.nunchukAcc[i];
                const float value = rOld.nunchukAcc[i] + part * (next - rOld.nunchukAcc[i]);
                nunchuk[i] = static_cast<s16>(
                    std::lround(std::clamp(value, -NUNCHUK_ACC_MAX, NUNCHUK_ACC_MAX) * NUNCHUK_UNIT));
            }
            result.core.dev = WPAD_DEV_FREESTYLE;
            result.fs.fsAccX = nunchuk[0];
            result.fs.fsAccY = nunchuk[1];
            result.fs.fsAccZ = nunchuk[2];
            result.fs.fsStickX = static_cast<s8>(rOld.stick[0]);
            result.fs.fsStickY = static_cast<s8>(rOld.stick[1]);
        }

        // Aurora would mix up left and right, and does not know the roll
        result.synthesizedPointer = true;
        const float axes[3] = {-acc[0], -acc[2], acc[1]};
        Vec2f pos;
        const bool bar = mPointer.Update(axes, rOld.dots, &pos, &result.distance);
        if (bar) {
            mBarTime = now;
        }
        if (now >= mPressStart && now < mPressEnd) {
            result.core.button |= WPAD_BUTTON_A;
        }
        if (bar && (now >= mMouseEnd || !mMouse.valid)) {
            result.pointer = {pos.x, pos.y, TRUE};
        } else if (mBarTime == 0 || mMouseTime > mBarTime || now < mMouseEnd) {
            result.pointer = mMouse;
            result.precisePointer = true;
        }
        return result;
    }

    // For the test on the console
    bool GetNewest(Report* pReport, Calibration* pCalibration, int* pBattery, int* pNum) {
        const std::lock_guard lock(mMutex);
        *pNum = mNum;
        *pBattery = mBattery;
        *pCalibration = mCalibration;
        if (mReports.empty()) {
            return false;
        }
        *pReport = mReports.back();
        return true;
    }

private:
    // Sends a report. The first byte is its kind
    bool Write(std::vector<uint8_t> data) {
        // Every report to the remote switches the motor
        if (mMotorSent) {
            data[1] |= 1;
        }
        return SDL_hid_write(mpDevice, data.data(), data.size()) >= 0;
    }

    // Reads one report. false if the remote is gone
    bool Read(int wait) {
        mSize = SDL_hid_read_timeout(mpDevice, mData, sizeof(mData), wait);
        if (mSize <= 0) {
            mSize = std::min(mSize, 0);
            return mSize == 0;
        }
        const uint64_t now = SDL_GetTicksNS();
        mHeard = now;
        if ((mData[0] == 0x33 && mSize >= 18) || (mData[0] == 0x37 && mSize >= 22)) {
            const std::lock_guard lock(mMutex);
            // Two reports at once were not made at the same time
            const uint64_t time = mReports.empty() ? now : std::max(now, mReports.back().time + MS);
            Report report = ReadReport(mData, mCalibration, time);
            if (mData[0] == 0x37) {
                if (!mCentered) { // As on the Wii: where the stick is at first is the middle
                    mCentered = true;
                    mCenter[0] = mData[16];
                    mCenter[1] = mData[17];
                }
                ReadNunchuk(mData + 16, mNunchukCalibration, mCenter, &report);
            }
            mReports.push_back(report);
            if (mReports.size() > 64) {
                mReports.pop_front();
            }
            mNum++;
        } else if (mData[0] == 0x20 && mSize >= 7) {
            const std::lock_guard lock(mMutex);
            mBattery = mData[6];
            mExtension = (mData[3] & 2) != 0;
            mStatus = true;
        }
        return true;
    }

    // Waits for a report of a kind
    template <typename Func> bool Wait(int id, Func isRight) {
        const Clock::time_point end = Clock::now() + std::chrono::milliseconds(500);
        while (!mStop && Clock::now() < end) {
            if (!Read(50)) {
                return false;
            }
            if (mSize > 0 && mData[0] == id && isRight()) {
                return true;
            }
        }
        return false;
    }

    // Sends something that the remote confirms
    bool Command(const std::vector<uint8_t>& rData) {
        for (int i = 0; i < 3 && !mStop; i++) {
            if (Write(rData) && Wait(0x22, [&] { return mSize >= 5 && mData[3] == rData[0]; })) {
                return mData[4] == 0;
            }
        }
        return false;
    }

    // Writes to the chips in the remote: the speaker, the camera, or the Nunchuk
    bool WriteRegister(uint32_t address, const std::vector<uint8_t>& rValues) {
        std::vector<uint8_t> data(22);
        data[0] = 0x16;
        data[1] = 0x04;
        data[2] = static_cast<uint8_t>(address >> 16);
        data[3] = static_cast<uint8_t>(address >> 8);
        data[4] = static_cast<uint8_t>(address);
        data[5] = static_cast<uint8_t>(rValues.size());
        std::copy(rValues.begin(), rValues.end(), data.begin() + 6);
        return Command(data);
    }

    // space: 0 for the memory of the remote, 4 for the registers. The Nunchuk is there
    bool ReadMemory(uint8_t space, int address, int size, uint8_t* pValues) {
        const uint8_t block = space != 0 ? 0xA4 : 0x00;
        for (int i = 0; i < 3 && !mStop; i++) {
            if (!Write({0x17, space, block, static_cast<uint8_t>(address >> 8), static_cast<uint8_t>(address), 0x00,
                        static_cast<uint8_t>(size)})) {
                continue;
            }
            // It comes in parts of 16 bytes
            int got = 0;
            while (got < size &&
                   Wait(0x21, [&] { return mSize >= 22 && (mData[4] << 8 | mData[5]) == address + got; })) {
                if ((mData[3] & 0xF) != 0) {
                    return false;
                }
                const int num = std::min((mData[3] >> 4) + 1, size - got);
                std::memcpy(pValues + got, mData + 6, num);
                got += num;
            }
            if (got == size) {
                return true;
            }
        }
        return false;
    }

    // Two copies, behind the calibration. The game asks for them with address 0
    void LoadMiis() {
        const int START = 0x0FCA;
        const int PART = 0xE0;
        for (int i = 0; i < static_cast<int>(sizeof(mMiis)); i += PART) {
            const int size = std::min(PART, static_cast<int>(sizeof(mMiis)) - i);
            if (!ReadMemory(0, START + i, size, mMiis + i)) {
                mMiiState = MIIS_FAILED;
                return;
            }
        }
        mMiiState = MIIS_DONE;
    }

    // Each remote has its own values, in its memory
    bool LoadCalibration() {
        uint8_t values[20] = {};
        Calibration calibration;
        const bool good = ReadMemory(0, 0x16, sizeof(values), values) && ReadCalibration(values, 10, 9, &calibration);
        const std::lock_guard lock(mMutex);
        mCalibration = calibration;
        return good;
    }

    // Lets the Nunchuk send without a code, and finds out whether it is one
    bool StartNunchuk() {
        if (!WriteRegister(0xA400F0, {0x55}) || !WriteRegister(0xA400FB, {0x00})) {
            return false;
        }
        const uint8_t NUNCHUK[] = {0xA4, 0x20, 0x00, 0x00}; // The two bytes before are not always 0
        uint8_t id[6] = {};
        if (!ReadMemory(4, 0x00FA, sizeof(id), id) || std::memcmp(id + 2, NUNCHUK, sizeof(NUNCHUK)) != 0) {
            return false;
        }
        uint8_t values[32] = {};
        Calibration calibration = NUNCHUK_USUAL;
        if (!ReadMemory(4, 0x0020, sizeof(values), values) || !ReadCalibration(values, 16, 14, &calibration)) {
            std::fprintf(stderr, "Nunchuk: no calibration, it uses the usual values\n");
        }
        const std::lock_guard lock(mMutex);
        mNunchukCalibration = calibration;
        mCentered = false;
        return true;
    }

    // The Nunchuk needs a report where the camera gets fewer bytes. The camera has to
    // know
    bool SetCameraMode(uint8_t mode) {
        return WriteRegister(0xB00030, {0x01}) && WriteRegister(0xB00033, {mode}) && WriteRegister(0xB00030, {0x08});
    }

    // After a status the remote sends nothing until it gets this again. The status also
    // comes by itself when a Nunchuk goes in or out
    bool AnswerStatus() {
        mStatus = false;
        const bool plugged = mExtension;
        if (plugged && !mNunchuk) {
            // A plug that is not all the way in yet fails at first
            for (int i = 0; i < 3 && !mStop && mExtension && !mNunchuk; i++) {
                mNunchuk = StartNunchuk();
                const Clock::time_point end = Clock::now() + std::chrono::milliseconds(100);
                while (!mNunchuk && Clock::now() < end) {
                    if (!Read(10)) {
                        return false;
                    }
                }
            }
            if (mNunchuk) {
                SetCameraMode(1);
            }
        } else if (!plugged && mNunchuk) {
            mNunchuk = false;
            SetCameraMode(3);
        }
        return Write({0x12, 0x04, static_cast<uint8_t>(mNunchuk ? 0x37 : 0x33)});
    }

    // The camera, with the settings of the Wii for the middle sensitivity
    bool StartCamera() {
        return Command({0x13, 0x06}) && Command({0x1A, 0x06}) && WriteRegister(0xB00030, {0x01}) &&
               WriteRegister(0xB00000, {0x02, 0x00, 0x00, 0x71, 0x01, 0x00, 0xAA, 0x00, 0x64}) &&
               WriteRegister(0xB0001A, {0x63, 0x03}) && WriteRegister(0xB00033, {0x03}) &&
               WriteRegister(0xB00030, {0x08});
    }

    // Under the lock
    void PackSounds() {
        size_t done = 0;
        for (; mSamples.size() - done >= SOUND_NUM; done += SOUND_NUM) {
            if (mSounds.empty()) {
                mFirstTime = SDL_GetTicksNS();
            }
            auto& rSound = mSounds.emplace_back();
            if (!mTwice) {
                rSound = mTo.WriteAll(&mSamples[done]);
                continue;
            }
            for (int i = 0; i < SOUND_NUM; i += 2) {
                const int high = mTo.Write(mSamples[done + i]);
                rSound[i / 2] = static_cast<uint8_t>(high << 4 | mTo.Write(mSamples[done + i + 1]));
            }
        }
        mSamples.erase(mSamples.begin(), mSamples.begin() + done);
    }

    // The values are the format (4-bit ADPCM), 12000000 / the speed with the low byte first,
    // the volume, and two that nobody has an explanation for. This also sets the speaker back
    // to silence, as the game expects
    bool StartSpeaker(int volume) {
        const uint8_t loud = static_cast<uint8_t>(volume * 0x40 / 127);
        const int speed = 12000000 / mSoundRate;
        return Command({0x14, 0x06}) && Command({0x19, 0x06}) && WriteRegister(0xA20009, {0x01}) &&
               WriteRegister(0xA20001, {0x08}) &&
               WriteRegister(0xA20001, {0x00, 0x00, static_cast<uint8_t>(speed), static_cast<uint8_t>(speed >> 8), loud,
                                        0x0C, 0x0E}) &&
               WriteRegister(0xA20008, {0x01}) && Command({0x19, 0x02});
    }

    // How long the thread may wait for a report, in milliseconds
    int GetWait() const {
        const uint64_t now = SDL_GetTicksNS() + GetLead();
        return mNextSound == 0 ? 20 : mNextSound <= now ? 0 : static_cast<int>(std::min<uint64_t>((mNextSound - now) / MS, 20));
    }

    // How much earlier than needed a report goes out, in nanoseconds. Bluetooth is not always on
    // time
    uint64_t GetLead() const {
        return 1000 * MS * SOUND_NUM / mSoundRate * mSoundLead;
    }

    // Does what SetSpeaker and SetMute asked for, and sends the sound reports that are due
    void UpdateSpeaker() {
        const int change = mSpeakerChange;
        if (change != mSpeakerDone) {
            mSpeakerDone = change;
            mNextSound = 0;
            mMuteSent = false;
            const int volume = mSpeaker;
            if (volume < 0) {
                Command({0x19, 0x06});
                Command({0x14, 0x02});
            } else if (!StartSpeaker(volume) && !mStop) {
                std::fprintf(stderr, "Wii Remote: the speaker does not start, the PC plays its sounds\n");
                mSpeakerFailed = true;
            }
        }
        if (!HasSpeaker()) {
            return;
        }
        if (mMute != mMuteSent) {
            mMuteSent = mMute;
            Write({0x19, static_cast<uint8_t>(mMuteSent ? 0x04 : 0x00)});
        }

        const uint64_t now = SDL_GetTicksNS();
        const uint64_t time = 1000 * MS * SOUND_NUM / mSoundRate; // Of one report
        if (mNextSound != 0 && now > mNextSound) {
            mSoundLate = std::max<uint64_t>(mSoundLate, now - mNextSound);
        }
        if (mNextSound != 0 && now > mNextSound + 50 * MS) {
            mNextSound = now; // Not all of them at once
        }
        for (;;) {
            std::vector<uint8_t> data(2 + PORT_AURORA_SPEAKER_SIZE);
            {
                const std::lock_guard lock(mMutex);
                if (!mSamples.empty() && mSounds.size() <= 1 && now - mSoundTime > 40 * MS) {
                    mSamples.resize(SOUND_NUM); // The end of a sound
                    PackSounds();
                }
                if (mSounds.empty()) {
                    // The next sound waits again
                    mNextSound = mNextSound > now ? mNextSound : 0;
                    return;
                }
                if (mNextSound == 0) {
                    // One more than it sends at once
                    const size_t num = std::max<size_t>(SOUND_WAIT_NUM, mSoundLead + 2);
                    if (mSounds.size() < num && now - mFirstTime < num * time) {
                        return;
                    }
                    mNextSound = now;
                }
                if (mNextSound > now + GetLead()) {
                    return;
                }
                std::copy(mSounds.front().begin(), mSounds.front().end(), data.begin() + 2);
                mSounds.pop_front();
            }
            mNextSound += time;
            data[0] = 0x18;
            data[1] = PORT_AURORA_SPEAKER_SIZE << 3;
            const uint64_t start = SDL_GetTicksNS();
            Write(data);
            mSoundLongest = std::max<uint64_t>(mSoundLongest, SDL_GetTicksNS() - start);
        }
    }

    // Sets up the remote. False if there is none behind the device
    bool Start() {
        // An adapter such as the DolphinBar shows four remotes that may not exist.
        // Only a real one answers
        if (!Write({0x15, 0x00}) || !Wait(0x20, [] { return true; })) {
            return false;
        }
        if (!LoadCalibration()) {
            std::fprintf(stderr, "Wii Remote: no calibration, it uses the usual values\n");
        }
        if (!StartCamera()) {
            std::fprintf(stderr, "Wii Remote: the camera does not start, use the mouse to point\n");
        }
        // Reports without a pause, with buttons, acceleration and camera
        return AnswerStatus() && Wait(mNunchuk ? 0x37 : 0x33, [] { return true; });
    }

    // The thread of the remote
    void Run() {
        mpDevice = SDL_hid_open_path(mPath.c_str());
        if (mpDevice != nullptr) {
            if (Start()) {
                mConnected = true;
                Listen();
                mConnected = false;
                mMotorSent = false;
                if (HasSpeaker()) {
                    Write({0x14, 0x00});
                }
                Write({0x11, 0x00});
            }
            SDL_hid_close(mpDevice);
        }
        mDone = true;
    }

    // Reads reports until the remote is gone or the program lets go of it
    void Listen() {
        uint64_t asked = SDL_GetTicksNS();
        int lamp = -1;
        while (!mStop) {
            if (!Read(GetWait())) {
                return;
            }
            UpdateSpeaker();
            if (mStatus && !AnswerStatus()) {
                return;
            }

            if (mMiiState == MIIS_WANTED) {
                LoadMiis();
            }

            const uint64_t now = SDL_GetTicksNS();
            if (now - mHeard > SILENCE_MAX) {
                return;
            }
            // Also asks a remote that went quiet
            if (now - asked > (now - mHeard > 500 * MS ? 500 * MS : STATUS_INTERVAL)) {
                asked = now;
                if (!Write({0x15, 0x00})) {
                    return;
                }
            }
            const int player = mPlayer;
            const bool motor = mMotor;
            if (player != lamp || motor != mMotorSent) {
                lamp = player;
                mMotorSent = motor;
                if (!Write({0x11, static_cast<uint8_t>(player >= 0 ? 0x10 << player : 0)})) {
                    return;
                }
            }
        }
    }

    const std::string mPath;
    std::atomic<bool> mStop = false;
    std::atomic<bool> mDone = false;
    std::atomic<bool> mConnected = false;
    std::atomic<bool> mMotor = false;
    std::atomic<int> mPlayer = -1;
    std::atomic<int> mSpeaker = -1; // Its volume, below 0 it is off
    std::atomic<int> mSpeakerChange = 0;
    std::atomic<bool> mSpeakerFailed = false;
    std::atomic<bool> mMute = false;

    // The data belongs to the thread, except when it is done
    enum { MIIS_NONE, MIIS_WANTED, MIIS_DONE, MIIS_FAILED };
    std::atomic<int> mMiiState = MIIS_NONE;
    uint8_t mMiis[PORT_AURORA_MII_SIZE];

    // Only for the thread
    SDL_hid_device* mpDevice = nullptr;
    uint8_t mData[64];
    int mSize = 0;
    bool mMotorSent = false;
    bool mMuteSent = false;
    int mSpeakerDone = 0;
    uint64_t mNextSound = 0; // When the next report is due, 0 if nothing plays
    uint64_t mHeard = 0;
    bool mStatus = false;    // Whether one came
    bool mExtension = false; // Whether something is in the plug
    bool mNunchuk = false;   // Whether the reports have a Nunchuk

    std::mutex mMutex;
    Calibration mCalibration;
    Calibration mNunchukCalibration;
    bool mCentered = false;
    int mCenter[2] = {};
    std::deque<Report> mReports;
    std::deque<std::array<uint8_t, PORT_AURORA_SPEAKER_SIZE>> mSounds;
    uint64_t mFirstTime = 0;       // When the first of them was ready
    uint64_t mSoundTime = 0;       // When the game sent the last data
    std::vector<int> mSamples;     // Not enough for a report yet
    bool mTwice = false;           // See SetSpeaker
    SpeakerCode mFrom;             // Only for that
    SpeakerCode mTo;               // What the remote gets
    SpeakerFilter mFilter{SOUND_RATE};
    std::atomic<int> mSoundRate = SOUND_RATE;
    std::atomic<int> mSoundLead = SOUND_LEAD;
    std::atomic<uint64_t> mSoundLate = 0;
    std::atomic<uint64_t> mSoundLongest = 0;
    int mBattery = 0;
    int mNum = 0;
    Pointer mPointer;
    AuroraWpadPointer mMouse = {};
    uint64_t mMouseTime = 0;
    uint64_t mClicked = 0;
    uint64_t mPressStart = 0; // A, from the mouse
    uint64_t mPressEnd = 0;
    uint64_t mMouseEnd = 0; // Until then the mouse points, also with a sensor bar
    uint64_t mBarTime = 0; // When the camera saw the sensor bar

    std::thread mThread; // The last one, because it starts at once
};

/******************************************************************************
 * All remotes
 ******************************************************************************/
class Finder {
public:
    Finder() : mThread([this] { Run(); }) {}

    ~Finder() {
        {
            const std::lock_guard lock(mMutex);
            mStop = true;
        }
        mWake.notify_all();
        mThread.join();
    }

    // Also those that do not answer yet
    std::vector<std::shared_ptr<Remote>> GetRemotes() {
        const std::lock_guard lock(mMutex);
        return mRemotes;
    }

private:
    // The thread that looks for new remotes and lets go of those that are gone
    void Run() {
        std::unique_lock lock(mMutex);
        while (!mStop) {
            lock.unlock();
            std::vector<std::string> paths;
            for (const unsigned short product : PRODUCTS) {
                SDL_hid_device_info* pAll = SDL_hid_enumerate(VENDOR, product);
                for (const SDL_hid_device_info* pInfo = pAll; pInfo != nullptr; pInfo = pInfo->next) {
                    paths.emplace_back(pInfo->path);
                }
                SDL_hid_free_enumeration(pAll);
            }

            // Their threads end outside of the lock
            std::vector<std::shared_ptr<Remote>> done;
            lock.lock();
            std::erase_if(mRemotes, [&](const std::shared_ptr<Remote>& rRemote) {
                if (rRemote->IsDone()) {
                    done.push_back(rRemote);
                }
                return rRemote->IsDone();
            });
            std::erase_if(mKnown, [&](const std::string& rPath) {
                return std::find(paths.begin(), paths.end(), rPath) == paths.end();
            });
            for (const std::string& rPath : paths) {
                if (mKnown.insert(rPath).second) {
                    std::fprintf(stderr, "Wii Remote: Windows has a new one, wait for its answer\n");
                }
                if (std::none_of(mRemotes.begin(), mRemotes.end(),
                                 [&](const auto& rRemote) { return rRemote->GetPath() == rPath; })) {
                    mRemotes.push_back(std::make_shared<Remote>(rPath));
                }
            }
            lock.unlock();
            done.clear();
            lock.lock();
            mWake.wait_for(lock, std::chrono::seconds(2), [this] { return mStop; });
        }
    }

    std::mutex mMutex;
    std::condition_variable mWake;
    bool mStop = false;
    std::vector<std::shared_ptr<Remote>> mRemotes;
    std::set<std::string> mKnown; // Paths that the terminal has a line about
    std::thread mThread; // The last one, because it starts at once
};

std::unique_ptr<Finder> spFinder;
std::array<std::shared_ptr<Remote>, REMOTE_MAX> sPlayers;

// Two programs cannot use one remote
const wchar_t* const GAME_NAME = L"Local\\WiiSportsNativeGame";

// Whether another program of ours has the remotes
bool IsGameRunning() {
    const HANDLE game = OpenMutexW(SYNCHRONIZE, FALSE, GAME_NAME);
    if (game != nullptr) {
        CloseHandle(game);
    }
    return game != nullptr;
}

// The first free place is for a new remote
void AssignPlayers() {
    for (int i = 0; i < REMOTE_MAX; i++) {
        if (sPlayers[i] != nullptr && !sPlayers[i]->IsConnected()) {
            std::fprintf(stderr, "Wii Remote %d is gone\n", i + 1);
            sPlayers[i].reset();
            aurora::wpad::set_channel_provider(i, nullptr);
        }
    }
    for (const std::shared_ptr<Remote>& rRemote : spFinder->GetRemotes()) {
        if (!rRemote->IsConnected() || std::find(sPlayers.begin(), sPlayers.end(), rRemote) != sPlayers.end()) {
            continue;
        }
        const auto place = std::find(sPlayers.begin(), sPlayers.end(), nullptr);
        if (place != sPlayers.end()) {
            const int player = static_cast<int>(place - sPlayers.begin());
            *place = rRemote;
            rRemote->SetPlayer(player);
            aurora::wpad::set_channel_provider(player, rRemote);
            std::fprintf(stderr, "Wii Remote %d is connected\n", player + 1);
        }
    }
}

// For the terminal. pText needs room for all names
const char* GetButtonNames(unsigned int buttons, char* pText) {
    static const struct {
        unsigned int bit;
        const char* pName;
    } NAMES[] = {{0x0800, "A"},     {0x0400, "B"},    {0x0200, "1"},     {0x0100, "2"},
                 {0x0010, "+"},     {0x1000, "-"},    {0x8000, "Home"},  {0x0008, "Up"},
                 {0x0004, "Down"},  {0x0001, "Left"}, {0x0002, "Right"}, {0x4000, "C"},     {0x2000, "Z"}};
    pText[0] = '\0';
    for (const auto& rName : NAMES) {
        if (buttons & rName.bit) {
            std::strcat(pText, rName.pName);
            std::strcat(pText, " ");
        }
    }
    return pText;
}

// The last click in the window. A touchpad presses and releases between two pictures, and
// nobody would see that. So the release waits until A was down for CLICK_TIME
std::atomic<uint64_t> sClicked = 0;
std::atomic<SDL_FPoint> sClickPlace = SDL_FPoint{};
std::mutex sReleaseMutex;
std::optional<SDL_Event> sRelease;

// SDL calls this for each event, before anybody else sees it. False takes the event away
bool SDLCALL FilterMouse(void*, SDL_Event* pEvent) {
    if ((pEvent->type != SDL_EVENT_MOUSE_BUTTON_DOWN && pEvent->type != SDL_EVENT_MOUSE_BUTTON_UP) ||
        pEvent->button.button != SDL_BUTTON_LEFT) {
        return true;
    }
    const uint64_t now = SDL_GetTicksNS();
    const std::lock_guard lock(sReleaseMutex);
    if (pEvent->type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
        sRelease.reset(); // The new click has its own
        sClickPlace = SDL_FPoint{pEvent->button.x, pEvent->button.y};
        sClicked = now;
    } else if (now - sClicked < CLICK_TIME) {
        sRelease = *pEvent;
        return false;
    }
    return true;
}

// Sends the release that FilterMouse kept, and hides an arrow that does not move
void UpdateMouse() {
    static bool filtered = false;
    if (!filtered) {
        SDL_SetEventFilter(FilterMouse, nullptr);
        filtered = true;
    }
    std::optional<SDL_Event> release;
    {
        const std::lock_guard lock(sReleaseMutex);
        if (sRelease && SDL_GetTicksNS() - sClicked >= CLICK_TIME) {
            release = sRelease;
            sRelease.reset();
        }
    }
    if (release) {
        SDL_PushEvent(&*release);
    }

    static SDL_FPoint old = {-1.0f, -1.0f};
    static uint64_t moved = 0;
    static bool hidden = false;
    SDL_FPoint place;
    SDL_GetMouseState(&place.x, &place.y);
    const uint64_t now = SDL_GetTicksNS();
    if (place.x != old.x || place.y != old.y) {
        old = place;
        moved = now;
    }
    const bool hide = now - moved >= MOUSE_HIDE_TIME;
    if (hide != hidden) {
        hidden = hide;
        hide ? SDL_HideCursor() : SDL_ShowCursor();
    }
}

} // namespace

void PortRemoteAssign() {
    if (spFinder != nullptr) {
        AssignPlayers();
    }
}

PortRemoteState PortRemoteGet(int player) {
    PortRemoteState state = {};
    Report report;
    Calibration calibration;
    int num;
    if (sPlayers[player] != nullptr && sPlayers[player]->GetNewest(&report, &calibration, &state.battery, &num)) {
        const aurora::wpad::ChannelSample sample = sPlayers[player]->sample(player, SDL_GetTicksNS());
        state.connected = true;
        state.buttons = report.buttons;
        state.pointer = sample.pointer.valid && !sample.precisePointer;
        state.x = sample.pointer.x;
        state.y = sample.pointer.y;
    }
    return state;
}

void PortRemoteUpdate() {
    UpdateMouse();
    if (spFinder == nullptr) {
        return;
    }
    AssignPlayers();

    if (sPlayers[0] != nullptr) {
        static SDL_FPoint old = {-1.0f, -1.0f};
        static uint64_t moved = 0;
        static SDL_FPoint start = {-1.0f, -1.0f}; // Where it was the last time it was in use
        static uint64_t used = 0;
        SDL_FPoint mouse;
        const bool held = (SDL_GetMouseState(&mouse.x, &mouse.y) & SDL_BUTTON_LMASK) != 0;
        AuroraWpadPointer pointer = {};
        // A click counts at its place, also if the mouse is gone from the window by now
        const uint64_t clicked = sClicked;
        const bool inside = SDL_GetMouseFocus() != nullptr;
        if (!inside) {
            mouse = sClickPlace;
        }
        if (inside || (clicked != 0 && SDL_GetTicksNS() - clicked < CLICK_KEEP_TIME)) {
            pointer = aurora::wpad::detail::map_window_pointer(mouse, aurora::window::get_window_size());
            if (mouse.x != old.x || mouse.y != old.y) {
                old = mouse;
                moved = SDL_GetTicksNS();
            }
            if (std::hypot(mouse.x - start.x, mouse.y - start.y) >= MOUSE_MOVE) {
                used = start.x < 0.0f ? 0 : SDL_GetTicksNS();
                start = mouse;
            }
        }
        sPlayers[0]->SetMouse(pointer, moved, used, clicked, held);
    }
}

void PortRemoteStop() {
    for (int i = 0; i < REMOTE_MAX; i++) {
        if (sPlayers[i] != nullptr) {
            aurora::wpad::set_channel_provider(i, nullptr);
            sPlayers[i].reset();
        }
    }
    spFinder.reset();
}

void PortRemoteEnd() {
    if (spFinder != nullptr) {
        PortRemoteStop();
        PortPairDisconnect();
    }
}

extern "C" {

void PortAuroraOpenRemotes(int barBelow) {
    Pointer::sBarBelow = barBelow != 0;
    if (spFinder == nullptr) {
        CreateMutexW(nullptr, FALSE, GAME_NAME); // Until the program ends
        spFinder = std::make_unique<Finder>();
        PortPairDisconnectAtEnd();
    }
}

int PortAuroraSetMotor(int player, int on) {
    if (player < 0 || player >= REMOTE_MAX || sPlayers[player] == nullptr) {
        return 0;
    }
    sPlayers[player]->SetMotor(on != 0);
    return 1;
}

int PortAuroraSetSpeaker(int player, int volume) {
    return player >= 0 && player < REMOTE_MAX && sPlayers[player] != nullptr && sPlayers[player]->IsConnected() &&
           sPlayers[player]->SetSpeaker(volume);
}

void PortAuroraMuteSpeaker(int player, int on) {
    if (player >= 0 && player < REMOTE_MAX && sPlayers[player] != nullptr) {
        sPlayers[player]->SetMute(on != 0);
    }
}

int PortAuroraHasSpeaker(int player) {
    return player >= 0 && player < REMOTE_MAX && sPlayers[player] != nullptr && sPlayers[player]->IsConnected() &&
           sPlayers[player]->HasSpeaker();
}

int PortAuroraPlaySpeaker(int player, const short* samples) {
    return PortAuroraHasSpeaker(player) && sPlayers[player]->Play(samples);
}

int PortAuroraReadMiis(int player, void* data) {
    if (player < 0 || player >= REMOTE_MAX || sPlayers[player] == nullptr || !sPlayers[player]->IsConnected()) {
        return -1;
    }
    return sPlayers[player]->ReadMiis(static_cast<uint8_t*>(data));
}

int PortAuroraWaitRemotes(const char* path, unsigned long parent) {
    const auto say = [](const char* pWord) {
        std::printf("%s\n", pWord);
        std::fflush(stdout);
    };
    const HANDLE program = OpenProcess(SYNCHRONIZE, FALSE, parent);
    if (program == nullptr) {
        return 0;
    }
    // The other program sets the first one to get the Miis, and the second one to
    // start the game, which then uses the same remotes
    const HANDLE copy = CreateEventW(nullptr, FALSE, FALSE, L"Local\\WiiSportsNativeCopyMiis");
    const HANDLE keep = CreateEventW(nullptr, TRUE, FALSE, L"Local\\WiiSportsNativeKeepRemotes");

    spFinder = std::make_unique<Finder>();
    PortPairDisconnectAtEnd();
    std::atomic<bool> done = false;
    std::thread pairing([&] {
        PortPairRemotes([&] { return done.load(); },
                        [&](PortPairStep step, unsigned long) {
                            say(step == PortPairStep::NoBluetooth ? "no-bluetooth"
                                : step == PortPairStep::Found     ? "found"
                                : step == PortPairStep::Again     ? "again"
                                : step == PortPairStep::Search    ? "search"
                                                                  : "paired");
                        });
    });

    uint8_t data[PORT_AURORA_MII_SIZE];
    bool connected = false;
    int tries = 0; // Not 0 while it reads
    const HANDLE handles[] = {program, keep, copy};
    for (;;) {
        const DWORD event = WaitForMultipleObjects(3, handles, FALSE, 20);
        if (event == WAIT_OBJECT_0) {
            break;
        }
        if (event == WAIT_OBJECT_0 + 1 || IsGameRunning()) {
            // Without the end of the connection. The search has to end by itself
            PortRemoteStop();
            say("game");
            done = true;
            pairing.join();
            std::_Exit(0);
        }
        if (event == WAIT_OBJECT_0 + 2) {
            tries = 3;
        }

        AssignPlayers();
        const auto place = std::find_if(sPlayers.begin(), sPlayers.end(), [](const auto& rRemote) { return rRemote != nullptr; });
        if (connected != (place != sPlayers.end())) {
            connected = !connected;
            say(connected ? "connected" : "gone");
        }
        if (tries == 0) {
            continue;
        }
        const int result = connected ? PortAuroraReadMiis(static_cast<int>(place - sPlayers.begin()), data) : -1;
        if (result == 1) {
            bool written = false;
            if (std::FILE* pFile = std::fopen(path, "wb")) {
                written = std::fwrite(data, 1, sizeof(data), pFile) == sizeof(data);
                written = std::fclose(pFile) == 0 && written;
            }
            tries = 0;
            say(written ? "done" : "failed");
        } else if (result < 0 && (--tries == 0 || !connected)) {
            tries = 0;
            say("failed");
        }
    }
    done = true;
    pairing.join(); // Up to 4 seconds, if it searches
    PortRemoteEnd();
    return 1;
}

int PortAuroraTestSpeaker(void) {
    std::printf("Looking for a Wii Remote for 60 seconds. Press a button on the remote.\n");
    std::fflush(stdout);
    PortAuroraOpenRemotes(0);
    const Clock::time_point start = Clock::now();
    while (sPlayers[0] == nullptr && Clock::now() - start < std::chrono::seconds(60)) {
        SDL_Delay(20);
        AssignPlayers();
    }
    const std::shared_ptr<Remote> remote = sPlayers[0];
    if (remote == nullptr) {
        std::printf("No Wii Remote answered.\n");
        PortRemoteStop();
        return 0;
    }
    std::printf("Hold the remote to your ear. The same four notes play three times.\n\n");
    std::fflush(stdout);
    SDL_Delay(3000);

    // The first one is how the owner chose 3000 with four reports ahead, among 2000 to 6000.
    // The game uses the second one
    const struct {
        int rate;
        int lead;
        bool twice;
    } TESTS[] = {{SOUND_RATE, SOUND_LEAD, true}, {SOUND_RATE, SOUND_LEAD, false}, {3400, SOUND_LEAD, false}};
    const float NOTES[] = {523.3f, 659.3f, 784.0f, 1046.5f};
    for (int number = 0; number < static_cast<int>(std::size(TESTS)) && remote->IsConnected(); number++) {
        std::printf("Number %d: %d samples per second, %s ...", number + 1, TESTS[number].rate,
                    TESTS[number].twice ? "as before" : "less noise");
        std::fflush(stdout);
        remote->SetSpeaker(89, TESTS[number].rate, TESTS[number].lead, TESTS[number].twice);
        SDL_Delay(500);
        Report report;
        Calibration calibration;
        int battery;
        int before = 0;
        int after = 0;
        remote->GetNewest(&report, &calibration, &battery, &before);
        const uint64_t begin = SDL_GetTicksNS();

        double angle = 0.0;
        const int LENGTH = SOUND_RATE_GAME / 2; // Of one note
        for (int i = 0; i < LENGTH * 4 && remote->IsConnected();) {
            short samples[SOUND_NUM];
            for (int j = 0; j < SOUND_NUM; j++, i++) {
                const int place = i % LENGTH;
                const double loud = std::min({place / 100.0, (LENGTH - place) / 1000.0, 1.0});
                angle += 2.0 * 3.14159265 * NOTES[std::min(i / LENGTH, 3)] / SOUND_RATE_GAME;
                samples[j] = static_cast<short>(std::sin(angle) * loud * 12000.0);
            }
            while (!remote->Play(samples) && remote->IsConnected()) {
                SDL_Delay(2);
            }
        }
        while (remote->IsPlaying() && remote->IsConnected()) {
            SDL_Delay(2);
        }
        const double seconds = static_cast<double>(SDL_GetTicksNS() - begin) / (1000 * MS);
        remote->GetNewest(&report, &calibration, &battery, &after);
        double late;
        double longest;
        remote->GetSoundTimes(&late, &longest);
        std::printf(" %.2f s instead of 2.00, latest %.0f ms, longest %.0f ms, %.0f reports per second back\n", seconds,
                    late, longest, (after - before) / seconds);
        std::fflush(stdout);
        SDL_Delay(1200);
    }
    remote->SetSpeaker(-1);
    SDL_Delay(200);
    PortRemoteEnd();
    std::printf("\nWhich one was the clearest, and which one sounded best?\n");
    return 1;
}

int PortAuroraTestRemote(int seconds, int barBelow) {
    std::printf("Looking for Wii Remotes for %d seconds. Press a button on the remote.\n", seconds);
    PortAuroraOpenRemotes(barBelow);

    bool found = false;
    std::array<int, REMOTE_MAX> nums = {};
    const Clock::time_point start = Clock::now();
    for (int tick = 0; Clock::now() - start < std::chrono::seconds(seconds); tick++) {
        SDL_Delay(5);
        AssignPlayers();
        for (int i = 0; i < REMOTE_MAX; i++) {
            Report report;
            Calibration calibration;
            int battery;
            int num;
            if (sPlayers[i] == nullptr || !sPlayers[i]->GetNewest(&report, &calibration, &battery, &num)) {
                continue;
            }
            // As often as Aurora asks, because the pointer counts on it
            const aurora::wpad::ChannelSample sample = sPlayers[i]->sample(i, SDL_GetTicksNS());
            if (!found) {
                found = true;
                std::printf("0 G: %d %d %d, 1 G: %d %d %d, battery %d of 200\n", calibration.zero[0],
                            calibration.zero[1], calibration.zero[2], calibration.one[0], calibration.one[1],
                            calibration.one[2], battery);
                std::printf("B rumbles. On a table with the buttons up, y is -1.00 and the others are 0.\n");
            }
            sPlayers[i]->SetMotor((report.buttons & 0x0400) != 0);

            if (tick % 50 == 0) {
                char text[64];
                int dots = 0;
                for (const Dot& rDot : report.dots) {
                    dots += rDot.valid;
                }
                std::printf("%d: %3d reports, x %5.2f y %5.2f z %5.2f G, %d dots, ", i + 1, num - nums[i],
                            -sample.core.accX / UNIT, -sample.core.accZ / UNIT, sample.core.accY / UNIT, dots);
                if (sample.pointer.valid) {
                    std::printf("pointer %5.2f %5.2f, ", sample.pointer.x, sample.pointer.y);
                } else {
                    std::printf("no pointer,          ");
                }
                std::printf("%s\n", GetButtonNames(report.buttons, text));
                if (sample.core.dev == WPAD_DEV_FREESTYLE) {
                    std::printf("   Nunchuk:     x %5.2f y %5.2f z %5.2f G, stick %4d %4d\n",
                                -sample.fs.fsAccX / NUNCHUK_UNIT, -sample.fs.fsAccZ / NUNCHUK_UNIT,
                                sample.fs.fsAccY / NUNCHUK_UNIT, sample.fs.fsStickX, sample.fs.fsStickY);
                }
                std::fflush(stdout);
                nums[i] = num;
            }
        }
    }
    PortRemoteStop();
    if (!found) {
        std::printf("No Wii Remote answered.\n");
    }
    return found;
}

} // extern "C"
