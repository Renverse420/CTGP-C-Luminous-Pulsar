#ifndef _PUL_TRACKFINDER_
#define _PUL_TRACKFINDER_
#include <kamek.hpp>
#include <MarioKartWii/UI/Page/Menu/Menu.hpp>
#include <MarioKartWii/UI/Ctrl/PushButton.hpp>
#include <UI/UI.hpp>

namespace Pulsar {
namespace UI {

/*
    The track finder (2026-12-27): all the tracks the cups show, by name, 18 at a time in two columns. A goes to the track in its cup, B back to the cups.
    Up and down go through the tracks, left and right to the other column and to the next page, L and R (+ on a Wii Remote) to another letter; the
    pointer can click everything. It opens over the cup select, whose controls are hidden as long as it is up, with X (GameCube, Classic Controller) or
    from the CT Layout popup, also in the online vote: there it closes a moment before the time runs out, as that popup does. Its look and its list are
    the cup organizer's
*/
class TrackFinder : public Pages::MenuInteractable {
public:
    static const PulPageId id = PULPAGE_TRACKFINDER;
    static const s32 rowCount = 9; //in each column
    static const s32 buttonCount = 2 * rowCount;
    static const u32 arrowCount = 2; //the page before and the next one

    TrackFinder();
    void OnInit() override;
    void OnDispose() override;
    void OnActivate() override;
    void OnDeactivate() override;
    void BeforeControlUpdate() override;
    void AfterControlUpdate() override;
    int GetActivePlayerBitfield() const override;
    int GetPlayerBitfield() const override;
    ManipulatorManager& GetManipulatorManager() override;
    UIControl* CreateExternalControl(u32 id) override;
    UIControl* CreateControl(u32 id) override;
    void SetButtonHandlers(PushButton& button) override;

private:
    void OnButtonClick(PushButton& button, u32 hudSlotId);
    void OnButtonSelect(PushButton& button, u32 hudSlotId) {}
    void OnButtonDeselect(PushButton& button, u32 hudSlotId) {}
    void OnBackButtonClick(PushButton& button, u32 hudSlotId);
    void OnBackPress(u32 hudSlotId);
    void OnPlusPress(u32 hudSlotId);
    void OnDirectionPress(u32 hudSlotId) {} //HandleDirections does it: with a handler for them, the game doesn't move the cursor itself

    void HandleDirections();
    void HandleShoulders();
    void Move(s32 distance);
    void GoToLetter(s32 direction);
    void ShowPage(s32 top);
    void GoTo(s32 track);
    void ShowBottomText();
    void Close(u32 animDirection, float delay);

    PushButton buttons[buttonCount]; //the first column, then the second
    PushButton arrows[arrowCount];
    PtmfHolder_2A<TrackFinder, void, PushButton&, u32> onBackButtonClickHandler;
    PtmfHolder_1A<TrackFinder, void, u32> onDirectionPressHandler;
    u16* tracks; //the tracks shown, by name
    s32 trackCount;
    s32 top; //the first one on the page
    s32 current; //the one the cursor is or was on
    u32 bottomBmg;
    bool isClosing;
};

}//namespace UI
}//namespace Pulsar
#endif
