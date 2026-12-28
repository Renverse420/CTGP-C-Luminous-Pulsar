#ifndef _PUL_REPLAYSPEED_
#define _PUL_REPLAYSPEED_
#include <kamek.hpp>

namespace Input { class Controller; }

namespace Pulsar {

//the first player's own, also while a ghost is watched: the ghost's takes its place then, and the player's waits behind it. nullptr: none
const Input::Controller* GetPlayersController();
bool IsReplay(); //a ghost is being watched
bool IsReplayRunning(); //and it drives: not before the start, after the finish or while the pause menu is up
u32 GetReplaySteps(); //how many steps the race goes on in this frame: 0, 1 or 2
void StepRace(); //them (Network/RaceReporting.cpp has the game's call)

}//namespace Pulsar
#endif
