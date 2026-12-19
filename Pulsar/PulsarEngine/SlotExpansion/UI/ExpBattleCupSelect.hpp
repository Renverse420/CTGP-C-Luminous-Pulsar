#ifndef _PUL_EXPBATTLECUPSELECT_
#define _PUL_EXPBATTLECUPSELECT_
#include <kamek.hpp>
#include <MarioKartWii/UI/Page/Menu/BattleCupSelect.hpp>
#include <SlotExpansion/BattleArenas.hpp>

namespace Pulsar {
namespace UI {

/*
The battle cup select with 4 cups (SlotExpansion/BattleArenas.hpp). The game's cup control (CtrlMenuBattleCupSelectCup) makes 2 cup
buttons, children 0 and 1, then its cup movie, child 2: this page has the other 2, which the control gets as children 3 and 4
(AddExtraCupButtons). All 4 are placed in one row, as a row of the race cup select. Cup ids are the buttons' ids, 0 to 3, which the
page keeps as curCupId; the stage select reads it for its arenas (BattleArenas::cupPlaces) and its 2 cup icons (SetStageCups).
*/
class ExpBattleCupSelect : public Pages::BattleCupSelect {
public:
    static const u32 cupButtonCount = BattleArenas::cupCount;
    ExpBattleCupSelect() {}
    static PushButton& GetCupButton(CtrlMenuBattleCupSelectCup& cups, u32 idx); //cup idx's button
    void AddExtraCupButtons(u32 localPlayerBitfield, u32 r8);
    void OnMoviesActivate(u32 r4) override; //none: no arena previews, as in the race menus

    PushButton extraCupButtons[cupButtonCount - 2]; //the control's children 3 and 4: its cupButtons array has 2, and child 2 is its movie
};

}//namespace UI
}//namespace Pulsar

#endif
