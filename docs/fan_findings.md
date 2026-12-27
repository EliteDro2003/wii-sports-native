# Wii Sports unused content, leftovers and bugs

Things in Wii Sports that a player was never meant to see, or would not notice: leftovers of the developers, hidden inputs, unused content and bugs. They come from the decompilation and from work on this port. Add to this page whenever something turns up.

"Code" means that somebody read it in the source of the decompiled game. "Seen" means that the native version showed it. Most entries are not tested on a Wii. English names of Japanese text are our translations.

## Left by the developers

| What | Where | Known from |
| --- | --- | --- |
| **Bowling has a complete debug menu.** It lists the normal game, all three training games, a "demo camera editor", the stage, the number of players, the hand of each player, "always a split" and "always clear / always strike". The menu is on the disc, but the game itself never opens it. The native version does with `--debug-menu` | [RPBowScene.cpp](../src/Pack/RPSports/RPBowScene/RPBowScene.cpp) | Seen |
| **The demo camera editor** plays the camera flights of Bowling over the pins of Power Throws, to check them. It never ends, and it has no buttons, so it cannot edit anything by itself. Only the debug menu starts it. In the native version its four lines of text stand in the wrong order, from bottom to top | [RPBowSequenceEditor.h](../include/Pack/RPSports/RPBowScene/RPBowSequenceEditor.h) | Seen |
| **The debug menu can win for you.** With "always clear / always strike" every throw clears the stage of a training game, also when the ball hits a barrier | RPBowScene.cpp | Seen, in Spin Control |
| **The debug menu was not made for an American Wii.** Its text is Japanese, and the system font of a US console has only Western letters. It probably shows wrong letters there, as the native version did at first | RPBowScene.cpp, [ut_RomFont.cpp](../src/nw4r/ut/ut_RomFont.cpp) | Code |
| **The training stages carry the time when somebody saved them.** The file of Spin Control says "Wed Sep 06 09:33:50 2006", the one of Picking Up Spares "Wed Sep 06 09:48:23 2006", 15 minutes later. That is ten weeks before the game came out in North America | `GateChallengeData.bin` and `TrialData.bin` on the disc | Read from the disc |
| **Working titles.** The debug menu calls Power Throws "Nagitaoshi" (mowing down), Spin Control "Gate Challenge" and Picking Up Spares "Trial" | RPBowScene.cpp | Code |
| **Four polite players.** A debug text of Bowling greets the players with a different Japanese form of address each: "1P-san, 2P-sama, 3P-kun, 4P-chan" | [RPBowDirector.cpp](../src/Pack/RPSports/RPBowScene/RPBowDirector.cpp) | Code |
| **A warning sound for the developers is on the disc.** Its name is "KeikokuForDebug" (warning for debug). All five sports list it in their sound files, and no known code plays it | `rp_Bow_sound.brsar` and others, [names](../include/Pack/RPAudio/archive/rp_Bow_sound.h) | Code |
| **Sounds that nobody can hear.** The sounds for the logo (`SE_LOGO_01`) and for the pause (`SE_PAUSE_01`) are on the disc with the volume 0. The title screen also asks for a sound when you press A and B, but the sounds `KEY_AB_pri_A` and `KEY_AB_pri_B` have no sound in them | [RPSportsLytTitle.cpp](../src/Pack/RPSports/RPSportsCommon/RPSportsLytTitle.cpp), the sound files on the disc | Code and disc |
| The sound code of Wii Sports still has the settings of Wii Play. It sets the memory for effects for the "Party Pack", and the first one is for the "Sports Pack" | [RPSndAudioMgr.cpp](../src/Pack/RPAudio/RPSndAudioMgr.cpp) | Code |
| **Four Golf holes are on the disc, and nothing in the game selects them:** `E3`, `survey`, `angle` and `fc18`. Each has its map and its models. `E3` is as large as a normal hole, so it may be the one from the trade show in 2006. The names of the other two sound like tests. Nobody here has opened them yet, and we have not looked up whether others know them | [RPGolConfig.cpp](../src/Pack/RPSports/RPGolScene/RPGolConfig.cpp), `glf_course_*.carc` on the disc | Code and disc |
| Golf still has a debug mode of its own that shows the name of the course as text | [RPGolSequenceDebug.cpp](../src/Pack/RPSports/RPGolScene/RPGolSequenceDebug.cpp) | Code |
| The library for the game's text and graphics has a crash screen that prints an error over the picture | `src/nw4r/db` | Code |
| Power Throws and Spin Control can print the points that count for the fitness test ("score for the physical test") | RPBowDirector.cpp | Code |

## Hidden inputs

