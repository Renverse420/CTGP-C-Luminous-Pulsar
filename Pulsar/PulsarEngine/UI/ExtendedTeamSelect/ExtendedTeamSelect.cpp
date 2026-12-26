#include <UI/ExtendedTeamSelect/ExtendedTeamSelect.hpp>
#include <MarioKartWii/UI/Page/Other/FriendRoom.hpp>
#include <MarioKartWii/UI/Page/Other/Message.hpp>
#include <MarioKartWii/RKNet/RKNetController.hpp>
#include <MarioKartWii/System/random.hpp>
#include <Network/GPReport.hpp>
#include <core/nw4r/ut/Misc.hpp>
#include <core/nw4r/lyt/Picture.hpp>


namespace Pulsar {
namespace UI {

ExtendedTeamSelect::ExtendedTeamSelect() {
    hasBackButton = true;
    externControlCount = 0;
    internControlCount = CONTROL_COUNT;
    extraControlNumber = 0;
    controlSources = 2;
    titleBmg = 0;
    nextPageId = PAGE_CHARACTER_SELECT;
    prevPageId = PAGE_FRIEND_ROOM;
    nextSection = SECTION_NONE;
    movieStartFrame = -1;
    isLocked = false;
    activePlayerBitfield = 1;

    this->shouldDisconnect = false;
    this->isHost = false;
    this->playerCount = 0;
    this->bottomBmg = 0;
    this->listedAid = this->listedPlayerOnAid = 0xFF;
    this->onBackPressHandler.subject = this;
    this->onBackPressHandler.ptmf = &ExtendedTeamSelect::OnBackPress;

    this->onFrontPressHandler.subject = this;
    this->onFrontPressHandler.ptmf = &ExtendedTeamSelect::OnFrontPress;

    this->onBackClickHandler.subject = this;
    this->onBackClickHandler.ptmf = &ExtendedTeamSelect::OnBackButtonClick;

    this->onStartRaceClickHandler.subject = this;
    this->onStartRaceClickHandler.ptmf = &ExtendedTeamSelect::OnStartRaceClick;

    this->onStartRaceSelectHandler.subject = this;
    this->onStartRaceSelectHandler.ptmf = &ExtendedTeamSelect::OnStartRaceSelect;

    this->onArrowClickHandler.subject = this;
    this->onArrowClickHandler.ptmf = &ExtendedTeamSelect::OnArrowClick;

    this->onArrowSelectHandler.subject = this;
    this->onArrowSelectHandler.ptmf = &ExtendedTeamSelect::OnArrowSelect;

    this->onColorClickHandler.subject = this;
    this->onColorClickHandler.ptmf = &ExtendedTeamSelect::OnColorClick;

    this->controlsManipulatorManager.Init(1, false);
    this->SetManipulatorManager(this->controlsManipulatorManager);

    this->controlsManipulatorManager.SetGlobalHandler(FORWARD_PRESS, onFrontPressHandler, false, false);
    this->controlsManipulatorManager.SetGlobalHandler(BACK_PRESS, onBackPressHandler, false, false);

    this->manager = ExtendedTeamManager::sInstance;
}

void ExtendedTeamSelect::OnInit() {
    MenuInteractable::OnInit();

    this->backButton.SetOnClickHandler(this->onBackClickHandler, 0);
}

void ExtendedTeamSelect::BeforeEntranceAnimations() {
    MenuInteractable::BeforeEntranceAnimations();

    Pages::FriendRoomManager *friendRoomManager = SectionMgr::sInstance->curSection->Get<Pages::FriendRoomManager>();

    this->isHost = RKNet::Controller::sInstance->roomType == RKNet::ROOMTYPE_FROOM_HOST;
    this->instructionText.SetMessage(this->isHost ? BMG_TEAM_SELECT : BMG_EXTENDEDTEAMS_NONHOST_TITLE);

    this->backButton.isHidden = this->manager->hasFriendRoomStarted;
    this->backButton.manipulator.inaccessible = this->manager->hasFriendRoomStarted;

    this->miiGroup = &friendRoomManager->miiGroup;

    this->shouldDisconnect = false;
    this->colorList.Close();

    this->teamPlayerArrows[0].SelectInitial(0);
}

void ExtendedTeamSelect::BeforeExitAnimations() {
    MenuInteractable::BeforeExitAnimations();

    // Report team info to GPCM
    if (this->manager->hasFriendRoomStarted) {
        RKNet::Controller *controller = RKNet::Controller::sInstance;
        RKNet::ControllerSub &sub = controller->subs[controller->currentSub];

        u8 numPlayersOnAid = sub.connectionUserDatas[sub.localAid].playersAtConsole;
        for (int playerOnAid = 0; playerOnAid < numPlayersOnAid; playerOnAid++) {
            char buffer[64];
            snprintf(buffer, sizeof(buffer), "hi=%d|tm=%d", playerOnAid, this->manager->GetPlayerTeamByAID(sub.localAid, playerOnAid));
            Network::Report("wl:mkw_extended_teams", buffer);
        }
    }
}

void ExtendedTeamSelect::OnResume() {
    MenuInteractable::OnResume();

    RKNet::Controller *controller = RKNet::Controller::sInstance;
    RKNet::ControllerSub &sub = controller->subs[controller->currentSub];

    if (sub.localPlayerCount > 1) {
        SectionMgr::sInstance->SetNextSection(SECTION_P2_WIFI_FROM_FROOM_RACE, 0);
    } else {
        SectionMgr::sInstance->SetNextSection(SECTION_P1_WIFI_FROM_FROOM_RACE, 0);
    }

    SectionMgr::sInstance->RequestSceneChange(0.0, 0xff);
}

void ExtendedTeamSelect::BeforeControlUpdate() {
    Pages::FriendRoomManager *friendRoomManager = SectionMgr::sInstance->curSection->Get<Pages::FriendRoomManager>();
    friendRoomManager->unknownStruct.Update();
    this->manager->Update();

    const bool isListOpen = this->colorList.IsOpen();
    const bool isReady = this->isHost && !this->manager->IsWaitingStatus();
    const bool hasStart = isReady && this->manager->hasFriendRoomStarted && !isListOpen;
    this->busySymbol.isHidden = isReady || isListOpen;
    this->startRaceButton.isHidden = !hasStart;
    TeamColorList::SetReachable(this->startRaceButton, hasStart);

    if (this->manager->IsDoneStatus())
        this->OnStartRaceClick(this->startRaceButton, 0);

    RKNet::Controller *controller = RKNet::Controller::sInstance;
    RKNet::ControllerSub &sub = controller->subs[0];
    if (sub.connectionUserDatas[sub.localAid].playersAtConsole == 0)
        sub = controller->subs[1];

    ExtendedTeamID savedTeams[12][2];  // [aid][playerOnAid]
    for (int i = 0; i < 12; i++) {
        savedTeams[i][0] = this->manager->GetPlayerTeamByAID(i, 0);
        savedTeams[i][1] = this->manager->GetPlayerTeamByAID(i, 1);

        //nobody's team yet: one of the old six, as before the other colors came (the arrow goes through all of them)
        if (savedTeams[i][0] == TEAM_COUNT) {
            savedTeams[i][0] = (ExtendedTeamID)(i % USUAL_TEAM_COUNT);
        }

        if (savedTeams[i][1] == TEAM_COUNT) {
            savedTeams[i][1] = (ExtendedTeamID)(i % USUAL_TEAM_COUNT);
        }
    }

    int count = 0;
    bool isListedThere = false;
    for (u8 aid = 0; aid < 12; aid++) {
        if (sub.availableAids & (1 << aid)) {
            u8 numPlayersOnAid = sub.connectionUserDatas[aid].playersAtConsole;
            for (int playerOnAid = 0; playerOnAid < numPlayersOnAid; playerOnAid++) {
                const u8 id = aid * 2 + playerOnAid;
                Text::Info textInfo;
                textInfo.miis[0] = this->miiGroup->GetMii(id);

                this->teamPlayerControl[count].SetMiiPane("chara_icon", *this->miiGroup, id, 2);
                this->teamPlayerControl[count].SetMiiPane("chara_icon_sha", *this->miiGroup, id, 2);
                this->teamPlayerControl[count].SetTextBoxMessage("mii_name", BMG_MII_NAME, &textInfo);

                this->UpdatePlayerTeam(count, savedTeams[aid][playerOnAid]);
                this->manager->SetPlayerIndexes(count, id, aid, playerOnAid);

                const bool isListed = isListOpen && this->IsListed(aid, playerOnAid);
                if (isListed) {
                    isListedThere = true;
                    ExtendedTeamSelect::ChangeVRButtonColors(this->teamPlayerControl[count], this->colorList.GetShownTeam());
                }
                TeamColorList::PlaceRow(this->teamPlayerControl[count], this->rowPlaces[count], isListed);
                this->teamPlayerControl[count].isHidden = isListOpen && !isListed;
                this->teamPlayerArrows[count].isHidden = !this->isHost || isListOpen;
                TeamColorList::SetReachable(this->teamPlayerArrows[count], this->isHost && !isListOpen);

                if (sub.localAid == aid) {
                    this->teamPlayerControl[count].animator.GetAnimationGroupById(1).PlayAnimationAtFrame(0, 0.0f);  // Local::Local
                    this->teamPlayerControl[count].animator.GetAnimationGroupById(2).PlayAnimationAtFrame(0, 0.0f);  // FlashLocal::FlashLocal
                } else {
                    this->teamPlayerControl[count].animator.GetAnimationGroupById(1).PlayAnimationAtFrame(1, 0.0f);  // Local::NetOther
                    this->teamPlayerControl[count].animator.GetAnimationGroupById(2).PlayAnimationAtFrame(1, 0.0f);  // FlashLocal::FlashNetOther
                }

                count++;
            }
        }
    }

    for (int i = count; i < 12; i++) {
        this->teamPlayerControl[i].isHidden = true;
        this->teamPlayerArrows[i].isHidden = true;
        TeamColorList::SetReachable(this->teamPlayerArrows[i], false);
    }

    this->playerCount = count;

    if (isListOpen && !isListedThere) {
        this->ShowColorList(false);  //whose list it is has left the room: next frame the others are back
    }
    this->colorList.Update();

    //the menus' bottom bar: what A does on an arrow
    u32 bmgId = 0;
    if (this->colorList.IsOpen()) {
        bmgId = BMG_EXTENDEDTEAMS_COLOR_LIST;
    } else if (this->isHost && TeamColorList::IsOnArrow(this->controlsManipulatorManager, this->teamPlayerArrows)) {
        bmgId = BMG_EXTENDEDTEAMS_COLOR_HINT;
    }
    if (bmgId != this->bottomBmg) {
        this->bottomBmg = bmgId;
        this->bottomText->SetMessage(bmgId);
    }

    if (this->playerCount <= 1 && (this->manager->IsSelectingStatus() || this->manager->IsWaitingStatus()) && !this->shouldDisconnect) {
        Pages::MessageBox *messageBox = SectionMgr::sInstance->curSection->Get<Pages::MessageBox>();
        messageBox->Reset();
        messageBox->SetMessageWindowText(BMG_DISCONNECTED_FROM_OTHER_PLAYERS);
        this->AddPageLayer(Pages::MessageBox::id, 0);
        this->shouldDisconnect = true;
    }
}

void ExtendedTeamSelect::AfterControlUpdate() {
    if (this->isHost && this->manager->IsDoneStatus()) {
        this->nextPageId = PAGE_CHARACTER_SELECT;
        this->EndStateAnimated(0, this->startRaceButton.GetAnimationFrameSize());
    }
}

int ExtendedTeamSelect::GetActivePlayerBitfield() const {
    return this->activePlayerBitfield;
}

int ExtendedTeamSelect::GetPlayerBitfield() const {
    return this->playerBitfield;
}

ManipulatorManager &ExtendedTeamSelect::GetManipulatorManager() {
    return this->controlsManipulatorManager;
}

//A player's entry shows a name: its text boxes get 32 characters and not the usual 147 (UI::TextBoxChars, UI.hpp). 12 entries with 5
//text boxes each took most of this page's 620 KB of the online menu's memory. The instruction text stays as the game makes it
static const u32 entryTextChars = 32;

UIControl *ExtendedTeamSelect::CreateExternalControl(u32 id) {
    return nullptr;
}

UIControl *ExtendedTeamSelect::CreateControl(u32 id) {
    const u32 count = this->controlCount;
    this->controlCount++;
    if (id == INSTRUCTION_TEXT) {
        this->AddControl(count, this->instructionText, 1);
        this->instructionText.Load();
        this->instructionText.SetMessage(BMG_TEAM_SELECT);
        this->instructionText.layout.GetPaneByName("message_nul")->trans.y -= 12.0f;
        this->instructionText.layout.GetPaneByName("text_null")->trans.y -= 12.0f;
        this->instructionText.layout.GetPaneByName("text")->trans.y -= 12.0f;

        return &this->instructionText;
    } else if (id == BUSY_SYMBOL) {
        this->AddControl(count, this->busySymbol, 0);
        this->busySymbol.Load("message_window", "FriendRoomBusySymbol", "BusySymbol");
        return &this->busySymbol;
    } else if (id == START_RACE_BUTTON) {
        TextBoxChars chars(entryTextChars); //"Start race"
        this->AddControl(count, this->startRaceButton, 0);
        this->startRaceButton.Load("button", "ExpandedTeamButton", "ExpandedTeamButton", 1, 0, false);
        this->startRaceButton.buttonId = 1;
        this->startRaceButton.SetOnClickHandler(this->onStartRaceClickHandler, 0);
        this->startRaceButton.SetOnSelectHandler(this->onStartRaceSelectHandler);
        this->startRaceButton.SetMessage(UI::BMG_EXTENDEDTEAMS_START);
        return &this->startRaceButton;
    } else if (id >= TEAM_ENTRY_0 && id <= TEAM_ENTRY_11) {
        TextBoxChars chars(entryTextChars);
        const u32 idx = id - TEAM_ENTRY_0;
        this->AddControl(count, this->teamPlayerControl[idx], 0);

        const char *anims[] = {
            "Loop", "Loop", nullptr,
            "Local", "Local", "NetOther", nullptr,
            "LocalFlash", "FlashLocal", "FlashNetOther", nullptr,
            nullptr};

        char variant[16];
        snprintf(variant, 16, "Member%02d", idx);

        ControlLoader loader(&this->teamPlayerControl[idx]);
        loader.Load("button", "ExpandedTeamPlayerEntry", variant, anims);

        this->teamPlayerControl[idx].animator.GetAnimationGroupById(0).PlayAnimationAtFrame(0, 0.0f);
        this->teamPlayerControl[idx].animator.GetAnimationGroupById(1).PlayAnimationAtFrame(1, 0.0f);
        this->teamPlayerControl[idx].animator.GetAnimationGroupById(2).PlayAnimationAtFrame(1, 0.0f);

        this->rowPlaces[idx] = this->teamPlayerControl[idx].positionAndscale[0].position;
        this->teamPlayerControl[idx].isHidden = true;
        return &this->teamPlayerControl[idx];
    } else if (id >= TEAM_ENTRY_ARROW_0 && id <= TEAM_ENTRY_ARROW_11) {
        TextBoxChars chars(entryTextChars);
        const u32 idx = id - TEAM_ENTRY_ARROW_0;
        this->AddControl(count, this->teamPlayerArrows[idx], 0);

        char variant[16];
        snprintf(variant, 16, "player%d", idx + 1);

        this->teamPlayerArrows[idx].Load(UI::buttonFolder, "ExpandedTeamPlayerArrow", variant, 1, 0, true);
        this->teamPlayerArrows[idx].buttonId = 2 + idx;
        this->teamPlayerArrows[idx].SetOnClickHandler(this->onArrowClickHandler, 0);
        this->teamPlayerArrows[idx].SetOnSelectHandler(this->onArrowSelectHandler);

        if (id == TEAM_ENTRY_ARROW_0) {
            this->teamPlayerArrows[idx].SelectInitial(0);
        }

        // Rotate left-side arrows
        if (idx % 2 == 0) {
            this->teamPlayerArrows[idx].layout.layout.rootPane->rotate.z = -180.0f;
        }

        this->teamPlayerArrows[idx].isHidden = true;
        return &this->teamPlayerArrows[idx];
    } else if (id >= TEAM_COLOR_0 && id < TEAM_COLOR_0 + TeamColorList::keyCount) {
        return this->colorList.LoadKey(*this, count, id - TEAM_COLOR_0, this->onColorClickHandler);
    }

    return nullptr;
}

void ExtendedTeamSelect::OnBackButtonClick(PushButton &button, u32 hudSlotId) {
    if (this->colorList.IsOpen()) {
        this->ShowColorList(false);
    } else {
        this->OnBackPress(hudSlotId);
    }
}

void ExtendedTeamSelect::OnBackPress(u32 hudSlotId) {
    if (this->colorList.IsOpen()) {
        this->PlaySound(SOUND_ID_BACK_PRESS, -1);
        this->ShowColorList(false);
        return;
    }
    if (!this->backButton.isHidden) {
        this->nextPageId = PAGE_NONE;
        this->EndStateAnimated(1, this->backButton.GetAnimationFrameSize());
    }
}

void ExtendedTeamSelect::OnStartRaceClick(PushButton &button, u32 hudSlotId) {
    Pages::FriendRoomWaiting *friendRoomWaiting = SectionMgr::sInstance->curSection->Get<Pages::FriendRoomWaiting>();

    if (!this->manager->IsInactiveStatus()) {
        if (this->isHost) {
            this->manager->SendStartRacePacket();
            if (this->manager->IsSelectingStatus()) {
                this->manager->SetStatusExternal(ExtendedTeamManager::STATUS_WAITING_POST);
            }
        } else {
            this->manager->SendAckStartRacePacket();
            this->nextPageId = PAGE_CHARACTER_SELECT;
            this->EndStateAnimated(0, this->startRaceButton.GetAnimationFrameSize());
        }

        friendRoomWaiting->countdown.SetInitial(20.0f);
        friendRoomWaiting->countdown.isActive = true;
    }
}

//a player's arrow: the list of colors for their team
void ExtendedTeamSelect::OnArrowClick(PushButton &button, u32 hudSlotId) {
    const u32 row = button.buttonId - 2;
    if (!this->isHost || row >= this->playerCount || this->colorList.IsOpen()) return;
    const ExtendedTeamPlayer &player = this->manager->GetPlayerInfo()[row];
    this->listedAid = player.aid;
    this->listedPlayerOnAid = player.playerIdOnConsole;
    this->colorList.Open(player.team);
    this->ShowColorList(true);
}

//its color picked
void ExtendedTeamSelect::OnColorClick(PushButton &key, u32 hudSlotId) {
    if (!this->colorList.IsOpen()) return;
    const ExtendedTeamID team = TeamColorList::GetTeam(key);
    const ExtendedTeamPlayer *players = this->manager->GetPlayerInfo();
    for (u32 row = 0; row < this->playerCount; ++row) {
        if (!this->IsListed(players[row].aid, players[row].playerIdOnConsole) || players[row].team == team) continue;
        this->UpdatePlayerTeam(row, team);
        this->manager->SendUpdateTeamsPacket();
    }
    this->ShowColorList(false);
}

//What isn't hidden or shown each frame (BeforeControlUpdate); closing the list puts the cursor back on its player's arrow
void ExtendedTeamSelect::ShowColorList(bool isShown) {
    const bool hasBack = isShown || !this->manager->hasFriendRoomStarted;
    this->backButton.isHidden = !hasBack;
    TeamColorList::SetReachable(this->backButton, hasBack);
    if (isShown) return;
    this->colorList.Close();
    u32 cursor = 0;
    const ExtendedTeamPlayer *players = this->manager->GetPlayerInfo();
    for (u32 row = 0; row < this->playerCount; ++row) {
        if (this->IsListed(players[row].aid, players[row].playerIdOnConsole)) cursor = row;
    }
    TeamColorList::SetReachable(this->teamPlayerArrows[cursor], true);
    this->teamPlayerArrows[cursor].Select(0);
}

void ExtendedTeamSelect::UpdatePlayerTeam(u32 idx, ExtendedTeamID team) {
    this->manager->SetPlayerTeam(idx, team);
    ExtendedTeamSelect::ChangeVRButtonColors(this->teamPlayerControl[idx], team);
    ExtendedTeamSelect::ChangeArrowColor(this->teamPlayerArrows[idx], team);
}

void ExtendedTeamSelect::ChangeArrowColor(PushButton &arrow, ExtendedTeamID team) {
    u8 nr, ng, nb;
    ExtendedTeamSelect::GetTeamColor(team, nr, ng, nb);
    if (team == TEAM_BLACK) nr = ng = nb = 96;  //its own isn't seen on the menus' black

    nw4r::lyt::Material *arrowBorder = arrow.layout.GetPaneByName("border")->GetMaterial();
    arrowBorder->tevColours[0].r = nr;
    arrowBorder->tevColours[0].g = ng;
    arrowBorder->tevColours[0].b = nb;
    arrowBorder->tevColours[0].a = 255;
    arrowBorder->tevColours[1].r = nr;
    arrowBorder->tevColours[1].g = ng;
    arrowBorder->tevColours[1].b = nb;
    arrowBorder->tevColours[1].a = 255;
}

void ExtendedTeamSelect::UpdatePlayerTeamByAID(u8 aid, u8 playerIdOnConsole, ExtendedTeamID team) {
    for (int i = 0; i < 12; ++i) {
        if (this->manager->GetPlayerAID(i, playerIdOnConsole) == aid) {
            this->UpdatePlayerTeam(i, team);
        }
    }
}

/*
    The team rows of Check Members (the VR page: MenuOther's control/blyt/common_w100_earth_mii_point_wifi), the vote (MenuOther's
    control/blyt/common_w058_vote) and the team select (UIAssets' button/blyt/common_w100_earth_mii_point_wifi, Retro Rewind's) all
    show the team as a band (black_parts_r_l and _r_r) under the row's stripes (line_t and line_t_00), fading out to the row's ends.
    The pack's own two layouts make the stripes dark, (45, 45, 45) at 221/255 on Check Members and (107, 107, 107) at 160 on the vote
    (Retro Rewind's team select row has them white at 30), so a team showed as thin dark lines. The stripes are let through about a
    quarter as strong, the band keeps some color at the row's ends, and the row's top and bottom lines (bou_t, bou_t_00) take the team
    color too. None of these layouts' animations touch those panes.
*/
static const u8 teamRowStripesAlpha = 70;
static const u8 teamRowBandEndAlpha = 140; //the band's alpha at the row's ends (it's 255 in the middle)

static void BrightenTeamRow(LayoutUIControl &row, u8 r, u8 g, u8 b) {
    const char *const stripes[2] = {"line_t", "line_t_00"};
    for (int i = 0; i < 2; ++i) {
        nw4r::lyt::Pane *pane = row.layout.GetPaneByName(stripes[i]);
        if (pane != nullptr) pane->alpha = teamRowStripesAlpha;
    }
    //vertex colors: top left, top right, bottom left, bottom right; each half of the band fades out toward its row end
    nw4r::lyt::Picture *right = static_cast<nw4r::lyt::Picture *>(row.layout.GetPaneByName("black_parts_r_r"));
    if (right != nullptr) right->vertexColours[1].a = right->vertexColours[3].a = teamRowBandEndAlpha;
    nw4r::lyt::Picture *left = static_cast<nw4r::lyt::Picture *>(row.layout.GetPaneByName("black_parts_r_l"));
    if (left != nullptr) left->vertexColours[0].a = left->vertexColours[2].a = teamRowBandEndAlpha;

    const char *const lines[2] = {"bou_t", "bou_t_00"};
    for (int i = 0; i < 2; ++i) {
        nw4r::lyt::Pane *pane = row.layout.GetPaneByName(lines[i]);
        if (pane == nullptr) continue;
        nw4r::lyt::Material *mat = pane->GetMaterial();
        mat->tevColours[1].r = r;
        mat->tevColours[1].g = g;
        mat->tevColours[1].b = b;
        mat->tevColours[1].a = 255;
    }
}

const void ExtendedTeamSelect::ChangeVRButtonColors(LayoutUIControl &button, ExtendedTeamID team) {
    button.SetPaneVisibility("blue_null", false);
    button.SetPaneVisibility("red_null", true);

    nw4r::lyt::Pane *teamColorPane1 = button.layout.GetPaneByName("black_parts_r_l");
    nw4r::lyt::Pane *teamColorPane2 = button.layout.GetPaneByName("black_parts_r_r");
    nw4r::lyt::Material *teamColor1 = teamColorPane1->GetMaterial();
    nw4r::lyt::Material *teamColor2 = teamColorPane2->GetMaterial();
    teamColorPane1->alpha = teamColorPane2->alpha = 255;

    u8 r, g, b;
    ExtendedTeamSelect::GetTeamColor(team, r, g, b);

    for (int i = 0; i < 2; i++) {
        teamColor1->tevColours[i].r = teamColor2->tevColours[i].r = r;
        teamColor1->tevColours[i].g = teamColor2->tevColours[i].g = g;
        teamColor1->tevColours[i].b = teamColor2->tevColours[i].b = b;
        teamColor1->tevColours[i].a = teamColor2->tevColours[i].a = 255;
    }

    BrightenTeamRow(button, r, g, b);
}

//the team screens' colors, by team (ExtendedTeamID: a team is its color). The six old ones as they were; the others (asked 2026-12-14:
//more team colors) with the HUD color presets' names, in values that show as a team
static const u8 TEAM_COLORS[TEAM_COUNT][3] = {
    {255, 0, 0}, //Red
    {33, 33, 33}, //Black, #212121
    {255, 255, 0}, //Yellow
    {0, 255, 0}, //Green
    {0, 64, 255}, //Blue
    {185, 242, 255}, //Diamond, #B9F2FF
    {255, 255, 255}, //White
    {255, 140, 0}, //Orange
    {144, 0, 255}, //Purple
    {255, 105, 180}, //Pink
    {128, 128, 0}, //Olive, #808000 (magenta until Beta 57)
    {0, 224, 255}, //Cyan
    {202, 155, 255}, //Lavender
    {212, 175, 55}, //Gold
    {80, 200, 120} //Emerald
};

//offline: the series' teams, six different ones at random among all of them (RandomizeTeamColors); the Offline Team Size setting's
//first team is offlineTeams[0], the next offlineTeams[1]... (ExtendedTeamManager::ConfigureOfflineTeams)
static ExtendedTeamID offlineTeams[USUAL_TEAM_COUNT] = { TEAM_RED, TEAM_BLACK, TEAM_YELLOW, TEAM_GREEN, TEAM_BLUE, TEAM_DIAMOND };

void ExtendedTeamSelect::RandomizeTeamColors() {
    ExtendedTeamID all[TEAM_COUNT];
    for (u32 t = 0; t < TEAM_COUNT; ++t) all[t] = static_cast<ExtendedTeamID>(t);
    Random random;
    for (u32 i = 0; i < USUAL_TEAM_COUNT; ++i) { //the first six of a random order
        const u32 other = i + random.NextLimited(TEAM_COUNT - i);
        const ExtendedTeamID team = all[i];
        all[i] = all[other];
        all[other] = team;
        offlineTeams[i] = all[i];
    }
}

ExtendedTeamID ExtendedTeamSelect::GetOfflineTeam(u32 idx) {
    return idx < USUAL_TEAM_COUNT ? offlineTeams[idx] : TEAM_COUNT;
}

void ExtendedTeamSelect::GetTeamColor(ExtendedTeamID team, u8 &r, u8 &g, u8 &b) {
    if (team >= TEAM_COUNT) {
        r = 0;
        g = 0;
        b = 0;
    } else {
        r = TEAM_COLORS[team][0];
        g = TEAM_COLORS[team][1];
        b = TEAM_COLORS[team][2];
    }
}

}  // namespace UI
}  // namespace Pulsar
