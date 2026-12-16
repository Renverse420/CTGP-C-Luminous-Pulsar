#ifndef _PUL_EVENTTABLE_
#define _PUL_EVENTTABLE_
#include <kamek.hpp>
#include <MarioKartWii/UI/Page/Menu/Menu.hpp>
#include <MarioKartWii/UI/Ctrl/PushButton.hpp>
#include <MarioKartWii/Race/RaceData.hpp>
#include <UI/UI.hpp>

namespace Pulsar {
namespace UI {

/*
    The Event Table: everyone's points in the friend room GP so far, opened from the room's member list before each race (the VR page,
    "Check Members": ExpVR) with Z on a GameCube controller or - on a Wii Remote or Classic Controller, as another pack has it. A row per
    player, best first: the place, the Mii's face, the name, the points of each block of 4 races (1-4, 5-8...: the one being played so
    far) and the total; this console's players' rows are orange. Up to 10 players the rows are the race results' height, more make them
    smaller. With Extended Teams, each player's row takes their team's color (this console's keep their checker and border, in the team's
    colors), and a section under the players gives each team's place, name, block points and total (its members' sums; a block is "-"
    when a member's is), best first.
    With more blocks than columns the first column takes the oldest ones. B, Back, Z or - close it, and it closes itself just before the
    vote's timer ends, which the VR page below handles.

    The totals are the ones the game sends with each player's SELECT packet (sumPoints), the same on every console. The blocks come from
    what this console saw: after each race, every player's points before and after it (RecordRace, from the GP leaderboards, where the
    game adds the race's points); a block this console didn't see (it joined the room mid GP) shows "-".

    The header and the rows are UIAssets' control/ctrl/EventTableRow.brctr and control/blyt/EventTableRow.brlyt, made for this page (no
    animations) in the race results' style (Race.szs' position_12players.brlyt): everything in et_null, location adjusted (flags 0x07)
    so that in 16:9 the row keeps its 4:3 shape. Pictures: plate_top and plate_bot (a white glass, ht_squareWhite_00.tpl tinted by
    their vertex colors), local (this console's orange plate: tt_pattern_chek_bokashi_32x32.tpl, C0 255,100,0 and C1 255,180,0, as
    the race's select_base) and border (black, around it), hilite (the white line along the top), shade (the shadow below), and in
    icon_null the Mii's face chara_icon and its black silhouette chara_icon_sha (SetMiiPane). Text boxes rank, name (left aligned),
    b0-b3 and total, in kart_kanji_font (the font outlines them in black; their color fills them). The page places, sizes, colors and
    shows them; its texts are the asset BMG's BMG_EVENT_TABLE_* (UI.hpp).
*/
class EventTablePage : public Pages::MenuInteractable {
public:
    static const PulPageId id = PULPAGE_EVENTTABLE;
    static const u32 maxPlayers = 12;
    static const u32 maxColumns = 4; //blocks of races shown; more are merged into the first column
    static const u32 maxTeams = 6; //Extended Teams' teams (TEAM_COUNT)

    EventTablePage();
    void OnInit() override;
    void OnActivate() override;
    void OnDeactivate() override;
    void BeforeControlUpdate() override;
    int GetActivePlayerBitfield() const override;
    int GetPlayerBitfield() const override;
    ManipulatorManager& GetManipulatorManager() override;
    UIControl* CreateExternalControl(u32 id) override;
    UIControl* CreateControl(u32 id) override;
    void SetButtonHandlers(PushButton& button) override;

    static bool IsAvailable(); //a friend room's vote, with this page and the SELECT data
    static bool IsTogglePressed(); //Z (GameCube controller) or - (Wii Remote, Classic Controller), just pressed by a local player
    static u32 GetHintBmg(); //"Press Z/- for Event Table", for player 1's controller
    static bool IsClosingSoon(); //the vote's timer is about to end: the table doesn't open, or closes

    //The game's points: RecordRace after RacedataScenario::UpdatePoints (the GP leaderboards, Race/CommonRace.cpp), OnRaceSetUp when the
    //vote sets up the next race (SELECTStageMgr::PrepareRace's hook)
    static void RecordRace(const RacedataScenario& scenario);
    static void OnRaceSetUp();

private:
    void OnBackPress(u32 hudSlotId);
    void OnBackButtonClick(PushButton& button, u32 hudSlotId);
    void OnButtonClick(PushButton& button, u32 hudSlotId) {}
    void OnButtonSelect(PushButton& button, u32 hudSlotId) {}
    void OnButtonDeselect(PushButton& button, u32 hudSlotId) {}
    void Close(u32 animDirection, float delay);
    void Fill();
    void LoadRow(LayoutUIControl& row); //an EventTableRow control

    LayoutUIControl header; //the blocks' races and "Total"
    LayoutUIControl rows[maxPlayers];
    LayoutUIControl teamHeader; //Extended Teams: the teams' section under the players, its header as the top one
    LayoutUIControl teamRows[maxTeams];
    PtmfHolder_2A<EventTablePage, void, PushButton&, u32> onBackButtonClickHandler;
    bool isClosing;
    u32 framesToRefresh; //the SELECT packets keep coming: the table is filled again now and then
};

}//namespace UI
}//namespace Pulsar
#endif
