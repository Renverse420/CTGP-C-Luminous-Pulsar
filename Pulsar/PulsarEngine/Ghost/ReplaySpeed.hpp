#ifndef _PUL_REPLAYSPEED_
#define _PUL_REPLAYSPEED_
#include <kamek.hpp>

namespace Input { class Controller; }
namespace Pages { class RaceMenu; }

namespace Pulsar {

//the first player's own, also while a ghost is watched: the ghost's takes its place then, and the player's waits behind it. nullptr: none
const Input::Controller* GetPlayersController();
bool IsReplay(); //a ghost is being watched
void StepRace(); //a frame of a race: 0, 1 or 2 steps of it (Network/RaceReporting.cpp has the game's call)

namespace UI {
//one more control for the pause menu of a replay: the line that says the speed's buttons, at the bottom right. InitControlGroup comes first
bool HasReplayHint(const Pages::RaceMenu& page);
void AddReplayHint(Pages::RaceMenu& page, u32 index);
}//namespace UI

}//namespace Pulsar
#endif
