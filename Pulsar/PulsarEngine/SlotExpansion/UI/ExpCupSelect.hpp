#ifndef _PULSARCUPSELECT_
#define _PULSARCUPSELECT_
#include <kamek.hpp>
#include <MarioKartWii/UI/Page/Menu/CupSelect.hpp>
#include <MarioKartWii/UI/Ctrl/SheetSelect.hpp>
#include <MarioKartWii/Input/ControllerHolder.hpp>
#include <Settings/Settings.hpp>
#include <SlotExpansion/CupsConfig.hpp>

namespace Pulsar {
namespace UI {

//player 1's controller, which works the cup select and the pages it opens; nullptr if there is none
const Input::RealControllerHolder* GetMenuController();
//a GameCube controller or a Classic Controller; a Wii Remote (with a Nunchuk or not) has no L and R, it uses -
bool HasLAndR(const Input::RealControllerHolder& holder);

class ExpCupSelect : public Pages::CupSelect {
public:
    static const u32 cupButtonCount = CupsConfig::cupButtonCount; //5 columns of 2

    ExpCupSelect();
    static void UpdateCupData(PulsarCupId id, LayoutUIControl& control, bool isPlayers = false); //isPlayers: one of the player's own cups, whichever layout is on (CupOrganizer)
    //The cup buttons in screen order, column after column, top then bottom: ctrlMenuCupSelectCup's 8 children (CtrlMenuCupSelectCup::Load),
    //then the 2 this page adds after the control's movie, child 8 (AddExtraCupButtons)
    static PushButton& GetCupButton(CtrlMenuCupSelectCup& cups, u32 idx);
    //the cups from lastSelectedCup at its button; buttons past the cup count (a small pack or layout) are hidden and skipped
    static void SetCupButtons(CtrlMenuCupSelectCup& cups, u32 playerBitfield);
    //cup idx's place in the 5 columns, relative to its parent; the course select's cup strip uses it too (ExpCourseSelect)
    static void PlaceInCupGrid(UIControl& control, u32 idx);
    //the brctr variant for cup idx past its 8, the strip's icons too: the 4th column's, so the 5th slides in and out with the right half
    static const char* GetExtraCupVariant(u32 idx);
    void AddExtraCupButtons(u32 localPlayerBitfield, u32 r8); //from CtrlMenuCupSelectCup::Load: 2 more cup buttons, then all 10 placed
    void OnInit() override;
    void OnDispose() override;
    void OnActivate() override;
    void BeforeEntranceAnimations() override;
    void BeforeExitAnimations() override;
    void AfterControlUpdate() override;
    UIControl* CreateControl(u32 controlId) override;
    void OnMoviesActivate(u32 r4) override;
    void OnStartPress(u32 hudSlotId) override;

    //The CT order popup (CTOrderPopup) over this page: while it is up, this page's title, bottom bar, back button and random hint are
    //hidden, its own would cover them badly
    void SetCTOrderPopupUp(bool isUp);
    void ShowNewLayout(); //the cups of the order just picked, from lastSelectedCup; the cursor goes to it once the popup is gone
    void OpenCupOrganizer() { this->isOrganizerWanted = true; } //once the popup is gone too
    void OpenTrackFinder() { this->isFinderWanted = true; }

    //The track finder (TrackFinder) over this page: everything of this one is hidden while it is up
    void SetFinderUp(bool isUp);
    void ShowTrack(u16 track); //its cup, and once the finder is gone its page, with the cursor on it

private:
    void OnRightArrowSelect(SheetSelectControl& control, u32 hudSlotId);
    void OnLeftArrowSelect(SheetSelectControl& control, u32 hudSlotId);
    void OnArrowSelect(s32 direction);
    void OnSwitchPress(u32 hudSlotId);
    bool CanOpenLayer() const; //this page is the one up and idle, and there are CTs (not in battles)
    void OnBackPress(u32 hudSlotId);
    void UpdateArrows(); //hidden when all the cups fit on the page
    void SlideModels(); //the characters go out and come in with the page
    void PlaceCTOrderHint(); //under the character with 1 player, else under randomControl

    PtmfHolder_2A<ExpCupSelect, void, SheetSelectControl&, u32> onRightArrowSelectHandler;
    PtmfHolder_2A<ExpCupSelect, void, SheetSelectControl&, u32> onLeftArrowSelectHandler;
    PtmfHolder_1A<ExpCupSelect, void, u32> onSwitchPressHandler;
    PushButton extraCupButtons[cupButtonCount - 8]; //children 9 and 10 of ctrlMenuCupSelectCup: its cupButtons array has 8
    SheetSelectControl arrows;
    LayoutUIControl randomControl;
    LayoutUIControl ctOrderHint; //under the character (PlaceCTOrderHint): L+R, or - on a Wii Remote, for the CT order popup
    LayoutUIControl finderHint; //a line under it: X, on the controllers that have it for the track finder
    u32 ctOrderHintBmg; //the text it shows, 0 before AfterControlUpdate sets it
    float ctOrderHintRandomX; //its place a line under randomControl, for more than 1 player
    float ctOrderHintRandomY;
    PulsarId randomizedId;
    bool isCTOrderPopupUp;
    bool hasNewLayout;
    bool isOrganizerWanted;
    bool isFinderWanted;
    bool isFinderUp;
    s32 foundRow; //the track to go to in the cup shown, -1: none
    static const u32 maxHiddenCount = 48;
    bool wereControlsHidden[maxHiddenCount]; //this page's, before the finder
    bool wereBarsHidden[3]; //title, bottom bar, back button, before the popup
};

}//namespace UI
}//namespace Pulsar

#endif