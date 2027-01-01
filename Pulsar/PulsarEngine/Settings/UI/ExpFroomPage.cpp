#include <MarioKartWii/UI/Page/Other/Globe.hpp>
#include <MarioKartWii/3D/GlobeMgr.hpp>
#include <core/System/SystemManager.hpp>
#include <PulsarSystem.hpp>
#include <Settings/UI/ExpFroomPage.hpp>
#include <Settings/UI/ModeBubble.hpp>
#include <UI/ExtendedTeamSelect/ExtendedTeamManager.hpp>
#include <UI/EventTable/EventTable.hpp>
#include <UI/EventTable/RoomTable.hpp>
#include <UI/TeamSelect/TeamSelect.hpp>
#include <UI/UI.hpp>
#include <Settings/UI/ExpWFCMainPage.hpp>
#include <DirectJoin/DirectJoin.hpp>
#include <DirectJoin/DirectJoinUI.hpp>
#include <DirectJoin/FindRoom.hpp>
#include <DirectJoin/JoinCode.hpp>
#include <Network/HostSwitch.hpp>
#include <MarioKartWii/UI/Layout/ControlLoader.hpp>
#include <MarioKartWii/UI/Text/Text.hpp>
#include <include/c_wchar.h>

namespace Pulsar {
namespace UI {

kmWrite32(0x805d8260, 0x60000000); //nop initcontrolgroup

u8 ExpFroom::hostGameMode = ExpFroom::unknownHostGameMode;

/*The Direct Join room code goes in the middle of the top bar (TopMenuOverlay's bg/MenuObiTop), right above the Mii heads: the friend room
puts them in a row centered on x 0 at y 136 (FriendRoomManager::AfterControlUpdate, 50 apart), so a host alone has its head in the middle.
Its look is the globe's friend code line under a Mii name (globe/NameWindow's user_id and its shadow, kart_kanji_font at 25.8), with the
name and flag hidden. The text box is centered on the control: x 0 in both formats.
Above the heads, the bar's teal line is at y 194 and the screen ends at 228. Left of the heads the line rises to a spike (y 205 at its top;
x -107 in 16:9, where the bar is stretched, -79 in 4:3), so the text stays above y 207: at scale 0.75 the line's center is 12 x 0.75 under
the control, its base line 8.4 x 0.75 under that center, and capitals about 13 tall. "Room Code: 1234-5678-9012" is 255 wide*/
static const float roomCodeScale = 0.75f;
static const float roomCodeY = 224.5f; //the text's center at 215.5: base line at 209.2, tops at about 222

static void LoadRoomCode(LayoutUIControl& control) {
    static const char* noAnimGroups[2] = { nullptr, nullptr }; //the brctr has no groups, but a nullptr list is never safe (ModeBubble.cpp)
    ControlLoader loader(&control);
    loader.Load("globe", "NameWindow", "Name", noAnimGroups);
    control.SetPaneVisibility("mii_name_null", false);
    control.SetPaneVisibility("flag_null", false);
    PositionAndScale& place = control.positionAndscale[0];
    place.position.x = 0.0f;
    place.position.y = roomCodeY;
    place.scale.x = roomCodeScale;
    place.scale.z = roomCodeScale;
    control.CalcPositions();
    control.isHidden = true;
}

ExpFroom::ExpFroom() : areControlsHidden(false), modeBubbleBmg(0), modeBubbleFrame(0), modeBubbleWidth(0.0f), modeBubbleX(0.0f),
    isModeBubblePlaced(false), serverBubbleBmg(0), serverBubbleFrame(0), serverBubbleWidth(0.0f), roomCodeShown(0), isRoomCodeSet(false),
    startCheck(START_CHECK_NONE), heldStartMode(0), heldStartPacket(0), isTableOpening(false) {
        this->onSettingsClickHandler.subject = this;
        this->onSettingsClickHandler.ptmf = &ExpFroom::OnSettingsButtonClick;
        this->onTeamsClickHandler.subject = this;
        this->onTeamsClickHandler.ptmf = &ExpFroom::OnTeamsButtonClick;
        this->onKickClickHandler.subject = this;
        this->onKickClickHandler.ptmf = &ExpFroom::OnKickButtonClick;
        this->onCloseClickHandler.subject = this;
        this->onCloseClickHandler.ptmf = &ExpFroom::OnCloseButtonClick;
        this->onButtonSelectHandler.ptmf = &ExpFroom::ExtOnButtonSelect;
}

void ExpFroom::OnInit() {

    this->InitControlGroup(13); //5 usually + settings, teams and kick buttons + the mode bubble + the room code + the room server bubble + who is gone (2)
    FriendRoom::OnInit();
    this->startButton.SetOnClickHandler(this->onCloseClickHandler, 0); //Close: the host settings, not the mode list

    this->AddControl(5, settingsButton, 0);
    this->settingsButton.Load(UI::buttonFolder, "Settings1P", "Settings", 1, 0, false);
    this->settingsButton.buttonId = 5;
    this->settingsButton.SetOnClickHandler(this->onSettingsClickHandler, 0);
    this->settingsButton.SetOnSelectHandler(this->onButtonSelectHandler);
    this->topSettingsPage = SettingsPanel::id;

    this->AddControl(6, teamsButton, 0);
    this->teamsButton.Load(UI::buttonFolder, "FroomButton", "Teams", 1, 0, false);
    this->teamsButton.buttonId = 6;
    this->teamsButton.SetOnClickHandler(this->onTeamsClickHandler, 0);
    this->teamsButton.SetOnSelectHandler(this->onButtonSelectHandler);

    this->AddControl(7, kickButton, 0);
    this->kickButton.Load(UI::buttonFolder, "FroomButton", "Kick", 1, 0, false);
    this->kickButton.buttonId = 7;
    this->kickButton.SetOnClickHandler(this->onKickClickHandler, 0);
    this->kickButton.SetOnSelectHandler(this->onButtonSelectHandler);

    this->AddControl(8, this->modeBubble, 0);
    ModeBubble::Load(this->modeBubble);
    this->modeBubbleBmg = 0;

    this->AddControl(9, this->roomCode, 0);
    LoadRoomCode(this->roomCode);
    this->isRoomCodeSet = false;

    this->AddControl(10, this->serverBubble, 0);
    ModeBubble::Load(this->serverBubble);
    this->serverBubbleBmg = 0;

    for(u32 i = 0; i < RoomMessages::Bubbles::count; ++i) {
        this->AddControl(11 + i, this->messagePills[i], 0);
        RoomMessages::Bubbles::Load(this->messagePills[i], UI::controlFolder, "PULModeBubble");
    }
}

void ExpFroom::OnResume() {
    if(this->startCheck == START_CHECK_HELD) {
        //the mode list closed on a held start: the host settings come up next frame (AfterControlUpdate), the room's controls stay hidden
        this->startCheck = START_CHECK_OPENING;
        this->areControlsHidden = true;
        FriendRoom::OnResume();
        return;
    }
    if(this->areControlsHidden) GlobeMgr::sInstance->DisplayMii();
    this->areControlsHidden = false;
    FriendRoom::OnResume();
    if(this->startCheck == START_CHECK_CONFIRMED) this->SendHeldStart();
    this->startCheck = START_CHECK_NONE;
}

void ExpFroom::OnActivate() {
    DirectJoin::FindRoom::OnLobbyShown();
    hostGameMode = unknownHostGameMode; //a guest learns it from this room's host
    this->isModeBubblePlaced = false;
    this->isRoomCodeSet = false; //a new room can have a new code
    this->messageBubbles.Init(&this->messagePills[0], &this->messagePills[1], RoomMessages::Bubbles::LOOK_MENU, 0.0f, 84.0f, 0.5f, 560.0f); //under the Mii heads
    RoomMessages::OnRaceShown(); //a Grand Prix's last race: only the first lobby after it says it again
    this->startCheck = START_CHECK_NONE;
    ExpWFCModeSel::ClearModeContexts();
    System::sInstance->netMgr.region = 0x29A;
    //the room's table (RoomTable): kept when the room comes back after a GP, which opens it; a new table in another room
    const RKNet::Controller* controller = RKNet::Controller::sInstance;
    const u32 groupId = controller != nullptr ? controller->subs[controller->currentSub].groupId : 0;
    RoomTable::OnRoomEntered(SectionMgr::sInstance->curSection->sectionId, groupId);
    this->isTableOpening = RoomTable::IsPending();
    if(ExpSection::GetSection()->GetPulPage<EventTablePage>() == nullptr) RoomTable::ClearPending(); //no page here: its picture is still made
    FriendRoom::OnActivate();
    //Without this the extended teams state stays DONE after the first race: coming back to the teams page, BeforeControlUpdate would
    //see it and start the race at once, which shows as a jump to the character select
    if(ExtendedTeamManager::sInstance != nullptr) ExtendedTeamManager::sInstance->Reset();
}
void ExpFroom::ExtOnButtonSelect(PushButton& button, u32 hudSlotId) {
    if(button.buttonId == 5) {
        u32 bmgId = BMG_SETTINGS_BOTTOM + 1;
        if(this->topSettingsPage == PAGE_VS_TEAMS_VIEW) bmgId += 1;
        else if(this->topSettingsPage == PAGE_BATTLE_MODE_SELECT) bmgId += 2;
        this->bottomText.SetMessage(bmgId, 0);
    }
    else if(button.buttonId == 6) this->bottomText.SetMessage(BMG_TEAMS_BOTTOM, 0);
    else if (button.buttonId == 7) this->bottomText.SetMessage(BMG_KICK_BOTTOM, 0);
    else this->OnButtonSelect(button, hudSlotId);
}

void ExpFroom::OnSettingsButtonClick(PushButton& button, u32 hudSlotId) {
    this->areControlsHidden = true;
    ExpSection::GetSection()->GetPulPage<SettingsPanel>()->prevPageId = PAGE_FRIEND_ROOM;
    this->AddPageLayer(static_cast<PageId>(this->topSettingsPage), 0);
}

void ExpFroom::OnTeamsButtonClick(PushButton& button, u32 hudSlotId) {
    this->areControlsHidden = true;
    if(Settings::Mgr::Get().GetSettingValue(Settings::SETTINGSTYPE_HOST, SETTINGHOST_RADIO_EXTENDEDTEAMS) == EXTENDEDTEAMS_ENABLED) {
        this->AddPageLayer(static_cast<PageId>(PULPAGE_EXTENDEDTEAMSELECT), 0);
    }
    else {
        this->AddPageLayer(static_cast<PageId>(PULPAGE_TEAMSELECT), 0);
    }
}

void ExpFroom::OnKickButtonClick(PushButton& button, u32 hudSlotId) {
    this->areControlsHidden = true;
    this->AddPageLayer(static_cast<PageId>(PULPAGE_ROOMKICK), 0);
}

//the host, with another console in the room: when the room shows its Start button (FriendRoom::AfterControlUpdate)
static bool CanHostStart() {
    const RKNet::Controller* controller = RKNet::Controller::sInstance;
    const RKNet::ControllerSub& sub = controller->subs[controller->currentSub];
    return sub.localAid == sub.hostAid && (sub.availableAids & ~(1 << sub.localAid)) != 0;
}

//The host's Close (asked 2026-12-14: "make the close button just go to this screen and not go to the original screen"): the host settings
//with their Start, as after a mode list's start (HoldStart), next frame (AfterControlUpdate opens the panel). The game's own Close
//(FriendRoom::OnStartButtonClick, 805d906c) opened the mode list (page 0x9e)
void ExpFroom::OnCloseButtonClick(PushButton& button, u32 hudSlotId) {
    if(!CanHostStart() || this->startCheck != START_CHECK_NONE) return;
    this->startCheck = START_CHECK_OPENING;
    this->areControlsHidden = true;
}

//the start's mode, numbered as the mode list's buttons, from Game Mode: VS (0); Battle's Balloon Battle (2) or Coin Runners (3, Battle
//Type); Worldwide's normal or Online TT start (4 or 5, Worldwide Type; Retro WFC only: Mgr::GetHostGameMode makes it Normal in a Direct
//Join room). Never Team VS (1), removed at the user's request
static const u8 startModeWorldwide = 4;
static u8 GetHostStartMode() {
    const Settings::Mgr& settings = Settings::Mgr::Get();
    switch(settings.GetHostGameMode()) {
        case HOSTGAMEMODE_BATTLE:
            return settings.GetSettingValue(Settings::SETTINGSTYPE_HOST, SETTINGHOST_RADIO_BATTLE) == HOSTBATTLE_COIN ? 3 : 2;
        case HOSTGAMEMODE_WORLDWIDE:
            return settings.GetSettingValue(Settings::SETTINGSTYPE_HOST, SETTINGHOST_RADIO_WORLDWIDE) == HOSTWORLDWIDE_OTT
                ? startModeWorldwide + 1 : startModeWorldwide;
        default: return 0;
    }
}

bool ExpFroom::HoldStart(u32 packet) {
    const u32 messageType = packet >> 24;
    const u32 message = packet >> 8 & 0xFFFF;
    if(messageType != RKNet::ROOM_START || message > 3) return false; //4 and 5 take the room to the worldwide ones: no check
    ExpFroom* page = SectionMgr::sInstance->curSection->Get<ExpFroom>();
    if(page == nullptr || page->startCheck == START_CHECK_SENDING) return false;
    page->startCheck = START_CHECK_HELD;
    page->heldStartMode = message;
    page->heldStartPacket = packet;
    return true;
}

bool ExpFroom::IsStartHeld(u32 packet) {
    const ExpFroom* page = SectionMgr::sInstance->curSection->Get<ExpFroom>();
    return page != nullptr && page->startCheck == START_CHECK_HELD && page->heldStartPacket == packet;
}

void ExpFroom::EndStartCheck(bool isStarting) {
    if(this->startCheck == START_CHECK_OPEN) this->startCheck = isStarting ? START_CHECK_CONFIRMED : START_CHECK_NONE;
}

//What FriendRoomMessages::OnModeButtonClick does for a start, which HoldStart held: a new message id, the start to every guest (with what
//SetBroadcastROOMPacket changes for them), and the start as the host's sent message, which the host's own room handles like a guest's
//(UnkFriendRoomManager::Update): the globe shows it and the room closes
void ExpFroom::SendHeldStart() {
    if(!CanHostStart()) return; //everybody else left meanwhile: the room has no Start button then either
    const RKNet::Controller* controller = RKNet::Controller::sInstance;
    const RKNet::ControllerSub& sub = controller->subs[controller->currentSub];
    Pages::FriendRoomManager* mgr = SectionMgr::sInstance->curSection->Get<Pages::FriendRoomManager>();
    if(mgr == nullptr) return;
    this->heldStartMode = GetHostStartMode(); //as the panel left the Battle setting
    ++mgr->lastMessageId;
    RKNet::ROOMPacketReg start;
    start.packetArg = RKNet::ROOM_START << 24 | this->heldStartMode << 8 | mgr->lastMessageId;
    this->startCheck = START_CHECK_SENDING;
    DirectJoin::FindRoom::OnLobbyStart();
    SetBroadcastROOMPacket(RKNet::ROOMHandler::sInstance, start.packetArg);
    this->startCheck = START_CHECK_NONE;
    //a worldwide start is a VS start in the host's own room, as the mode list's click kept it (RemapAndStoreSentMessage,
    //AutoTrackSelect/ExpFroomMessages.cpp): its start bits take the room to the worldwide (Network/FriendRoomRegional.cpp)
    if(this->heldStartMode >= startModeWorldwide) start.packetArg &= 0xFF0000FF;
    mgr->lastSentPacket = start.packet;
    mgr->localAid = sub.localAid;
}

//the room server bubble's text (ExpFroom::UpdateServerBubble)
static u32 GetServerBubbleBmg(DirectJoin::TraversalStatus status) {
    switch(status) {
        case DirectJoin::TRAVERSAL_CONNECTED: return BMG_ROOM_SERVER_CONNECTED;
        case DirectJoin::TRAVERSAL_NO_ANSWER: return BMG_ROOM_SERVER_NO_ANSWER;
        case DirectJoin::TRAVERSAL_NOT_FOUND: return BMG_ROOM_SERVER_NOT_FOUND;
        case DirectJoin::TRAVERSAL_CODE_IN_USE: return BMG_ROOM_SERVER_CODE_IN_USE;
        default: return BMG_ROOM_SERVER_OFF;
    }
}

void ExpFroom::AfterControlUpdate() {
    Network::HostSwitch::UpdateLobby(*this);
    DirectJoin::FindRoom::UpdateGuestLobby();
    FriendRoom::AfterControlUpdate();
    const bool isFree = this->startCheck == START_CHECK_NONE && !this->areControlsHidden;
    if(isFree) DirectJoin::UpdateLobbyQuestion(*this);
    DirectJoin::FindRoom::UpdateLobby(*this, isFree);

    //a Direct Join room has no friend roster to add to
    if(DirectJoin::Mgr::IsActive()) {
        this->addFriendsButton.isHidden = true;
        this->addFriendsButton.manipulator.inaccessible = true;
    }
    const Section* section = SectionMgr::sInstance->curSection;

    //the held start's host settings: the panel comes up over the room, as from the Settings button, but with only the host page
    if(this->startCheck == START_CHECK_OPENING && section->GetTopLayerPage() == this) {
        if(CanHostStart()) {
            this->startCheck = START_CHECK_OPEN;
            SettingsPanel* panel = ExpSection::GetSection()->GetPulPage<SettingsPanel>();
            panel->prevPageId = PAGE_FRIEND_ROOM;
            panel->BeginStartCheck();
            this->AddPageLayer(static_cast<PageId>(SettingsPanel::id), 0);
        }
        else { //everybody else left while the mode list closed
            this->startCheck = START_CHECK_NONE;
            this->areControlsHidden = false;
        }
    }
    //the room's table over the room (as the settings panel): by itself after a GP, and with - / L / Z (the vote's Event Table buttons)
    if(this->startCheck == START_CHECK_NONE && !this->areControlsHidden && section->GetTopLayerPage() == this
        && ExpSection::GetSection()->GetPulPage<EventTablePage>() != nullptr && !EventTablePage::IsRoomClosing()
        && (this->isTableOpening || (RoomTable::HasTable() && EventTablePage::IsTogglePressed()))) {
        this->isTableOpening = false;
        this->areControlsHidden = true;
        this->AddPageLayer(static_cast<PageId>(EventTablePage::id), 0);
    }
    //the table's picture, again after the host's changes, whether the table is open or not (this page goes on under the others)
    if(RoomTable::HasTable() && !RoomTable::IsPending()) RoomTable::StartPicture(false);
    Pages::Globe* globe = section->Get<Pages::Globe>();
    Pages::FriendRoomWaiting* waiting = section->Get<Pages::FriendRoomWaiting>();
    Pages::FriendRoomManager* mgr = section->Get<Pages::FriendRoomManager>();

    const bool hidden = this->areControlsHidden;
    this->messagesButton.isHidden = hidden;
    this->backButton.isHidden = hidden;
    this->bottomText.isHidden = hidden;
    this->settingsButton.isHidden = hidden;
    this->teamsButton.isHidden = hidden;
    globe->message.isHidden = hidden;
    globe->miiName.isHidden = hidden;
    for(FriendMatchingPlayer* player = &mgr->miiIcons[0]; player < &mgr->miiIcons[24]; player++) player->isHidden = hidden;
    mgr->titleText.isHidden = hidden;
    if(hidden) { //these get updated by the game too, so only need to update their isHidden when they should be forced hidden
        this->startButton.isHidden = hidden;
        this->addFriendsButton.isHidden = hidden;
        waiting->messageWindow.isHidden = hidden;
        mgr->busySymbol.isHidden = hidden;
        GlobeMgr* globeMgr = GlobeMgr::sInstance;
        globeMgr->earthmodel->isMiiShown = false;
        globeMgr->ResetGlobeMii();

    }
    bool hostButtonsHidden = true; //Kick, and Change Teams if the room has teams: only for hosts when >2players in room
    if(!hidden) {
        const RKNet::Controller* controller = RKNet::Controller::sInstance;
        const RKNet::ControllerSub& sub = controller->subs[controller->currentSub];
        if(sub.hostAid == sub.localAid && sub.playerCount >= 2) hostButtonsHidden = false;
    }
    //Team VS is gone (2026-12-14): teams are Extended Teams', or a battle's red and blue (TeamSelect's page sets those too); none for the
    //worldwide starts, which leave the room
    const Settings::Mgr& settings = Settings::Mgr::Get();
    const u8 hostMode = settings.GetHostGameMode();
    const bool hasTeams = hostMode != HOSTGAMEMODE_WORLDWIDE
        && (hostMode == HOSTGAMEMODE_BATTLE
            || settings.GetSettingValue(Settings::SETTINGSTYPE_HOST, SETTINGHOST_RADIO_EXTENDEDTEAMS) == EXTENDEDTEAMS_ENABLED);
    const bool teamsHidden = hidden || hostButtonsHidden || !hasTeams;
    this->teamsButton.isHidden = teamsHidden;
    this->teamsButton.manipulator.inaccessible = teamsHidden;
    this->kickButton.isHidden = hidden || hostButtonsHidden;
    this->kickButton.manipulator.inaccessible = hidden || hostButtonsHidden;

    //the host's Game Mode: the host's own setting (the Game Mode scroller takes effect at once), or what the host's packets say
    const RKNet::Controller* controller = RKNet::Controller::sInstance;
    const RKNet::ControllerSub& sub = controller->subs[controller->currentSub];
    const u8 gameMode = sub.hostAid == sub.localAid ? Settings::Mgr::Get().GetHostLiveMode() : hostGameMode; //Worldwide's type too
    this->UpdateModeBubble(hidden || gameMode == unknownHostGameMode ? 0 : ModeBubble::GetBmg(gameMode));
    this->UpdateServerBubble(hidden || !DirectJoin::Mgr::IsActive() ? 0 : GetServerBubbleBmg(DirectJoin::GetTraversalStatus()));
    this->UpdateRoomCode(hidden);
    this->messageBubbles.Update(hidden);
}

//Only on the Direct Join host's screen, from when its code exists (the room is made after that, so always in the room), as long as the
//room's controls show (not under the settings, teams and kick pages)
void ExpFroom::UpdateRoomCode(bool hidden) {
    const DirectJoin::Mgr& mgr = DirectJoin::Mgr::sInstance;
    //(one who took the room over has it from the room server a moment later)
    const bool hasCode = DirectJoin::Mgr::IsHost() && mgr.joinCode != 0 && (mgr.stage == DirectJoin::STAGE_HOST_READY || mgr.stage == DirectJoin::STAGE_IN_ROOM);
    this->roomCode.isHidden = hidden || !hasCode;
    if(!hasCode) {
        this->isRoomCodeSet = false;
        return;
    }
    if(this->isRoomCodeSet && this->roomCodeShown == mgr.joinCode) return;
    static wchar_t text[40]; //"Room Code: " and the code's 14 characters
    wchar_t code[16];
    DirectJoin::FormatJoinCode(mgr.joinCode, code, 16);
    swprintf(text, 40, L"Room Code: %ls", code);
    Text::Info info;
    info.strings[0] = text;
    this->roomCode.SetTextBoxMessage("user_id", BMG_TEXT, &info);
    this->roomCode.SetTextBoxMessage("user_id_shadow", BMG_TEXT, &info);
    this->roomCodeShown = mgr.joinCode;
    this->isRoomCodeSet = true;
}

/*The mode bubble is centered over the right end of the bottom bar's text, its bottom just above the bar, where the user pointed: x 249 and
y -152 on the screen (in screen units: 608 wide in 4:3, 832 in 16:9; the bar's text ends at x 272, its top line is at y -161). The host's
Kick button (2 players or more) has its "Kick" label right above that spot: the bubble then slides left until it is clear of the label.
Left of it, the globe shows the speaker's name and flag (to x 84) with a message*/
static const float modeBubbleScale = 0.45f;
static const float modeBubbleCenterX = 249.0f;
static const float modeBubbleBottomY = -152.0f;
static const float modeBubbleMargin = 6.0f; //from the Kick label and from the screen's sides
//from the Kick button's center to its label's left end, at the button's scale 1: the label ends 20.4 left of the center (text_null's
//scale 1.2 times the text's -17) and "Kick" is 62.4 wide (kart_kanji_font at 27.3 times 1.2)
static const float kickLabelReach = 83.0f;
static const float modeBubbleSlide = 0.2f; //of the way to its place each frame
static const float serverBubbleGap = 3.0f; //between the room server bubble and the mode bubble under it

//control positions are spread over the 832 wide screen in 16:9, while the control is drawn at its own size (608 units = the screen)
static float GetControlSpread() {
    return SystemManager::sInstance->isWideScreen == 1 ? 832.0f / 608.0f : 1.0f;
}

float ExpFroom::GetCornerBubbleX(float half) const {
    const float spread = GetControlSpread();
    const float screenEdge = 304.0f * spread;
    float right = screenEdge - modeBubbleMargin;
    if(!this->kickButton.isHidden) {
        const PositionAndScale& kick = this->kickButton.positionAndscale[0];
        const float kickLabelLeft = kick.position.x * spread - kickLabelReach * kick.scale.x;
        if(kickLabelLeft - modeBubbleMargin < right) right = kickLabelLeft - modeBubbleMargin;
    }
    float center = modeBubbleCenterX;
    if(center + half > right) center = right - half;
    if(center - half < -screenEdge + modeBubbleMargin) center = -screenEdge + modeBubbleMargin + half;
    return center;
}

void ExpFroom::UpdateModeBubble(u32 bmgId) {
    LayoutUIControl& bubble = this->modeBubble;
    bubble.isHidden = bmgId == 0;
    if(bmgId == 0) {
        this->modeBubbleFrame = 0; //each time it shows, it starts bright
        this->isModeBubblePlaced = false;
        return;
    }
    if(this->modeBubbleBmg != bmgId) {
        this->modeBubbleBmg = bmgId;
        this->modeBubbleWidth = ModeBubble::Shape(bubble, bmgId) * modeBubbleScale;
    }

    const float spread = GetControlSpread();
    const float target = this->GetCornerBubbleX(this->modeBubbleWidth / 2);

    if(!this->isModeBubblePlaced) {
        this->modeBubbleX = target;
        this->isModeBubblePlaced = true;
    }
    else {
        const float distance = target - this->modeBubbleX;
        if(distance < 0.5f && distance > -0.5f) this->modeBubbleX = target;
        else this->modeBubbleX += distance * modeBubbleSlide;
    }
    PositionAndScale& place = bubble.positionAndscale[0];
    const float x = this->modeBubbleX / spread;
    const float y = modeBubbleBottomY + ModeBubble::bottom * modeBubbleScale;
    if(place.position.x != x || place.position.y != y || place.scale.x != modeBubbleScale) {
        place.position.x = x;
        place.position.y = y;
        place.scale.x = modeBubbleScale;
        place.scale.z = modeBubbleScale;
        bubble.CalcPositions();
    }
    ModeBubble::Flash(bubble, this->modeBubbleFrame++);
}

//Right above the mode bubble with its right end over the mode bubble's (which slides clear of the host's Kick label, so this one follows
//it), or in the mode bubble's place while that one is hidden (a guest's, until the host's mode is known). Runs after UpdateModeBubble
void ExpFroom::UpdateServerBubble(u32 bmgId) {
    LayoutUIControl& bubble = this->serverBubble;
    bubble.isHidden = bmgId == 0;
    if(bmgId == 0) {
        this->serverBubbleFrame = 0;
        return;
    }
    if(this->serverBubbleBmg != bmgId) {
        this->serverBubbleBmg = bmgId;
        this->serverBubbleWidth = ModeBubble::Shape(bubble, bmgId) * modeBubbleScale;
    }
    const float spread = GetControlSpread();
    const float screenEdge = 304.0f * spread;
    const float half = this->serverBubbleWidth / 2;
    const bool onModeBubble = !this->modeBubble.isHidden;
    float center;
    float bottom = modeBubbleBottomY;
    if(onModeBubble) {
        center = this->modeBubbleX + this->modeBubbleWidth / 2 - half;
        bottom += (ModeBubble::bottom + ModeBubble::top) * modeBubbleScale + serverBubbleGap;
    }
    else center = this->GetCornerBubbleX(half);
    if(center - half < -screenEdge + modeBubbleMargin) center = -screenEdge + modeBubbleMargin + half;

    PositionAndScale& place = bubble.positionAndscale[0];
    const float x = center / spread;
    const float y = bottom + ModeBubble::bottom * modeBubbleScale;
    if(place.position.x != x || place.position.y != y || place.scale.x != modeBubbleScale) {
        place.position.x = x;
        place.position.y = y;
        place.scale.x = modeBubbleScale;
        place.scale.z = modeBubbleScale;
        bubble.CalcPositions();
    }
    //with the mode bubble, in step with its flashing (which has counted this frame already)
    ModeBubble::Flash(bubble, onModeBubble ? this->modeBubbleFrame - 1 : this->serverBubbleFrame++);
}

void ExpFroom::OnMessageBoxClick(Pages::MessageBoxTransparent* msgBoxPage) {
    Section* section = SectionMgr::sInstance->curSection;
    section->activePages[section->layerCount - 1] = msgBoxPage;
    section->layerCount--;
}

void FixLayerCountOnMsgBoxClick(Pages::MessageBoxTransparent* msgBoxPage) {
    Section* section = SectionMgr::sInstance->curSection;
    if(section->layerCount == 9) {
        section->activePages[section->layerCount] = nullptr;
        section->layerCount--;
    }
    msgBoxPage->Reset();
}
kmCall(0x805d860c, FixLayerCountOnMsgBoxClick);

}//namespace UI
}//namespace Pulsar