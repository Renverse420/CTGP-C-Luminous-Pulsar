#ifndef _EXT_TEAMSELECT_HPP_
#define _EXT_TEAMSELECT_HPP_

#include <MarioKartWii/UI/Page/Menu/Menu.hpp>
#include <MarioKartWii/UI/Ctrl/CtrlRace/CtrlRaceResult.hpp>
#include <UI/UI.hpp>
#include <UI/ToggleControls.hpp>
#include <UI/ExtendedTeamSelect/ExtendedTeamManager.hpp>
#include <UI/ExtendedTeamSelect/TeamColorList.hpp>
#include <core/rvl/gx/GXStruct.hpp>

namespace Pulsar {
namespace UI {

//a team's color in the game's number font (ExtendedTeamBattle.cpp): the red and blue teams use its red and blue fonts (messages 1900
//and 1901: the number in intToPass[0]), the other colors a copy of the blue font's picture sheets recolored for them. One copy per
//team for a whole race (2026-12-14: it was one per control), shared by every control showing that team's points: the battle point
//counters with their +1/-1 and the team totals
struct TeamNumbers {
    u8* image; //the copy (96 KB, after this struct in the same block of the race's MEM2 heap)
    u32 size;
    ExtendedTeamID team; //whose color it gets
    bool isRecolored; //at the first message shown with it
    GX::TexObj texObjs[3];
};
static const u32 BMG_RED_NUMBER = 1900;
static const u32 BMG_BLUE_NUMBER = 1901;
//while a race loads (its heap takes no allocations later): the race's copy for a team, made for the first control that asks; nullptr
//for red, blue, no team, or no room. keepFree: none is made if the race's heap would have less than that left (the HUD's team totals)
TeamNumbers* GetTeamNumbers(ExtendedTeamID team, const LayoutUIControl& control, u32 keepFree = 0);
//after each message in the blue number font: the control's glyphs on the team's copy (recolored the first time); false if it can't
bool ShowTeamNumbers(LayoutUIControl& control, TeamNumbers* numbers, ExtendedTeamID team);
//a new race (Racedata::InitRace): the last race's copies of the item rings' colors are gone with its heap (ExtendedTeamBattle.cpp)
void ForgetItemRingColors();
//the same for the fake item boxes' and the explosions' colors (ExtendedTeamItemColors.cpp)
void ForgetItemColors();

class ExtendedTeamSelect : public Pages::MenuInteractable {
public:
    static const PulPageId id = PULPAGE_EXTENDEDTEAMSELECT;

    ExtendedTeamSelect();

    void OnInit() override;
    void BeforeEntranceAnimations() override;
    void BeforeExitAnimations() override;
    void BeforeControlUpdate() override;
    void AfterControlUpdate() override;
    void OnResume() override;

    int GetActivePlayerBitfield() const override;
    int GetPlayerBitfield() const override;
    ManipulatorManager &GetManipulatorManager() override;
    UIControl *CreateExternalControl(u32 id) override;
    UIControl *CreateControl(u32 id) override;

    void OnBackPress(u32 hudSlotId);
    void OnFrontPress(u32 hudSlotId) {}
    void OnDisconnectClick(u32 hudSlotId) {}

    void OnBackButtonClick(PushButton &button, u32 hudSlotId);

    void OnStartRaceClick(PushButton &button, u32 hudSlotId);
    void OnStartRaceSelect(PushButton &button, u32 hudSlotId) {}

    void OnArrowClick(PushButton &button, u32 hudSlotId);
    void OnArrowSelect(PushButton &button, u32 hudSlotId) {}
    void OnColorClick(PushButton &key, u32 hudSlotId);

    void UpdatePlayerTeam(u32 idx, ExtendedTeamID team);
    void UpdatePlayerTeamByAID(u8 aid, u8 playerIdOnConsole, ExtendedTeamID team);

