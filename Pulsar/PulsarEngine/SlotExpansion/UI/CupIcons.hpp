#ifndef _PUL_CUPICONS_
#define _PUL_CUPICONS_
#include <kamek.hpp>
#include <MarioKartWii/UI/Ctrl/UIControl.hpp>

/*
The cup icons that aren't in the pack's menus (UIAssets.szs): Binaries/CupIcons.pul, which a track update can bring (Tracks/TrackUpdate.hpp). It has the icons that were changed since,
and those of new cups. In the memory of the section while a page with cups is there: nothing without the file, which most packs don't have.
*/
namespace Pulsar {
namespace UI {
namespace CupIcons {

static const u32 firstBattleCup = 0x8000; //a battle cup's number in the file: this and its number in the list

void Load(); //from the OnInit of a page that shows cups: into its section's heap
void Release(); //that page's OnDispose
bool Set(LayoutUIControl& control, u32 cup, const char* const* panes, u32 paneCount); //false: the file has none for the cup, and nothing has changed

}//namespace CupIcons
}//namespace UI
}//namespace Pulsar
#endif
