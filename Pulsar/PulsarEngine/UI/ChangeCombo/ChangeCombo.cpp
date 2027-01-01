#include <core/nw4r/ut/Misc.hpp>
#include <core/System/SystemManager.hpp>
#include <MarioKartWii/GlobalFunctions.hpp>
#include <MarioKartWii/UI/Page/Other/SELECTStageMgr.hpp>
#include <UI/ChangeCombo/ChangeCombo.hpp>
#include <UI/EventTable/EventTable.hpp>
#include <UI/ExtendedTeamSelect/ExtendedTeamSelect.hpp>
#include <UI/ExtendedTeamSelect/VoteTeams.hpp>
#include <PulsarSystem.hpp>
#include <Gamemodes/KO/KOMgr.hpp>
#include <Gamemodes/OnlineTT/OnlineTT.hpp>
#include <Settings/UI/SettingsPanel.hpp>

namespace Pulsar {
namespace UI {

kmWrite32(0x806508d4, 0x60000000); //Add VR screen outside of 1st race in frooms

//The Event Table's hint: the CT order hint's look (ExpCupSelect), where other pages have their Back button (button/ctrl/Back.brctr: (-225,
//-185) in both formats), which this page doesn't have: the bottom bar's left tab, under its line. Between the buttons and the bar there's
//too little room (the user saw it on the bar's message). The line, about 350 units long at scale 1, is scaled to fit the tab: it's about
//215 units wide in 16:9 (positions spread, sizes don't), 152 in 4:3
static const float eventTableHintWidth = 370.0f; //the text boxes' width (the layout's are 250, which the game squeezes the line into)
static const float eventTableHintX = -226.0f; //the tab's middle in both formats
static const float eventTableHintY = -185.0f;
static const float eventTableHintScale = 0.55f; //16:9
static const float eventTableHintScale43 = 0.4f;
//Its depth: the menus draw with a depth test (higher z in front), and the bottom bar (bg/ctrl/MenuObiBottom) is at z 1, so the tab hid the
//hint at its brctr's z 0 (the user found it missing, 2026-12-11). The game's Back button, in that same tab, is at z 20 (Back.brctr)
static const float eventTableHintZ = 20.0f;

//The team arrows (VoteTeams.hpp): the team select's (ExtendedTeamSelect.cpp), and the players' rows as far apart as there. The game has
//them at 130 from the middle here, with no room for arrows between them in 4:3
static const float teamRowX = 140.0f; //16:9
static const float teamRowX43 = 170.0f;
static const float teamRowShift = -5.0f; //a row's rating sticks out on its right: like this the arrows are in the middle between the columns
static const float teamArrowZ = 20.0f; //in front of the rows' ends, which are at 0
static const s32 firstTeamArrowId = 10; //the arrows' buttonIds, by row
static const u32 teamArrowTextChars = 32;
//the page's controls: the 19 it has at every vote, then these
static const u32 firstTeamArrow = 0x13;
static const u32 firstTeamColor = firstTeamArrow + 12;
static const u32 listBackControl = firstTeamColor + TeamColorList::keyCount;
//With the pointer, OK would be under the hand that has just picked a color: one press of A too many must not leave the page for good
static const u32 buttonsBackFrames = 20;

ExpVR::ExpVR() : comboButtonState(0), eventTableHintBmg(0), isCovered(false), listedRow(0), framesToButtons(0), hasTeamArrows(false), isOnTeamArrow(false) {
    this->onRandomComboClick.subject = this;
    this->onRandomComboClick.ptmf = &ExpVR::RandomizeComboVR;
    this->onChangeComboClick.subject = this;
    this->onChangeComboClick.ptmf = &ExpVR::ChangeCombo;

    this->onSettingsClick.subject = this;
    this->onSettingsClick.ptmf = &ExpVR::OnSettingsButtonClick;
    this->onButtonSelectHandler.subject = this;
    this->onButtonSelectHandler.ptmf = &ExpVR::ExtOnButtonSelect;
    this->onButtonDeselectHandler.subject = this;
    this->onButtonDeselectHandler.ptmf = &ExpVR::ExtOnButtonDeselect;
    this->onTeamArrowClickHandler.subject = this;
    this->onTeamArrowClickHandler.ptmf = &ExpVR::OnTeamArrowClick;
    this->onTeamColorClickHandler.subject = this;
    this->onTeamColorClickHandler.ptmf = &ExpVR::OnTeamColorClick;
    this->onListBackClickHandler.subject = this;
    this->onListBackClickHandler.ptmf = &ExpVR::OnListBackClick;
    this->onListBackPressHandler.subject = this;
    this->onListBackPressHandler.ptmf = &ExpVR::OnListBackPress;
    for(u32 row = 0; row < 12; ++row) this->rowPlayers[row] = this->rowTeams[row] = 0xFF;
}

kmWrite32(0x8064a61c, 0x60000000); //nop initControlGroup

kmWrite24(0x808998b3, 'PUL'); //WifiMemberConfirmButton -> PULiMemberConfirmButton
void ExpVR::OnInit() {
    VoteTeams::OnVoteStart();
    this->hasTeamArrows = VoteTeams::CanChange();
    this->InitControlGroup(this->hasTeamArrows ? listBackControl + 1 : firstTeamArrow);
    VR::OnInit();

    this->AddControl(0xF, this->randomComboButton, 0);
    this->randomComboButton.isHidden = true;
    this->randomComboButton.Load(UI::buttonFolder, "PULiMemberConfirmButton", "Random", 0, 0, true);
    this->randomComboButton.SetOnClickHandler(this->onRandomComboClick, 0);

    this->AddControl(0x10, this->changeComboButton, 0);
    this->changeComboButton.Load(UI::buttonFolder, "PULiMemberConfirmButton", "Change", 1, 0, false); //OnActivate hides it
    this->changeComboButton.SetOnClickHandler(this->onChangeComboClick, 0);
    //this->changeComboButton.manipulator.SetAction(START_PRESS, this->changeComboButton.onClickHandlerObj, 0);

    this->AddControl(0x11, settingsButton, 0);
    this->settingsButton.Load(UI::buttonFolder, "PULiMemberConfirmButton", "Random", 1, 0, false);
    this->settingsButton.buttonId = 5;
    this->settingsButton.SetOnClickHandler(this->onSettingsClick, 0);
    this->settingsButton.SetOnSelectHandler(this->onButtonSelectHandler);
    this->settingsButton.SetOnDeselectHandler(this->onButtonDeselectHandler);
    this->topSettingsPage = SettingsPanel::id;

    this->AddControl(0x12, this->eventTableHint, 0);
    ControlLoader hintLoader(&this->eventTableHint);
    hintLoader.Load(UI::controlFolder, "PULInstruction", "RandomCup", nullptr);
    const char* const hintPanes[2] ={ "close", "close_sha" };
    for(int i = 0; i < 2; ++i) {
        nw4r::lyt::Pane* pane = this->eventTableHint.layout.GetPaneByName(hintPanes[i]);
        if(pane != nullptr) pane->size.x = eventTableHintWidth;
    }
    PositionAndScale& hintPlace = this->eventTableHint.positionAndscale[0];
    const float hintScale = SystemManager::sInstance->isWideScreen ? eventTableHintScale : eventTableHintScale43;
    hintPlace.position.x = eventTableHintX;
    hintPlace.position.y = eventTableHintY;
    hintPlace.position.z = eventTableHintZ;
    hintPlace.scale.x = hintScale;
    hintPlace.scale.z = hintScale;
    this->eventTableHint.CalcPositions();
    this->eventTableHint.isHidden = true; //AfterControlUpdate shows it in a friend room's vote, with the text for the controller

    if(this->hasTeamArrows) this->LoadTeamArrows();

    const Section* section = SectionMgr::sInstance->curSection;
    Pages::SELECTStageMgr* selectStageMgr = section->Get<Pages::SELECTStageMgr>();
    CountDown* timer = &selectStageMgr->countdown;

    Pages::CharacterSelect* charPage = section->Get<Pages::CharacterSelect>();
    charPage->timer = timer;
    charPage->ctrlMenuCharSelect.timer = timer;

    Pages::KartSelect* kartPage = section->Get<Pages::KartSelect>();
    if(kartPage != nullptr) kartPage->timer = timer;

    Pages::BattleKartSelect* kartBattlePage = section->Get<Pages::BattleKartSelect>();
    if(kartBattlePage != nullptr) kartBattlePage->timer = timer;

    Pages::MultiKartSelect* multiKartPage = section->Get<Pages::MultiKartSelect>();
    if(multiKartPage != nullptr) multiKartPage->timer = timer;

    Pages::DriftSelect* driftPage = section->Get<Pages::DriftSelect>();
    if(driftPage != nullptr) driftPage->timer = timer;

    Pages::MultiDriftSelect* multiDriftPage = section->Get<Pages::MultiDriftSelect>();
    if(multiDriftPage != nullptr) {
        multiDriftPage->nextSectionOnButtonClick = SECTION_NONE;
        multiDriftPage->timer = timer;
    }

}

//The Change Combo button: not for who is knocked out, nor in an Online TT whose combos change after the vote instead (with the host's Combo Change After Vote
//on, and in every worldwide). Until Beta 133 no Online TT had it, so with that setting off nobody could change there at all
void ExpVR::OnActivate() {
    for(u32 row = 0; row < 12; ++row) this->rowPlayers[row] = this->rowTeams[row] = 0xFF;
    VR::OnActivate();
    if(VoteTeams::AreOpen()) this->SetBottomMessage();
    if(this->hasTeamArrows) this->ShowTeamArrows();
    const System* system = System::sInstance;
    const bool isKOd = system->IsContext(PULSAR_MODE_KO) && system->koMgr->isSpectating;
    const bool isHidden = isKOd || (system->IsContext(PULSAR_MODE_OTT) && OTT::IsComboOffered());
    this->changeComboButton.isHidden = isHidden;
    this->changeComboButton.manipulator.inaccessible = isHidden;
    this->changeComboButton.SetPlayerBitfield(isHidden ? 0 : 1);
}

static void RandomizeCombo() {
    Random random;
    const SectionMgr* sectionMgr = SectionMgr::sInstance;
    const Section* section = sectionMgr->curSection;
    SectionParams* sectionParams = sectionMgr->sectionParams;
    for(int hudId = 0; hudId < sectionParams->localPlayerCount; ++hudId) {
        const CharacterId character = random.NextLimited<CharacterId>(24);
        const u32 randomizedKartPos = random.NextLimited(12);
        const KartId kart = kartsSortedByWeight[GetCharacterWeightClass(character)][randomizedKartPos];

        sectionParams->characters[hudId] = character;
        sectionParams->karts[hudId] = kart;
        sectionParams->combos[hudId].selCharacter = character;
        sectionParams->combos[hudId].selKart = kart;

        ExpCharacterSelect* charSelect = section->Get<ExpCharacterSelect>(); //guaranteed to exist on this page
        charSelect->randomizedCharIdx[hudId] = character;
        charSelect->rolledCharIdx[hudId] = character;
        charSelect->rouletteCounter = ExpVR::randomDuration;
        charSelect->ctrlMenuCharSelect.selectedCharacter = character;
        charSelect->controlsManipulatorManager.inaccessible = true;
        ExpBattleKartSelect* battleKartSelect = section->Get<ExpBattleKartSelect>();
        if(battleKartSelect != nullptr) {
            battleKartSelect->selectedKart = random.NextLimited(2);
            battleKartSelect->controlsManipulatorManager.inaccessible = true;
        }

        ExpKartSelect* kartSelect = section->Get<ExpKartSelect>();
        if(kartSelect != nullptr) {
            kartSelect->rouletteCounter = ExpVR::randomDuration;
            kartSelect->randomizedKartPos = randomizedKartPos;
            kartSelect->rolledKartPos = randomizedKartPos;
            kartSelect->controlsManipulatorManager.inaccessible = true;
        }

        ExpMultiKartSelect* multiKartSelect = section->Get<ExpMultiKartSelect>();
        if(multiKartSelect != nullptr) {
            multiKartSelect->rouletteCounter = ExpVR::randomDuration;
            u32 options = 12;
            if(IsBattle()) options = 2;
            multiKartSelect->rolledKartPos[0] = IsBattle() ? random.NextLimited(options) : randomizedKartPos; //a battle has 2 karts
            multiKartSelect->rolledKartPos[1] = random.NextLimited(options);
            multiKartSelect->controlsManipulatorManager.inaccessible = true;
        }
    }
}

void ExpVR::OnSettingsButtonClick(PushButton& button, u32 hudSlotId) {
    this->areControlsHidden = true;
    SettingsPanel* settingsPanel = ExpSection::GetSection()->GetPulPage<SettingsPanel>();
    settingsPanel->prevPageId = PAGE_NONE;
    this->AddPageLayer(static_cast<PageId>(this->topSettingsPage), 0);
    this->EndStateAnimated(0, button.GetAnimationFrameSize());
}

void ExpVR::ExtOnButtonSelect(PushButton& button, u32 hudSlotId) {
    if(button.buttonId == 5) {
        u32 bmgId = BMG_SETTINGS_BOTTOM + 1;
        if(this->topSettingsPage == PAGE_VS_TEAMS_VIEW) bmgId += 1;
        else if(this->topSettingsPage == PAGE_BATTLE_MODE_SELECT) bmgId += 2;
        this->ctrlMenuBottomMessage.SetMessage(bmgId, 0);
    }
    else {
        this->OnButtonClick(button, hudSlotId);
    }
}

//When the cursor leaves the settings button (for another button, or off them with the Wii Remote's pointer), the bottom bar gets back the
//message VR::OnActivate gave it ("The next race is 150cc!" and such), which only the settings button's description replaces
void ExpVR::ExtOnButtonDeselect(PushButton& button, u32 hudSlotId) {
    if(button.buttonId == 5) this->SetBottomMessage();
}

//The bottom bar's own message: the game's, or that the teams can be changed (VoteTeams.hpp)
void ExpVR::SetBottomMessage() {
    if(VoteTeams::AreOpen()) {
        u32 bmgId = VoteTeams::CanChange() ? BMG_EXTENDEDTEAMS_VOTE_HOST : BMG_EXTENDEDTEAMS_VOTE_GUEST;
        if(this->isOnTeamArrow) bmgId = BMG_EXTENDEDTEAMS_VOTE_COLOR_HINT;
        this->ctrlMenuBottomMessage.SetMessage(bmgId);
        return;
    }
    const Pages::SELECTStageMgr* stage = SectionMgr::sInstance->curSection->Get<Pages::SELECTStageMgr>();
    if(stage != nullptr) this->ctrlMenuBottomMessage.SetMessage(stage->GetInstructionBmgId());
}

void ExpVR::LoadTeamArrows() {
    const float rowX = SystemManager::sInstance->isWideScreen ? teamRowX : teamRowX43;
    //without wrapping: with it, down from the last row's arrows went up to the first row's and never to OK, which isn't right below them (the
    //game adds the square of the distance to the side)
    this->manipulatorManager.SetDistanceFunc(2);
    TextBoxChars chars(teamArrowTextChars);
    for(u32 row = 0; row < 12; ++row) {
        const bool isLeft = row % 2 == 0;
        PositionAndScale& rowPlace = this->vrControls[row].positionAndscale[0];
        rowPlace.position.x = (isLeft ? -rowX : rowX) + teamRowShift;
        this->vrControls[row].CalcPositions();

        PushButton& arrow = this->teamArrows[row];
        this->AddControl(firstTeamArrow + row, arrow, 0);
        char variant[16];
        snprintf(variant, sizeof(variant), "player%d", row + 1);
        arrow.Load(UI::buttonFolder, "ExpandedTeamPlayerArrow", variant, 1, 0, true); //OnActivate shows those of the rows with a player
        arrow.buttonId = firstTeamArrowId + row;
        arrow.SetOnClickHandler(this->onTeamArrowClickHandler, 0);
        if(isLeft) arrow.layout.layout.rootPane->rotate.z = -180.0f;
        PositionAndScale& arrowPlace = arrow.positionAndscale[0];
        arrowPlace.position.y = rowPlace.position.y;
        arrowPlace.position.z = teamArrowZ;
        arrow.CalcPositions();
        arrow.isHidden = true;
    }
    for(u32 i = 0; i < TeamColorList::keyCount; ++i) this->colorList.LoadKey(*this, firstTeamColor + i, i, this->onTeamColorClickHandler);
    this->AddControl(listBackControl, this->listBackButton, 0);
    this->listBackButton.Load(UI::buttonFolder, "Back", "ButtonBack", 1, 1, true); //as the game's menus
    this->listBackButton.SetOnClickHandler(this->onListBackClickHandler, 0);
    this->listBackButton.isHidden = true;
    TeamColorList::SetReachable(this->listBackButton, false);
    this->manipulatorManager.SetGlobalHandler(BACK_PRESS, this->onListBackPressHandler, false, false);
}

//The arrows of the rows with a player. The cursor starts on the newcomer's, not on OK: that shows who is new, and one press of A too many
//doesn't leave the list, which there's no way back to
void ExpVR::ShowTeamArrows() {
    bool hasCursor = false;
    for(u32 row = 0; row < 12; ++row) {
        PushButton& arrow = this->teamArrows[row];
        const bool isShown = this->rowPlayers[row] < 12;
        arrow.isHidden = !isShown;
        arrow.manipulator.inaccessible = !isShown;
        arrow.SetPlayerBitfield(isShown ? 1 : 0);
        if(!isShown || hasCursor || !VoteTeams::IsNewcomer(this->rowPlayers[row])) continue;
        hasCursor = true;
        arrow.SelectInitial(0);
    }
}

//a player's arrow: the list of colors for their team
void ExpVR::OnTeamArrowClick(PushButton& button, u32 hudSlotId) {
    const u32 row = button.buttonId - firstTeamArrowId;
    if(row >= 12 || this->rowPlayers[row] >= 12 || this->isCovered) return;
    this->listedRow = row;
    this->colorList.Open(VoteTeams::GetTeam(this->rowPlayers[row]));
    this->ShowColorList(true);
}

void ExpVR::OnTeamColorClick(PushButton& key, u32 hudSlotId) {
    if(!this->colorList.IsOpen()) return;
    VoteTeams::SetTeam(this->rowPlayers[this->listedRow], TeamColorList::GetTeam(key));
    this->ShowColorList(false);
}

void ExpVR::OnListBackClick(PushButton& button, u32 hudSlotId) {
    if(this->colorList.IsOpen()) this->ShowColorList(false);
}

void ExpVR::OnListBackPress(u32 hudSlotId) {
    if(!this->colorList.IsOpen()) return; //B does nothing at the vote
    this->PlaySound(SOUND_ID_BACK_PRESS, -1);
    this->ShowColorList(false);
}

void ExpVR::SetButtonsReachable(bool isReachable) {
    PushButton* const buttons[4] ={ &this->okButton, &this->randomComboButton, &this->changeComboButton, &this->settingsButton };
    for(u32 i = 0; i < 4; ++i) {
        if(!isReachable && this->framesToButtons == 0) this->buttonPlayers[i] = buttons[i]->localPlayerBitfield;
        buttons[i]->SetPlayerBitfield(isReachable ? this->buttonPlayers[i] : 0);
    }
}

//The player's row stays, above the keys (TeamColorList::PlaceRow); closing the list puts the cursor back on their arrow. When the vote's time
//is up the page ends as ever, with the list open or not
void ExpVR::ShowColorList(bool isShown) {
    LayoutUIControl& row = this->vrControls[this->listedRow];
    this->SetCovered(isShown);
    this->listBackButton.isHidden = !isShown;
    TeamColorList::SetReachable(this->listBackButton, isShown);
    if(isShown) this->SetButtonsReachable(false);
    this->framesToButtons = isShown ? 0 : buttonsBackFrames;
    for(u32 i = 0; i < 12; ++i) TeamColorList::SetReachable(this->teamArrows[i], !isShown && this->rowPlayers[i] < 12);
    if(isShown) {
        this->listedRowPlace = row.positionAndscale[0].position;
        row.isHidden = false;
        this->ctrlMenuBottomMessage.isHidden = false;
        this->ctrlMenuBottomMessage.SetMessage(BMG_EXTENDEDTEAMS_COLOR_LIST);
    }
    else {
        this->colorList.Close();
        this->SetBottomMessage();
        this->teamArrows[this->listedRow].Select(0);
    }
    TeamColorList::PlaceRow(row, this->listedRowPlace, isShown);
}

//Each frame of a vote where the teams can change: the rows, and the host's arrows, take their player's team when it's a new one
void ExpVR::UpdateTeamRows() {
    if(!VoteTeams::AreOpen()) return;
    this->colorList.Update();
    if(this->framesToButtons > 0 && --this->framesToButtons == 0) this->SetButtonsReachable(true);
    const bool isOnArrow = this->hasTeamArrows && TeamColorList::IsOnArrow(this->manipulatorManager, this->teamArrows);
    if(isOnArrow != this->isOnTeamArrow && !this->colorList.IsOpen()) {
        this->isOnTeamArrow = isOnArrow;
        if(this->manipulatorManager.holders[0].curManipulator != &this->settingsButton.manipulator) this->SetBottomMessage(); //that one has its own text
    }
    for(u32 row = 0; row < 12; ++row) {
        if(this->rowPlayers[row] >= 12) continue;
        const bool isListed = this->colorList.IsOpen() && row == this->listedRow; //in the color the cursor is on
        const ExtendedTeamID team = isListed ? this->colorList.GetShownTeam() : VoteTeams::GetTeam(this->rowPlayers[row]);
        if(team == this->rowTeams[row]) continue;
        this->rowTeams[row] = static_cast<u8>(team);
        ExtendedTeamSelect::ChangeVRButtonColors(this->vrControls[row], team);
        if(this->hasTeamArrows) ExtendedTeamSelect::ChangeArrowColor(this->teamArrows[row], team);
    }
}

void ExpVR::RandomizeComboVR(PushButton& randomComboButton, u32 hudSlotId) {
    this->comboButtonState = 1;
    this->EndStateAnimated(0, randomComboButton.GetAnimationFrameSize());
    RandomizeCombo();
}

void ExpVR::ChangeCombo(PushButton& changeComboButton, u32 hudSlotId) {
    this->comboButtonState = 2;
    this->EndStateAnimated(0, changeComboButton.GetAnimationFrameSize());
}

//The section's top page is activePages[layerCount] (as ExpCupSelect::IsTopLayer)
static bool IsTopLayer(const Page& page) {
    const Section* section = SectionMgr::sInstance->curSection;
    return section->layerCount > 0 && section->activePages[section->layerCount] == &page;
}

//In a friend room's vote, L or Z (GameCube controller) or - (Wii Remote, Classic Controller) opens the Event Table over this page, while
//there's time left in the vote; the hint says which (L for the GameCube controller)
void ExpVR::AfterControlUpdate() {
    VR::AfterControlUpdate();
    this->UpdateTeamRows();
    const bool canOpen = !this->isCovered && EventTablePage::IsAvailable() && !EventTablePage::IsClosingSoon();
    this->eventTableHint.isHidden = !canOpen;
    if(!canOpen) return;
    const u32 hintBmg = EventTablePage::GetHintBmg();
    if(hintBmg != this->eventTableHintBmg) { //the player can change controllers
        this->eventTableHint.SetMessage(hintBmg);
        this->eventTableHintBmg = hintBmg;
    }
    if(this->currentState == STATE_ACTIVE && IsTopLayer(*this) && EventTablePage::IsTogglePressed()) {
        this->AddPageLayer(static_cast<PageId>(EventTablePage::id), 0);
    }
}

void ExpVR::SetCovered(bool isCovered) {
    if(isCovered == this->isCovered) return;
    this->isCovered = isCovered;
    UIControl* controls[coveredCount] ={ &this->ctrlMenuBackButton, &this->ctrlMenuBottomMessage, &this->okButton,
        &this->randomComboButton, &this->changeComboButton, &this->settingsButton };
    for(u32 i = 0; i < 12; ++i) {
        controls[6 + i] = &this->vrControls[i];
        controls[18 + i] = &this->teamArrows[i];
    }
    for(u32 i = 0; i < coveredCount; ++i) {
        if(isCovered) {
            this->wereHidden[i] = controls[i]->isHidden;
            controls[i]->isHidden = true;
        }
        else controls[i]->isHidden = this->wereHidden[i];
    }
    if(isCovered) this->eventTableHint.isHidden = true;
}

//the settings panel isn't here: ExpSection::CreatePages empties the list of Pulsar's pages after this, then CreatePulPages makes them
static void AddChangeComboPages(Section* section, PageId id) {
    section->CreateAndInitPage(id);
    section->CreateAndInitPage(PAGE_CHARACTER_SELECT);

    bool isBattle = IsBattle();
    PageId kartPage  = PAGE_KART_SELECT;
    PageId driftPage = PAGE_DRIFT_SELECT;
    if(SectionMgr::sInstance->sectionParams->localPlayerCount == 2) {
        kartPage = PAGE_MULTIPLAYER_KART_SELECT;
        driftPage = PAGE_MULTIPLAYER_DRIFT_SELECT;
    }
    else if(isBattle) kartPage = PAGE_BATTLE_KART_SELECT;
    section->CreateAndInitPage(kartPage);
    section->CreateAndInitPage(driftPage);
}

//58 59 5e 5f 60 61
//P1
kmCall(0x8062e09c, AddChangeComboPages); //0x58 can't do this more efficiently because supporting page 0x7F breaks kart images
kmCall(0x8062e7e0, AddChangeComboPages); //0x60
kmCall(0x8062e870, AddChangeComboPages); //0x61
kmCall(0x8062e0e4, AddChangeComboPages); //0x59
kmCall(0x8062e900, AddChangeComboPages); //0x62
kmCall(0x8062e990, AddChangeComboPages); //0x63
//P2
kmCall(0x8062e708, AddChangeComboPages); //0x5e
kmCall(0x8062e798, AddChangeComboPages); //0x5f
kmCall(0x8062ea68, AddChangeComboPages); //0x64
kmCall(0x8062eaf8, AddChangeComboPages); //0x65
kmCall(0x8062eb88, AddChangeComboPages); //0x66
kmCall(0x8062ec18, AddChangeComboPages); //0x67

ExpCharacterSelect::ExpCharacterSelect() : rouletteCounter(-1) {
    randomizedCharIdx[0] = CHARACTER_NONE;
    randomizedCharIdx[1] = CHARACTER_NONE;
    rolledCharIdx[0] = CHARACTER_NONE;
    rolledCharIdx[1] = CHARACTER_NONE;
}

void ExpCharacterSelect::BeforeControlUpdate() {
    //CtrlMenuCharacterSelect::ButtonDriver* array = this->ctrlMenuCharSelect.driverButtonsArray;
    const s32 roulette = this->rouletteCounter;
    if(roulette > 0) {
        --this->rouletteCounter;
        this->controlsManipulatorManager.inaccessible = true;
    }
    for(int hudId = 0; hudId < SectionMgr::sInstance->sectionParams->localPlayerCount; ++hudId) {
        const CharacterId prevChar = this->rolledCharIdx[hudId];
        Random random;
        const bool isGoodFrame = roulette % 4 == 1;
        if(roulette == 1) this->rolledCharIdx[hudId] = this->randomizedCharIdx[hudId];
        else if(isGoodFrame) while(this->rolledCharIdx[hudId] == prevChar) {
            this->rolledCharIdx[hudId] = static_cast<CharacterId>(random.NextLimited(24));
        }
        if(isGoodFrame) {
            this->ctrlMenuCharSelect.GetButtonDriver(prevChar)->HandleDeselect(hudId, -1);
            CtrlMenuCharacterSelect::ButtonDriver* nextButton = this->ctrlMenuCharSelect.GetButtonDriver(rolledCharIdx[hudId]);
            nextButton->HandleSelect(hudId, -1);
            nextButton->Select(0);
            //array[prevChar].HandleDeselect(0, -1);
            //array[this->rolledCharIdx].HandleSelect(0, -1);

        }
        else if(roulette == 0) this->ctrlMenuCharSelect.GetButtonDriver(randomizedCharIdx[hudId])->HandleClick(hudId, -1);
    }

    //array[this->randomizedCharIdx].HandleClick(0, -1);
}
//store correct buttons in sectionParams

ExpBattleKartSelect::ExpBattleKartSelect() :selectedKart(-1) {}

void ExpBattleKartSelect::BeforeControlUpdate() {

    const s32 kart = this->selectedKart;
    if(kart >= 0 && this->currentState == 0x4) {
        this->controlsManipulatorManager.inaccessible = true;
        this->selectedKart = -1;
        PushButton* otherButton = this->controlGroup.GetControl<PushButton>(kart ^ 1);
        PushButton* kartButton = this->controlGroup.GetControl<PushButton>(kart);
        otherButton->HandleDeselect(0, -1);
        kartButton->HandleSelect(0, -1);
        kartButton->Select(0);
        kartButton->HandleClick(0, -1);
    }
}

ExpKartSelect::ExpKartSelect() : randomizedKartPos(-1), rolledKartPos(-1), rouletteCounter(-1) {}

void ExpKartSelect::BeforeControlUpdate() {
    s32 roulette = this->rouletteCounter;

    if(roulette > 0) {
        this->controlsManipulatorManager.inaccessible = true;
        Random random;
        const u32 count = this->GetKartCount();
        const u32 prevRoll = this->rolledKartPos % count;
        ButtonMachine* prevButton = this->GetKartButton(prevRoll);
        prevButton->HandleDeselect(0, -1);

        u32 nextRoll = prevRoll;
        const bool isGoodFrame = roulette % 4 == 1;
        if(roulette == 1) nextRoll = this->randomizedKartPos % count;
        else if(isGoodFrame) while(nextRoll == prevRoll) nextRoll = random.NextLimited(count);
        if(isGoodFrame) {
            ButtonMachine* nextButton = this->GetKartButton(nextRoll);
            nextButton->HandleSelect(0, -1);
            nextButton->Select(0);
            this->rolledKartPos = nextRoll;
        }
        this->rouletteCounter--;
    }
    else if(roulette == 0) {
        this->rouletteCounter = -1;
        this->GetKartButton(this->randomizedKartPos % this->GetKartCount())->HandleClick(0, -1);
    }

}

//A 50cc Grand Prix has only karts, a 100cc one only bikes: 6 rows of one button (control 1). Everywhere else a kart and a bike in each row (control 2).
//Until Beta 178 the buttons of control 2 were taken in every case. Where they aren't on the page they belong to no vehicle, and a click on one chose vehicle
//0, the small Standard Kart: no file fits that and a medium or large character, and the race crashed as it loaded
u32 ExpKartSelect::GetKartCount() const { return this->kartsDisplayType == 2 ? 12 : 6; }

ButtonMachine* ExpKartSelect::GetKartButton(u32 idx) const {
    const bool isBoth = this->kartsDisplayType == 2;
    const UIControl* rows = this->controlGroup.GetControl(isBoth ? 2 : 1);
    return rows->childrenGroup.GetControl(isBoth ? idx / 2 : idx)->childrenGroup.GetControl<ButtonMachine>(isBoth ? idx % 2 : 0);
}

ExpMultiKartSelect::ExpMultiKartSelect() : rouletteCounter(-1) {
    rolledKartPos[0] = -1;
    rolledKartPos[1] = -1;
}

void ExpMultiKartSelect::BeforeControlUpdate() {
    Random random;
    const s32 roulette = this->rouletteCounter;
    if(roulette > 0) {
        this->rouletteCounter--;
        this->controlsManipulatorManager.inaccessible = true;
    }
    for(int hudId = 0; hudId < SectionMgr::sInstance->sectionParams->localPlayerCount; ++hudId) { //in all likelihood always 2
        if(roulette == ExpVR::randomDuration) this->arrows[hudId].SelectInitial(this->rolledKartPos[hudId]);
        if(roulette > 8) {
            const bool isGoodFrame = roulette % 4 == 1;
            if(isGoodFrame) {
                if(random.NextLimited(2) == 0) this->arrows[hudId].HandleRightPress(hudId, -1);
                else this->arrows[hudId].HandleLeftPress(hudId, 0);
            }
        }
        else if(roulette == 0) this->arrows[hudId].HandleClick(hudId, -1);
    }

}

void DriftSelectBeforeControlUpdate(Pages::DriftSelect* driftSelect) {
    ExpCharacterSelect* charSelect = SectionMgr::sInstance->curSection->Get<ExpCharacterSelect>();
    if(charSelect->rouletteCounter != -1 && driftSelect->currentState == 0x4) {
        driftSelect->controlsManipulatorManager.inaccessible = true;
        PushButton* autoButton = driftSelect->controlGroup.GetControl<PushButton>(1);
        PushButton* manualButton = driftSelect->controlGroup.GetControl<PushButton>(0);
        autoButton->HandleDeselect(0, -1);
        manualButton->HandleSelect(0, -1);
        manualButton->Select(0);
        manualButton->HandleClick(0, -1);
        charSelect->rouletteCounter = -1;
    }
}
kmWritePointer(0x808D9DF8, DriftSelectBeforeControlUpdate);

void MultiDriftSelectBeforeControlUpdate(Pages::MultiDriftSelect* multiDriftSelect) {

    SectionMgr* sectionMgr = SectionMgr::sInstance;
    ExpCharacterSelect* charSelect = sectionMgr->curSection->Get<ExpCharacterSelect>();
    if(charSelect->rouletteCounter != -1 && multiDriftSelect->currentState == 0x4) {
        multiDriftSelect->controlsManipulatorManager.inaccessible = true;
        for(int i = 0; i < sectionMgr->sectionParams->localPlayerCount; ++i) {
            PushButton* autoButton = multiDriftSelect->externControls[0 + 2 * i];
            PushButton* manualButton = multiDriftSelect->externControls[1 + 2 * i];
            autoButton->HandleDeselect(i, -1);
            manualButton->HandleSelect(i, -1);
            manualButton->Select(i);
            manualButton->HandleClick(i, -1);
        }
        charSelect->rouletteCounter = -1;
    }
}
kmWritePointer(0x808D9C10, MultiDriftSelectBeforeControlUpdate);

void AddCharSelectLayer(Pages::SELECTStageMgr& page, PageId id, u32 animDirection) {

    const System* system = System::sInstance;
    const ExpVR* votingPage = SectionMgr::sInstance->curSection->Get<ExpVR>(); //always present when 0x90 is present
    if(system->IsContext(PULSAR_MODE_KO) && system->koMgr->isSpectating) {
        id = PAGE_VOTE;
        page.status = Pages::SELECTStageMgr::STATUS_VOTES_PAGE;
    }
    else if(votingPage->comboButtonState != 0) id = PAGE_CHARACTER_SELECT;
    page.AddPageLayer(id, animDirection);
}
kmCall(0x806509d0, AddCharSelectLayer);

asmFunc LoadCorrectPageAfterDrift() { //r0 has gamemode
    ASM(
        nofralloc;
    cmpwi r0, MODE_PUBLIC_BATTLE;
    beq - isBattle;
    cmpwi r0, MODE_PRIVATE_BATTLE;
    bne + end;
isBattle:
    li r0, 3;
end:
    cmpwi r0, 3;
    blr;
        )
}
kmCall(0x8084e670, LoadCorrectPageAfterDrift);

}//namespace UI
}//namespace Pulsar
