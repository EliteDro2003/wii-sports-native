#include <port/PortShaders.h>

#include <Pack/RPSystem/RPSysSceneCreator.h>

#include <port/PortAurora.h>

/**
 * Aurora makes the shaders that it knows in the background, which takes a while
 * with an empty cache. A sport that starts sooner stops for each shader that is
 * not ready. So the menus come first, and then the sport that the player picks.
 */

namespace {

// Bits in the shader cache and in the starter list. Never give one a new meaning
const u32 GROUP_MENU = 1 << 0;
const int GROUP_SPORT_SHIFT = 1; // By ESportID

// -1 for menus
int GetSport(s32 scene) {
    switch (scene) {
    case RPSysSceneCreator::ESceneID_RPBsbScene:
        return RPSysSceneCreator::ESportID_Bsb;
    case RPSysSceneCreator::ESceneID_RPTnsScene:
        return RPSysSceneCreator::ESportID_Tns;
    case RPSysSceneCreator::ESceneID_RPGolScene:
    case RPSysSceneCreator::ESceneID_RPGolCourseSelectScene:
        return RPSysSceneCreator::ESportID_Gol;
    case RPSysSceneCreator::ESceneID_RPBoxScene:
        return RPSysSceneCreator::ESportID_Box;
    case RPSysSceneCreator::ESceneID_RPBowScene:
        return RPSysSceneCreator::ESportID_Bow;
    default:
        return -1;
    }
}

} // namespace

void PortShaderPickSport(s32 sport) {
    if (sport >= 0 && sport < RPSysSceneCreator::ESportID_Max) {
        PortAuroraShadersFirst(GROUP_MENU | 1 << (GROUP_SPORT_SHIFT + sport));
    }
}

void PortShaderPickScene(s32 scene) {
    PortShaderPickSport(GetSport(scene));
}

void PortShaderStartScene(s32 scene) {
    const int sport = GetSport(scene);
    PortAuroraShadersUsedBy(sport < 0 ? GROUP_MENU
                                      : 1 << (GROUP_SPORT_SHIFT + sport));
    if (sport < 0) {
        static bool sFirst = true;
        if (sFirst) {
            sFirst = false;
            PortAuroraShadersFirst(GROUP_MENU);
        }
    } else {
        // Other ways lead here too, such as the fitness test
        PortShaderPickSport(sport);
    }
}
