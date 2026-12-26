#ifndef _PUL_EXPBATTLECUPSELECT_
#define _PUL_EXPBATTLECUPSELECT_
#include <kamek.hpp>
#include <MarioKartWii/UI/Page/Menu/BattleCupSelect.hpp>
#include <MarioKartWii/UI/Ctrl/SheetSelect.hpp>
#include <SlotExpansion/BattleArenas.hpp>

namespace Pulsar {
namespace UI {

/*
The battle cup select with as many cups as the pack has (SlotExpansion/BattleArenas.hpp), 4 of them in one row. The game's cup control (CtrlMenuBattleCupSelectCup) makes 2 cup
buttons, children 0 and 1, then its cup movie, child 2: this page has the other 2, which the control gets as children 3 and 4
(AddExtraCupButtons). With more than 4 cups the race cup select's arrows at both ends go through them, one at a time. Cup ids are the buttons' ids, the cups' numbers among those
shown, which the page keeps as curCupId; the stage select reads it for its arenas (BattleArenas::shownPlaces) and its 2 cup icons (SetStageCups).
*/
class ExpBattleCupSelect : public Pages::BattleCupSelect {
public:
    static const u32 cupButtonCount = 4; //in the row
    ExpBattleCupSelect();
    static PushButton& GetCupButton(CtrlMenuBattleCupSelectCup& cups, u32 idx); //the row's button idx
    void AddExtraCupButtons(u32 localPlayerBitfield, u32 r8);
    void SetCupButtons(); //the cups from firstCup on; with fewer than 4 the rest of the row is hidden
    s32 GetColumn(u32 shownCup) const; //of a cup in the row, -1: the arrows have moved it out
    void OnInit() override;
    void OnDispose() override;
    UIControl* CreateControl(u32 controlId) override;
    void OnMoviesActivate(u32 r4) override; //none: no arena previews, as in the race menus

    u32 firstCup; //the row's first one

private:
    void OnRightArrowSelect(SheetSelectControl& control, u32 hudSlotId);
    void OnLeftArrowSelect(SheetSelectControl& control, u32 hudSlotId);
    void OnArrowSelect(s32 direction);

    PushButton extraCupButtons[cupButtonCount - 2]; //the control's children 3 and 4: its cupButtons array has 2, and child 2 is its movie
    SheetSelectControl arrows;
    PtmfHolder_2A<ExpBattleCupSelect, void, SheetSelectControl&, u32> onRightArrowSelectHandler;
    PtmfHolder_2A<ExpBattleCupSelect, void, SheetSelectControl&, u32> onLeftArrowSelectHandler;
};

}//namespace UI
}//namespace Pulsar

#endif