    //A team is its color (ExtendedTeamID). Offline, at a series' start, six different teams at random among all 15 (RandomizeTeamColors):
    //GetOfflineTeam(n) is the series' team n (n: a player's index / Offline Team Size), TEAM_COUNT past the sixth
    static void RandomizeTeamColors();
    static ExtendedTeamID GetOfflineTeam(u32 idx);
    static void GetTeamColor(ExtendedTeamID team, u8 &r, u8 &g, u8 &b);

private:
    PtmfHolder_1A<ExtendedTeamSelect, void, u32> onFrontPressHandler;
    PtmfHolder_1A<Page, void, Pages::Click &> onDisconnectClickHandler;

    PtmfHolder_2A<ExtendedTeamSelect, void, PushButton &, u32> onBackClickHandler;

    PtmfHolder_2A<ExtendedTeamSelect, void, PushButton &, u32> onStartRaceClickHandler;
    PtmfHolder_2A<ExtendedTeamSelect, void, PushButton &, u32> onStartRaceSelectHandler;

    PtmfHolder_2A<ExtendedTeamSelect, void, PushButton &, u32> onArrowClickHandler;
    PtmfHolder_2A<ExtendedTeamSelect, void, PushButton &, u32> onArrowSelectHandler;
    PtmfHolder_2A<ExtendedTeamSelect, void, PushButton &, u32> onColorClickHandler;

    enum InternalControls {
        INSTRUCTION_TEXT,
        BUSY_SYMBOL,
        START_RACE_BUTTON,
        TEAM_ENTRY_0,
        TEAM_ENTRY_1,
        TEAM_ENTRY_2,
        TEAM_ENTRY_3,
        TEAM_ENTRY_4,
        TEAM_ENTRY_5,
        TEAM_ENTRY_6,
        TEAM_ENTRY_7,
        TEAM_ENTRY_8,
        TEAM_ENTRY_9,
        TEAM_ENTRY_10,
        TEAM_ENTRY_11,
        TEAM_ENTRY_ARROW_0,
        TEAM_ENTRY_ARROW_1,
        TEAM_ENTRY_ARROW_2,
        TEAM_ENTRY_ARROW_3,
        TEAM_ENTRY_ARROW_4,
        TEAM_ENTRY_ARROW_5,
        TEAM_ENTRY_ARROW_6,
        TEAM_ENTRY_ARROW_7,
        TEAM_ENTRY_ARROW_8,
        TEAM_ENTRY_ARROW_9,
        TEAM_ENTRY_ARROW_10,
        TEAM_ENTRY_ARROW_11,
        TEAM_COLOR_0,
        CONTROL_COUNT = TEAM_COLOR_0 + TeamColorList::keyCount
    };

    bool IsListed(u32 aid, u32 playerOnAid) const { return aid == this->listedAid && playerOnAid == this->listedPlayerOnAid; }
    void ShowColorList(bool isShown);

    CtrlMenuInstructionText instructionText;
    BusySymbol busySymbol;
    PushButton startRaceButton;
    LayoutUIControl teamPlayerControl[12];
    PushButton teamPlayerArrows[12];
    MiiGroup *miiGroup;
    ExtendedTeamManager *manager;

    //the list of colors for one player's team (TeamColorList.hpp): whose, by console and player there, as the rows move up when one leaves
    TeamColorList colorList;
    u32 listedAid;
    u32 listedPlayerOnAid;
    Vec3 rowPlaces[12]; //the brctr's: the listed player's row moves away from its place
    u32 bottomBmg; //the bottom bar's text

    bool shouldDisconnect;
    bool isHost;
    u32 playerCount;

public:
    static const void ChangeVRButtonColors(LayoutUIControl &button, ExtendedTeamID team);
    //the border of a player's arrow, which opens the list of colors, shows their team's (here and at the vote: VoteTeams.hpp)
    static void ChangeArrowColor(PushButton &arrow, ExtendedTeamID team);
};

}  // namespace UI
}  // namespace Pulsar

#endif  // _EXT_TEAMSELECT_HPP_
