#ifndef _PUL_WIDEHUD_
#define _PUL_WIDEHUD_
#include <kamek.hpp>

namespace Pulsar {
namespace UI {

//how much wider or taller the picture is than the game's own: 1 on a console and in Dolphin. In the native version (WiiCompiled) one of them is more on a
//screen that isn't 16:9
float GetScreenWidthFactor();
float GetScreenHeightFactor();

//for the parts of the race HUD that place themselves: how far one goes out from the place it would have on a 16:9 screen
float GetHUDShiftX(float x);
float GetHUDShiftY(float y);
//another number each time that has changed: with another shape of the window, or the setting
u32 GetHUDShiftCount();

}//namespace UI
}//namespace Pulsar
#endif
