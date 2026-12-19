#ifndef _PUL_MODEBUBBLE_
#define _PUL_MODEBUBBLE_
#include <kamek.hpp>
#include <MarioKartWii/UI/Ctrl/UIControl.hpp>

namespace Pulsar {
namespace UI {

/*"MODE: MOGI" and such, a red pill that flashes: a copy of the globe's message bubble (UIAssets' control/ctrl/PULModeBubble, which is
globe/CommentWindow's brctr, variant "Comment", with its layout and textures). Three of them: under the friend room's start message (ExpGlobe),
in the friend room's bottom right corner, all the time (ExpFroom), and above that one, a Direct Join room's "SERVER: CONNECTED" and such*/
namespace ModeBubble {

//the pill's panes reach this far under and over the control's position, at scale 1
const float bottom = 39.0f;
const float top = 31.0f;

void Load(LayoutUIControl& bubble); //hidden, without the brctr's animation groups, and without the middle piece (the one with the tail)
u32 GetBmg(u8 hostGameMode); //its text for a Game Mode (HostGameMode)
float Shape(LayoutUIControl& bubble, u32 bmgId); //sets the text and makes the pill as wide as it; returns the pill's width at scale 1
void Flash(LayoutUIControl& bubble, u32 frame); //the fill goes from bright red (frame 0) to dark red and back every 40 frames

}//namespace ModeBubble
}//namespace UI
}//namespace Pulsar
#endif
