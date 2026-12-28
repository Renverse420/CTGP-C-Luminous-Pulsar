#ifndef _PUL_CUPORGANIZER_
#define _PUL_CUPORGANIZER_
#include <kamek.hpp>
#include <MarioKartWii/UI/Page/Menu/Menu.hpp>
#include <MarioKartWii/UI/Ctrl/PushButton.hpp>
#include <core/rvl/gx/GXStruct.hpp>
#include <UI/UI.hpp>

namespace Pulsar {
namespace UI {

/*
    The cup/course organizer (2026-12-16), after CTGP Revolution's: the player's own cups for the CT Layout's Custom (CustomLayout). The CT
    Layout popup's Edit Custom opens it, in the offline menus only: the cup select goes to it as to a page after it, and it goes back there.

    Left, a cup and its 4 places, right all the pack's tracks by name; the ones already in a cup are blue. The cursor is on one side:
    - the cup: up and down go through the places (and the Back button), left and right through the cups, up to an empty one after the last.
      A goes to the list to pick the place's track, X or - empties the place, START or + opens the popup to start from another layout, B saves
      and leaves
    - the list: up and down go through the tracks, left and right turn the page, L and R (+ on a Wii Remote) go to another letter. A puts the
      track in the place, then the next empty place gets one (a track that was already there is only replaced, and the cursor goes back to it);
      X or - takes the track out of every cup; B goes back to the cup
    Held directions repeat faster and faster. With the pointer everything can be clicked, the arrows too; a clicked place is the one the next
    track goes to.

    It is made of the course select's buttons (the list's arrows too, with a triangle: the user's request for Beta 99) and the cup select's arrows (the
    cup's) and hint text, which every menu with a cup select has
*/
class CupOrganizer : public Pages::MenuInteractable {
public:
    static const PulPageId id = PULPAGE_CUPORGANIZER;
    static const u32 slotCount = 4;
    static const u32 rowCount = 9;
    static const u32 arrowCount = 4; //previous and next cup, the list's previous and next page
    static const u32 helpCount = 4;

    CupOrganizer();
    void OnInit() override;
    void OnActivate() override;
    void AfterControlUpdate() override;
    int GetActivePlayerBitfield() const override;
    int GetPlayerBitfield() const override;
    ManipulatorManager& GetManipulatorManager() override;
    UIControl* CreateExternalControl(u32 id) override;
    UIControl* CreateControl(u32 id) override;
    void SetButtonHandlers(PushButton& button) override;

    static bool IsSection(SectionId id); //the sections that have it, if they have a cup select

    //the track finder's list (TrackFinder) is made and works as this one
    static const GX::ColorS10 noFill;
    static const GX::ColorS10 arrowFill; //the list's arrows, always: red as a track in a cup is blue (the user's request for Beta 99)
    static void SetFill(PushButton& button, const GX::ColorS10& color);
    static wchar_t GetLetter(u16 track); //its name's first one
    static bool IsRepeated(s32 framesHeld, s32 slow, s32 fast); //a held direction
    void SetPopupUp(bool isUp); //the CT Layout popup over it, which has its own title, bottom bar and back button
    void OnLayoutChanged(); //by the popup

private:
    void OnButtonClick(PushButton& button, u32 hudSlotId);
    void OnButtonSelect(PushButton& button, u32 hudSlotId) {}
    void OnButtonDeselect(PushButton& button, u32 hudSlotId) {}
    void OnBackButtonClick(PushButton& button, u32 hudSlotId);
    void OnBackPress(u32 hudSlotId);
    void OnSwitchPress(u32 hudSlotId);
    void OnPlusPress(u32 hudSlotId);
    void OnDirectionPress(u32 hudSlotId) {} //HandleDirections does it: with a handler for them, the game doesn't move the cursor itself

    void HandleDirections();
    void HandleShoulders();
    void MoveInCup(s32 direction);
    void ChangeCup(s32 direction);
    void MoveInList(s32 direction);
    void TurnPage(s32 direction);
    void GoToLetter(s32 direction);
    void GoToList();
    void GoToCup();
    void PutTrack(u32 idx);
    void Back(float delay);
    void Close(float delay);
    void MarkChanged();

    void ShowCup();
    void ShowSlotColors();
    void ShowList();
    void ShowHelp();
    void ShowListFrom(s32 newTop, u32 newRow); //with the cursor on that row

    bool HasPointer() const;
    s32 GetCursorSlot() const; //the place or the list's row the cursor is on, -1 for none
    s32 GetCursorRow() const;
    u32 GetPlace() const { return this->cup * 4 + this->slot; }
    u32 GetShownCupCount() const; //the cups left and right go through
    s32 GetListCount() const;
    s32 GetShownRowCount() const;
    void MoveCursor(PushButton& button); //unless the pointer has it

    PushButton slots[slotCount];
    PushButton rows[rowCount];
    PushButton arrows[arrowCount];
    LayoutUIControl cupIcon;
    LayoutUIControl help[helpCount];
    u32 helpBmgs[helpCount]; //the texts they show
    PtmfHolder_2A<CupOrganizer, void, PushButton&, u32> onBackButtonClickHandler;
    PtmfHolder_1A<CupOrganizer, void, u32> onSwitchPressHandler;
    PtmfHolder_1A<CupOrganizer, void, u32> onDirectionPressHandler;

    u32 cup;
    u32 slot; //the place the next track goes to
    s32 top; //the list's first track shown, by its place in the alphabetical order
    u32 row; //the list's row the cursor is or was on
    bool isInList;
    bool isPopupUp;
    bool isClosing;
    bool isChanged; //since the page opened
    u32 framesToSave; //the cups are saved a moment after the last change, and when the page closes; 0 when there is nothing to save
    bool wereBarsHidden[3]; //title, bottom bar, back button, before the popup
};

}//namespace UI
}//namespace Pulsar
#endif
