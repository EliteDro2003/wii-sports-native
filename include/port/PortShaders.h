#ifndef PORT_SHADERS_H
#define PORT_SHADERS_H
#include <types.h>

/**
 * @brief Which shaders the PC makes first, see src/port/PortShaders.cpp
 */

/**
 * @brief Makes the shaders of a sport before the others
 * @details For the moment when the player picks it. The menus until the sport
 * starts leave some time.
 *
 * @param sport RPSysSceneCreator::ESportID. Others do nothing
 */
void PortShaderPickSport(s32 sport);

/**
 * @brief The same for a scene, if it belongs to a sport
 *
 * @param scene RPSysSceneCreator::ESceneID
 */
void PortShaderPickScene(s32 scene);

/**
 * @brief Says which scene is drawn from now on
 * @details The shader cache remembers which sport uses a shader.
 *
 * @param scene RPSysSceneCreator::ESceneID
 */
void PortShaderStartScene(s32 scene);

#endif
