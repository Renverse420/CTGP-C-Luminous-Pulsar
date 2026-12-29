#ifndef _PUL_WIDEHUD_
#define _PUL_WIDEHUD_
#include <kamek.hpp>

namespace Pulsar {
namespace UI {

//how much wider or taller the picture is than the game's own: 1 on a console and in Dolphin. In the native version (WiiCompiled) one of them is more on a
//screen that isn't 16:9
float GetScreenWidthFactor();
float GetScreenHeightFactor();

bool IsHUDAtEdges(); //the setting HUD Position

//what a part of the race HUD is: how much closer to the edges it can go than the game has it (WideHUD.cpp has a line for each)
enum HUDPart {
    HUDPART_GAME, //the game's own, and what stands with them
    HUDPART_MAP, //the map and the racers on it
    HUDPART_MESSAGE, //a line of text at the bottom
    HUDPART_LIVE_GAP, //Live Gap, a replay's speed
    HUDPART_INPUT, //the input display
    HUDPART_BATTLE_TOTAL, //the red and the blue team's points
    HUDPART_SPEEDO_CLASSIC,
    HUDPART_SPEEDO_PULSAR, //Pulsar Left and Right
    HUDPART_SPEEDO_KAZUKI,
    HUDPART_RANK_OVER_SPEEDO, //the race position with Pulsar Left under it
    HUDPART_INPUT_OVER_SPEEDO, //the input display with Pulsar Left under it
    HUDPART_COUNT
};
//for the parts of the race HUD that place themselves: how far one goes out from the place it would have on a 16:9 screen
float GetHUDShiftX(float x, HUDPart part = HUDPART_GAME);
float GetHUDShiftY(float y, HUDPart part = HUDPART_GAME);
//another number each time that has changed: with another shape of the window, or the setting
u32 GetHUDShiftCount();

}//namespace UI
}//namespace Pulsar
#endif
