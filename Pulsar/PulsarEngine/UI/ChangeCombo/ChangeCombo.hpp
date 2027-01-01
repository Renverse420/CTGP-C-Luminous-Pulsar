#ifndef _PULCHANGECOMBO_
#define _PULCHANGECOMBO_
#include <kamek.hpp>
#include <MarioKartWii/UI/Page/Menu/CharacterSelect.hpp>
#include <MarioKartWii/UI/Page/Menu/KartSelect.hpp>
#include <MarioKartWii/UI/Page/Menu/MultiKartSelect.hpp>
#include <MarioKartWii/UI/Page/Menu/BattleKartSelect.hpp>
#include <MarioKartWii/UI/Page/Menu/DriftSelect.hpp>
#include <MarioKartWii/UI/Page/Menu/MultiDriftSelect.hpp>
#include <MarioKartWii/UI/Page/Other/VR.hpp>
#include <UI/UI.hpp>
#include <UI/ExtendedTeamSelect/TeamColorList.hpp>

/*Implements a custom version of the well known "change combo btw race":
-Extends the VR page and adds 2 buttons, one to randomize and the other to manually change
-The randomize button visually selects buttons at random before settling on a character (or a vehicle). The drift will always be manual
-The change button simply leads to the character select screen
*/

namespace Pulsar {
namespace UI {
static void RandomizeCombo();
class ExpVR : public Pages::VR {
public:
    static const int randomDuration = 152; //2.5s
    static_assert(randomDuration % 4 == 0, "Random Combo Duration");
    ExpVR();
    void OnInit() override;

    void OnButtonSelect(PushButton& button, u32 hudSlotId);
    void OnActivate() override; //VR::OnActivate, then whether the Change Combo button shows
    void AfterControlUpdate() override; //VR::AfterControlUpdate, then the Event Table's hint and Z or - opening it (UI/EventTable)
    void SetCovered(bool isCovered); //while the Event Table is over this page, or its own list of team colors is open, its controls are hidden, then shown as they were
    s32 rouletteCounter;
    CountDown countdown;
    CountDownTimerControl countdownControl;
private:
    void RandomizeComboVR(PushButton& button, u32 hudSlotId);
    void ChangeCombo(PushButton& button, u32 hudSlotId);

    void OnSettingsButtonClick(PushButton& button, u32 hudSlotId);
    void ExtOnButtonSelect(PushButton& button, u32 hudSlotId);
    static void CreateAndInitPage(ExpSection& self, u32 id);
    PtmfHolder_2A<ExpVR, void, PushButton&, u32> onButtonSelectHandler;
    PtmfHolder_2A<ExpVR, void, PushButton&, u32> onSettingsClick;

    PtmfHolder_2A<ExpVR, void, PushButton&, u32> onRandomComboClick; //0x192c
    PtmfHolder_2A<ExpVR, void, PushButton&, u32> onChangeComboClick;
    PushButton randomComboButton;
    PushButton changeComboButton;

    PushButton settingsButton;
public:
    u8 comboButtonState; //1 = randomize, 2 = change
    PulPageId topSettingsPage;
    bool areControlsHidden;
    PageId nextPageId; //when you press a button
    u8 menuState;

    //the Event Table (friend rooms): its hint and what SetCovered hides, the title, the bottom bar, the buttons, the 12 rows and their arrows
    static const u32 coveredCount = 6 + 12 + 12;
    LayoutUIControl eventTableHint; //"Press Z (or -) for Event Table", above the bottom bar on the right
    u32 eventTableHintBmg;
    bool isCovered;
    bool wereHidden[coveredCount];
private:
    //the settings button's description leaves the bottom bar with the cursor: the bar's own message comes back
    void ExtOnButtonDeselect(PushButton& button, u32 hudSlotId);
    PtmfHolder_2A<ExpVR, void, PushButton&, u32> onButtonDeselectHandler;

    //Extended Teams after someone came in during the race (UI/ExtendedTeamSelect/VoteTeams.hpp): the host has an arrow beside each player
    //that opens the list of team colors (TeamColorList.hpp), and everybody's rows follow
public:
    void SetTeamRow(u32 row, u32 playerId) { this->rowPlayers[row] = static_cast<u8>(playerId); } //VR::OnActivate is filling that row
private:
    void LoadTeamArrows();
    void ShowTeamArrows();
    void OnTeamArrowClick(PushButton& button, u32 hudSlotId);
    void UpdateTeamRows();
    void SetBottomMessage();
    PtmfHolder_2A<ExpVR, void, PushButton&, u32> onTeamArrowClickHandler;
    void OnTeamColorClick(PushButton& key, u32 hudSlotId);
    void OnListBackClick(PushButton& button, u32 hudSlotId);
    void OnListBackPress(u32 hudSlotId);
    void ShowColorList(bool isShown);
    PtmfHolder_2A<ExpVR, void, PushButton&, u32> onTeamColorClickHandler;
    PtmfHolder_2A<ExpVR, void, PushButton&, u32> onListBackClickHandler;
    PtmfHolder_1A<ExpVR, void, u32> onListBackPressHandler;
    //all of this made only when hasTeamArrows
    PushButton teamArrows[12];
    TeamColorList colorList;
    CtrlMenuBackButton listBackButton; //this page has no Back of its own
    u32 listedRow; //whose team the list is for
    Vec3 listedRowPlace;
    void SetButtonsReachable(bool isReachable); //the page's own four, OK and the others
    u32 buttonPlayers[4]; //who may use them, but nobody can while the list is open
    u32 framesToButtons; //and for a moment after it: they lie behind its lower keys
    bool hasTeamArrows;
    bool isOnTeamArrow; //the cursor: the bottom bar says what A does there
    u8 rowPlayers[12]; //the player each row shows, 0xFF for none
    u8 rowTeams[12]; //the team it was last colored for
};

class ExpCharacterSelect : public Pages::CharacterSelect {
public:
    ExpCharacterSelect();
    void BeforeControlUpdate() override;
    void OnStartPress(u32 hudSlotId) override {
        if(hudSlotId == 0) RandomizeCombo();
    }
    CharacterId randomizedCharIdx[2];
    CharacterId rolledCharIdx[2];
    s32 rouletteCounter;

};

class ExpBattleKartSelect : public Pages::BattleKartSelect {
public:
    ExpBattleKartSelect();
    void BeforeControlUpdate() override;
    s32 selectedKart; //0 kart 1 bike
};

class ExpKartSelect : public Pages::KartSelect {
public:
    ExpKartSelect();
    void BeforeControlUpdate() override;
    ButtonMachine* GetKartButton(u32 idx) const;
    u32 GetKartCount() const; //on the page: 12, or 6 where there are only karts or only bikes
    u32 randomizedKartPos; //from 0 to 11
    s32 rouletteCounter;
    u32 rolledKartPos; //from 0 to 11
};

class ExpMultiKartSelect : public Pages::MultiKartSelect {
public:
    ExpMultiKartSelect();
    void BeforeControlUpdate() override;
    s32 rouletteCounter;
    u32 rolledKartPos[2]; //from 0 to 11
};

}//namespace UI
}//namespace Pulsar
#endif