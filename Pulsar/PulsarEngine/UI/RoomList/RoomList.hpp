#ifndef _PUL_ROOMLIST_
#define _PUL_ROOMLIST_
#include <kamek.hpp>
#include <MarioKartWii/UI/Page/Menu/Menu.hpp>
#include <MarioKartWii/UI/Ctrl/PushButton.hpp>
#include <UI/UI.hpp>
#include <Network/WorldwideRooms.hpp>

namespace Pulsar {
namespace UI {

/*
The worldwide rooms of the mode just picked (since Beta 179), when there is more than one: between the page with the modes (ExpWFCModeSel) and the game's search
(Pages::GlobeSearch). The first row is any room, as it always was; then the rooms, the fullest first: the host, the players, the host's VR or BR, and what they do. Six at a
time; down on the last row goes on. The line at the bottom says what happens with the row the cursor is on. The list is asked for again every few seconds, and the cursor
stays on its room. A row's layout is the pack's own, button/ctrl/PULRoomRow (.claude/tools/packconfig/rooms_page.py); without it there is no list, and the search begins at once
*/
class RoomList : public Pages::MenuInteractable {
public:
    static const PulPageId id = PULPAGE_ROOMLIST;
    static const s32 rowCount = 7; //any, and six rooms

    static bool HasFiles(); //the rows' layouts: not with a player's own older UIAssets.szs (My Stuff), nor with a new CodeR.pul alone in an older pack. Then there is no list
    static bool IsAvailable(); //this section has the page
    static bool IsWorthIt(Network::WorldwideRooms::Kind kind); //there is something to choose from

    RoomList();
    void OnInit() override;
    void OnActivate() override;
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
    void OnDirectionPress(u32 hudSlotId) {} //HandleDirections does it: with a handler for them, the game doesn't move the cursor itself

    void HandleDirections();
    void Move(s32 distance);
    void Refresh();
    void ShowRows();
    void ShowBottomText();
    s32 GetCursorRow() const; //-1: on none
    void Close(PageId next, u32 animDirection, float delay);

    PushButton rows[rowCount];
    PtmfHolder_2A<RoomList, void, PushButton&, u32> onBackButtonClickHandler;
    PtmfHolder_1A<RoomList, void, u32> onDirectionPressHandler;
    Network::WorldwideRooms::Room rooms[Network::WorldwideRooms::MAX_ROOMS];
    s32 count;
    s32 top; //the first room shown, under "any"
    s32 current; //the one the cursor is or was on, -1: any
    u32 answer; //the list's answer that is shown
    u32 bottomFor; //what the line at the bottom is about
    bool isClosing;
};

}//namespace UI
}//namespace Pulsar
#endif