| Input | Effect | Known from |
| --- | --- | --- |
| Title screen, first controller: A, Up, 2, Down, B, 1, 1, B, Left, A, Right | Shows when the game was built | Code |
| Tennis: any controller holds 2 while a match starts to load | The match is on the training court | Code |
| Tennis, a match of four CPU characters: A, B or the D-pad | The camera can be moved | Code |
| Bowling: hold a direction of the D-pad while the game starts | Another color for the ball | Code |
| Golf: hold 2 while a normal game starts | Hides the displays | Code |
| Boxing: hold 1 at the start, after beating the champion | Special gloves | Code |
| Bowling, last stage of Power Throws: roll the ball to the end on top of a wall | All pins fall. For this, the game makes the tops of the pins bigger for the collision, until they push each other over | Code |

[code_map.md](code_map.md#hidden-features) links the source file of each one.

## Easy to miss

| What | Where | Known from |
| --- | --- | --- |
| **One fitness result in ten fools you.** The screen first shows a wrong age, usually 10 to 15 years too low or too high. Then the number tips over and falls off the screen, and your true age drops into its place | [RPSportsPhysicalGraph.cpp](../src/Pack/RPSports/RPSportsCommon/RPSportsPhysicalGraph.cpp) | Seen, when forced |
| **Dodging counts for nothing below 31 points.** In the fitness test its scale runs from 30 to 80 points. A round of 36 good and 26 bad points gave a score of 0 | [RPBoxMain.cpp](../src/Pack/RPSports/RPBoxScene/RPBoxMain.cpp) | Seen |
| **The first fitness test always has the same three events:** Hitting Home Runs, Picking Up Spares and Returning Balls. Only their order is random. Later tests pick from the training games that you have played, but not the ones of the last test. If nothing fits, the first three come back | [RPSportsPhysicalMgr.cpp](../src/Pack/RPSports/RPSportsCommon/RPSportsPhysicalMgr.cpp) | First test seen, the rest is code |

## Never shown

| What | Where | Known from |
| --- | --- | --- |
| **The audience of Boxing can boo, but never does.** It should 18 to 27 seconds after the last punch: ten seconds, then a random wait. A test is the wrong way round, so the counter never gets past 1. The sound is in the list of the disc as "Yaji" (heckling) | [RPBoxDirector.cpp](../src/Pack/RPSports/RPBoxScene/RPBoxDirector.cpp) | Code |
| Boxers have states that they never reach: "tired" with hanging arms, and a block with both arms crossed | [RPBoxBoxer.h](../include/Pack/RPSports/RPBoxScene/RPBoxBoxer.h) | Code |
| One of the Baseball training games creates a result screen and never shows it | [RPBsbSequenceUchiwake.h](../include/Pack/RPSports/RPBsbScene/RPBsbSequenceUchiwake.h) | Code |
| Baseball training counts a best distance and a longest series, and shows neither | RPBsbSequenceHomerun.h, RPBsbSequenceRenzoku.h | Code |
| **Under the picture there is a hidden strip where the game paints the light for the Miis.** It draws small shaded balls there and reads the light of faces, clothes and hands from them. The TV never shows these lines | [eggLightTextureManager.cpp](../src/egg/gfxe/eggLightTextureManager.cpp) | Seen, in a test of the native version |
| Tennis has a text above two player icons that never appears | [RPTnsLytText.h](../include/Pack/RPSports/RPTnsScene/RPTnsLytText.h) | Code |
| The CPU boxers have a step out of the way that they never use | [RPBoxCtrlCpu.cpp](../src/Pack/RPSports/RPBoxScene/RPBoxCtrlCpu.cpp) | Code |

## Bugs of the original

| What happens | Where |
| --- | --- |
| **Curveballs and screwballs in Baseball do not curve as much as intended.** The extra curve only starts after a time that is set to "never" | [RPBsbCtrl.cpp](../src/Pack/RPSports/RPBsbScene/RPBsbCtrl.cpp) |
| **Baseball, Hitting Home Runs: hit a ball far to the right with a right-handed batter, and the camera flies through your Mii.** It goes behind the home plate, opposite to the ball, and nobody checks that the batter stands there. You see the back of the head and the bat from very close | [RPBsbCamera.cpp](../src/Pack/RPSports/RPBsbScene/RPBsbCamera.cpp), seen in the native version |
| The CPU batter looks at the wrong statistics when it guesses your pitch. It nearly never expects a screwball | RPBsbCtrl.cpp |
| Uppercuts and hooks in Boxing arrive about one frame too early, because they start with the speed of a jab | [RPBoxPunch.cpp](../src/Pack/RPSports/RPBoxScene/RPBoxPunch.cpp) |
| Boxing: if the motion of one controller cannot be used for a moment, that hand of a left-handed player takes the tilt of the other hand | [RPBoxCtrl.cpp](../src/Pack/RPSports/RPBoxScene/RPBoxCtrl.cpp) |
| The second flash of a strong punch in a boxing match is always yellow. It should be blue or red | [RPBoxEffect.cpp](../src/Pack/RPSports/RPBoxScene/RPBoxEffect.cpp) |
| Golf: when the ball falls into water, the error of the CPU depends on a loop counter that happens to be left in the processor | [RPGolClubManager.cpp](../src/Pack/RPSports/RPGolScene/RPGolClubManager.cpp) |
| Golf: in 16:9 the picture behind the selection of a course sits a little too far to the right. A thin black strip shows at the left edge, less than one percent of the width. Old TVs cut that part off. Seen in the PC version, the numbers are from the disc | `glfSelectCourse_00.brlyt` on the disc |
| Bowling: the push that a spinning ball gives a pin depends on where the ball is on the lane | [RPBowCollisionLane.cpp](../src/Pack/RPSports/RPBowScene/RPBowCollisionLane.cpp) |
| Bowling: a throw without any twist at all, which a hand hardly manages, adds unset memory to the speed and spin of the ball. In the PC version it curved into the gutter until this was fixed. Not tried on a Wii | [RPUtlModelRigid.cpp](../src/Pack/RPUtility/RPUtlModelRigid.cpp) |
| **Bowling, Baseball and Tennis ask for a chorus effect and never get it.** The effect needs about 39,000 bytes, and Wii Sports sets 1,024 aside. The game even has an error text for this ("createFxChorus FAILED!!!"), but it goes to a log that no player sees. Only the reverb is there. Wii Play would have had enough. Seen in Bowling, the other two are from the code | [RPBowScene.cpp](../src/Pack/RPSports/RPBowScene/RPBowScene.cpp), RPSndAudioMgr.cpp |
| Power Throws: one material of the ball return asks for a second texture coordinate that it never makes. The Wii quietly takes the first one. The PC version stopped here until this was handled the same way | `ball_conveyer_alpha_mat` on the disc |
| Bowling training: between the greeting of the player and the pins, the room is black for a moment. The game switches the room one frame before the camera | Seen in Power Throws |
| Bowling: the error sound plays when you turn too far to the left, but not to the right | [RPBowCtrl.cpp](../src/Pack/RPSports/RPBowScene/RPBowCtrl.cpp) |
| Bowling training: the pins on the lanes next to yours are 0.76 units beside their obstacles in every second stage | [RPBowSequenceChallenge.cpp](../src/Pack/RPSports/RPBowScene/RPBowSequenceChallenge.cpp) |
| Even the hidden debug menu has a bug: turned down far enough, the number of the last stage never comes back | RPBowScene.cpp |
| Fitness: some tests of the last two months can be missing in the graph, from the fifth test on | [RPSportsPhysicalGraph.cpp](../src/Pack/RPSports/RPSportsCommon/RPSportsPhysicalGraph.cpp) |
| Tennis: the swing sound of a CPU player can play twice at a fast ball | [RPTnsSwing.cpp](../src/Pack/RPSports/RPTnsScene/RPTnsSwing.cpp) |
| A percent sign in the name of a Mii is read as a command for the text in one of the menus | [RPSportsLytMenuFrame.cpp](../src/Pack/RPSports/RPSportsCommon/RPSportsLytMenuFrame.cpp) |

Search for `@bug` in `src/Pack` for the rest. There are 72.

## What others have already published

Looked up on 2026-12-25 with web searches. The Cutting Room Floor blocks automated readers, so its pages were only seen as excerpts. Read them before you call anything new.

- **Known:** the debug menu of Bowling, with its camera editor and the names "Gate Challenge" and "Trial" ([The Cutting Room Floor](https://tcrf.net/Wii_Sports/Unused_Code)). Fans open it with cheat codes. Also known: the training court, the colors of the ball, the special gloves, Golf without displays and the strike with 91 pins.
- **Perhaps known:** the display of the build time, the "tired" boxers and the points of the fitness test.
- **No earlier source found:** the audience that never boos, the curveballs, the mistake of the CPU batter, the missing chorus, the percent sign, the reason why all 91 pins fall, the camera in a Tennis match of CPU players, the times in the stage files and the four forms of address. That does not prove that nobody knows them.

## Ideas to show

- Film the debug menu of Bowling and its camera editor. Start the game with `--debug-menu` and open Bowling or one of its training games. The camera editor needs a training game
- Play the hidden inputs, and film the pins that fall by themselves in Power Throws
- Turn the test in Boxing around and let the audience boo
- Look through the messages and pictures on the disc for ones that the game never uses
