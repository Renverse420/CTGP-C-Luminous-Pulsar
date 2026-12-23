#include <UI/EventTable/EventTable.hpp>
#include <core/RK/RKSystem.hpp>
#include <UI/EventTable/RoomTable.hpp>
#include <UI/EventTable/KeyboardPage.hpp>
#include <Settings/UI/NumberPadPage.hpp>
#include <UI/ChangeCombo/ChangeCombo.hpp>
#include <UI/ExtendedTeamSelect/ExtendedTeamManager.hpp>
#include <UI/ExtendedTeamSelect/ExtendedTeamSelect.hpp>
#include <core/nw4r/lyt/Material.hpp>
#include <core/rvl/PAD.hpp>
#include <core/rvl/WPAD.hpp>
#include <core/rvl/OS/OSCache.hpp>
#include <core/nw4r/lyt/Picture.hpp>
#include <core/nw4r/lyt/TextBox.hpp>
#include <MarioKartWii/UI/Section/SectionMgr.hpp>
#include <MarioKartWii/UI/Page/Other/SELECTStageMgr.hpp>
#include <MarioKartWii/UI/Page/Other/FriendRoom.hpp>
#include <MarioKartWii/RKNet/RKNetController.hpp>
#include <MarioKartWii/RKNet/USER.hpp>
#include <MarioKartWii/Input/ControllerHolder.hpp>
#include <Settings/UI/ExpFroomPage.hpp>
#include <PulsarSystem.hpp>
#include <include/c_string.h>
#include <Network/PacketExpansion.hpp>
#pragma pack() //PacketExpansion.hpp leaves everything after it packed on single bytes: a float at an odd address stops a real Wii

extern "C" void GXInvalidateTexAll();

//small rather than fast: the code counts against what the mod may take at startup (boot-memory note); none of this is time critical
#pragma optimize_for_size on

namespace Pulsar {
namespace UI {

//---------------- the points ----------------

static const u32 maxRaces = 48; //races of a GP this console keeps points for: the host can set up to 34, a KO room has no end
static const u16 unknownPoints = 0xFFFF;
static const u32 maxRecords = 24; //this GP's players, those who left included
static const u32 lineTextChars = 24; //a table line's text boxes: "Team Lavender" is the longest text they show (EventTablePage::LoadRow)

struct PointsRecord {
    RFL::CreateID createID; //the player's Mii, all 0 if the game gave none: a new player on the same console slot is another record
    u8 aid;
    u8 hudSlot;
    bool isUsed;
    bool hasMii; //mii is the player's (from their USER packet), for the room's table
    u8 team; //Extended Teams' team in the last race, TEAM_COUNT for none
    u8 padding[3];
    u16 before[maxRaces]; //the player's GP total before and after race r (0-based), unknownPoints if they weren't in it
    u16 after[maxRaces];
    wchar_t name[11];
    RFL::StoreData mii;
};

//maxRecords of them, on the system heap, made when the first section loads: static memory counts against what the code may take at
//startup, and a BootHook would change the order of the others (BootHook's positions are list indices)
static PointsRecord* records = nullptr;

static void CreateRecords() {
    if(records != nullptr) return;
    records = EGG::Heap::alloc<PointsRecord>(sizeof(PointsRecord) * maxRecords, 0x4, RKSystem::mInstance.EGGSystem);
    if(records != nullptr) memset(records, 0, sizeof(PointsRecord) * maxRecords);
}
static SectionLoadHook createRecords(CreateRecords);
static s32 firstSeenRace = -1; //the first race of this GP this console set up (SELECTStageMgr::PrepareRace)
static s32 lastSetUpRace = -1;
static bool isGPFinished = false; //this GP's last race went into the room's table
bool EventTablePage::isNextInRoom = false;
bool EventTablePage::isRoomTeamSectionDropped = false;

static s32 GetRaceNumber() { //during a race, the race's (0-based); during a vote, the races played (SELECTStageMgr::OnInit adds 1)
    return SectionMgr::sInstance->sectionParams->onlineParams.currentRaceNumber;
}

static bool IsFriendRoomRace(SectionId id) { return id >= SECTION_P1_WIFI_FRIEND_VS && id <= SECTION_P2_WIFI_FRIEND_COIN; }
static bool IsFriendRoomVote(SectionId id) { return id >= SECTION_P1_WIFI_FROOM_VS_VOTING && id <= SECTION_P2_WIFI_FROOM_COIN_VOTING; }

static bool IsNoMii(const RFL::CreateID& id) {
    const u8* bytes = reinterpret_cast<const u8*>(&id);
    for(u32 i = 0; i < sizeof(RFL::CreateID); ++i) if(bytes[i] != 0) return false;
    return true;
}

static bool IsSameMii(const RFL::CreateID& a, const RFL::CreateID& b) {
    if(IsNoMii(a) || IsNoMii(b)) return true;
    const u8* x = reinterpret_cast<const u8*>(&a);
    const u8* y = reinterpret_cast<const u8*>(&b);
    for(u32 i = 0; i < sizeof(RFL::CreateID); ++i) if(x[i] != y[i]) return false;
    return true;
}

static PointsRecord* FindRecord(u8 aid, u8 hudSlot, const RFL::CreateID& mii, bool add) {
    if(records == nullptr) return nullptr;
    for(u32 i = 0; i < maxRecords; ++i) {
        PointsRecord& rec = records[i];
        if(rec.isUsed && rec.aid == aid && rec.hudSlot == hudSlot && IsSameMii(rec.createID, mii)) return &rec;
    }
    if(!add) return nullptr;
    for(u32 i = 0; i < maxRecords; ++i) {
        PointsRecord& rec = records[i];
        if(rec.isUsed) continue;
        rec.isUsed = true;
        rec.aid = aid;
        rec.hudSlot = hudSlot;
        rec.createID = mii;
        rec.hasMii = false;
        rec.team = TEAM_COUNT;
        rec.name[0] = 0;
        for(u32 race = 0; race < maxRaces; ++race) {
            rec.before[race] = unknownPoints;
            rec.after[race] = unknownPoints;
        }
        return &rec;
    }
    return nullptr;
}

//A race the vote sets up: a new GP, or one whose races before this one this console didn't set up (it joined mid GP, or was away),
//starts the records again
void EventTablePage::OnRaceSetUp() {
    const s32 race = GetRaceNumber();
    if(records == nullptr) return;
    if(race <= 0 || race != lastSetUpRace + 1) {
        for(u32 i = 0; i < maxRecords; ++i) records[i].isUsed = false;
        firstSeenRace = race < 0 ? 0 : race;
    }
    if(race <= 0) isGPFinished = false;
    lastSetUpRace = race;
}

//A player's Mii data as their console sent it (USER packet), if it's the race's Mii: the room's table shows their face
static bool GetMiiData(u8 aid, u8 hudSlot, bool isLocal, const RFL::CreateID& createID, RFL::StoreData& dest) {
    const RKNet::USERHandler* user = RKNet::USERHandler::sInstance;
    if(user == nullptr || hudSlot > 1 || aid >= 12) return false;
    const RKNet::USERPacket& packet = isLocal ? user->toSendPacket : user->receivedPackets[aid];
    const RFL::StoreData& data = packet.rflPacket.rawMiis[hudSlot];
    if(data.miiName[0] == 0) return false;
    if(!IsNoMii(createID) && memcmp(&data.createID, &createID, sizeof(RFL::CreateID)) != 0) return false;
    dest = data;
    return true;
}

//The GP's last race was counted: everybody's GP total (their last known one, for those who left) is the room's table's next GP
static void FinishGP(s32 race) {
    const u8 racesPerGP = System::sInstance->netMgr.racesPerGP; //the races' count less 1, 0xFE in a KO room (no end)
    if(racesPerGP >= 0xFE || race != racesPerGP || isGPFinished || records == nullptr) return;
    isGPFinished = true;
    const RKNet::Controller* controller = RKNet::Controller::sInstance;
    const RKNet::ControllerSub& sub = controller->subs[controller->currentSub];
    RoomTable::GPResult results[maxRecords];
    u32 count = 0;
    for(u32 i = 0; i < maxRecords; ++i) {
        const PointsRecord& rec = records[i];
        if(!rec.isUsed) continue;
        s32 total = -1;
        for(s32 r = race; r >= 0 && total < 0; --r) if(rec.after[r] != unknownPoints) total = rec.after[r];
        if(total < 0) continue;
        RoomTable::GPResult& result = results[count++];
        result.createID = rec.createID;
        result.aid = rec.aid;
        result.hudSlot = rec.hudSlot;
        result.team = rec.team;
        result.isLocal = rec.aid == sub.localAid;
        result.hasMii = rec.hasMii;
        result.total = total;
        memcpy(result.name, rec.name, sizeof(result.name));
        if(rec.hasMii) result.mii = rec.mii;
    }
    RoomTable::AddGP(results, count, ExtendedTeamManager::IsActivated() && ExtendedTeamManager::sInstance != nullptr, sub.groupId);
}

//Right after the game adds the race's points (RacedataScenario::UpdatePoints on the menu scenario: score = previousScore + the race's)
void EventTablePage::RecordRace(const RacedataScenario& scenario) {
    if(!IsFriendRoomRace(SectionMgr::sInstance->curSection->sectionId)) return;
    const s32 race = GetRaceNumber();
    if(race < 0 || race >= static_cast<s32>(maxRaces) || race != lastSetUpRace) return; //a race this console set up
    const RKNet::Controller* controller = RKNet::Controller::sInstance;
    if(controller == nullptr) return;
    const u8 localAid = controller->subs[controller->currentSub].localAid;
    const bool hasTeams = ExtendedTeamManager::IsActivated() && ExtendedTeamManager::sInstance != nullptr;
    const u32 count = scenario.playerCount < maxPlayers ? scenario.playerCount : maxPlayers;
    for(u32 playerId = 0; playerId < count; ++playerId) {
        const RacedataPlayer& player = scenario.players[playerId];
        if(player.playerType != PLAYER_REAL_LOCAL && player.playerType != PLAYER_REAL_ONLINE) continue;
        const u8 aid = controller->aidsBelongingToPlayerIds[playerId];
        if(aid >= 12) continue;
        u8 hudSlot = 0; //a console's players have consecutive ids, its first one first (SELECTHandler::AllocatePlayerIdsToAids)
        for(u32 other = 0; other < playerId; ++other) if(controller->aidsBelongingToPlayerIds[other] == aid) ++hudSlot;
        PointsRecord* rec = FindRecord(aid, hudSlot, player.mii.info.createID, true);
        if(rec == nullptr) continue;
        rec->before[race] = player.previousScore;
        rec->after[race] = player.score;
        //for the room's table: the name, the face and the team as they are now
        if(player.mii.info.name[0] != 0) {
            memcpy(rec->name, player.mii.info.name, sizeof(rec->name));
            rec->name[10] = 0;
        }
        if(GetMiiData(aid, hudSlot, aid == localAid, player.mii.info.createID, rec->mii)) rec->hasMii = true;
        rec->team = hasTeams ? ExtendedTeamManager::sInstance->GetPlayerTeamByAID(aid, hudSlot) : TEAM_COUNT;
    }
    FinishGP(race);
}

//A player's GP total, as their console sends it in the vote (sumPoints, the same on every console; PrepareRace takes it for the race)
static u16 GetSumPoints(u8 aid, u8 hudSlot) {
    const RKNet::Controller* controller = RKNet::Controller::sInstance;
    const RKNet::ControllerSub& sub = controller->subs[controller->currentSub];
    const Network::ExpSELECTHandler& handler = Network::ExpSELECTHandler::Get();
    const RKNet::SELECTPacket* packet = &handler.toSendPacket;
    if(aid != sub.localAid) packet = &handler.receivedPackets[aid];
    return packet->playersData[hudSlot & 1].sumPoints;
}

//---------------- opening it ----------------

static const float closeBeforeVoteEnd = 1.5f; //seconds: the VR page below has to be up when the vote's timer ends
static const float openBeforeVoteEnd = 3.0f;
static const u32 refreshFrames = 30;

bool EventTablePage::IsAvailable() {
    const Section* section = SectionMgr::sInstance->curSection;
    if(!IsFriendRoomVote(section->sectionId)) return false;
    if(RKNet::SELECTHandler::sInstance == nullptr || RKNet::Controller::sInstance == nullptr) return false;
    if(section->Get<Pages::SELECTStageMgr>() == nullptr) return false;
    return ExpSection::GetSection()->GetPulPage<EventTablePage>() != nullptr;
}

static float GetVoteTimeLeft() {
    const Pages::SELECTStageMgr* stage = SectionMgr::sInstance->curSection->Get<Pages::SELECTStageMgr>();
    if(stage == nullptr) return 0.0f;
    return stage->countdown.countdown;
}

bool EventTablePage::IsClosingSoon() {
    return GetVoteTimeLeft() <= openBeforeVoteEnd;
}

//A guest's room follows the host's start only with its own page on top (2026-12-15: a table left open kept the guest in the room)
bool EventTablePage::IsRoomClosing() {
    const Section* section = SectionMgr::sInstance->curSection;
    const Pages::FriendRoomManager* mgr = section->Get<Pages::FriendRoomManager>();
    if(mgr != nullptr && mgr->friendRoomIsEnding) return true;
    const Pages::FriendRoomWaiting* waiting = section->Get<Pages::FriendRoomWaiting>();
    return waiting != nullptr && waiting->phase >= 4; //starting, leaving, can't join, disconnected
}

//the buttons that open and close the table, per controller. The GameCube controller's hint says L (the user's ask, 2026-12-11); Z, the first
//choice, still works
static u16 GetToggleButton(ControllerType type) {
    switch(type) {
        case GCN: return static_cast<u16>(PAD::PAD_BUTTON_L | PAD::PAD_BUTTON_Z);
        case CLASSIC: return WPAD::WPAD_CL_BUTTON_MINUS;
        default: return WPAD::WPAD_BUTTON_MINUS; //Wii Remote, with a Nunchuk or not
    }
}

//the room mode's QR code
static u16 GetQRButton(ControllerType type) {
    switch(type) {
        case GCN: return static_cast<u16>(PAD::PAD_BUTTON_Y);
        case CLASSIC: return WPAD::WPAD_CL_BUTTON_PLUS;
        default: return WPAD::WPAD_BUTTON_PLUS;
    }
}

//Input::State's buttonRaw is the controller's own: PAD for the GameCube controller, WPAD_CL for the Classic Controller, WPAD otherwise
static bool IsButtonPressed(u16 (*buttonOf)(ControllerType)) {
    const SectionMgr* sectionMgr = SectionMgr::sInstance;
    u32 localCount = sectionMgr->sectionParams->localPlayerCount;
    if(localCount > 2) localCount = 2;
    if(localCount == 0) localCount = 1;
    for(u32 i = 0; i < localCount; ++i) {
        const Input::RealControllerHolder* holder = sectionMgr->pad.padInfos[i].controllerHolder;
        if(holder == nullptr || holder->curController == nullptr) continue;
        const u16 held = holder->inputStates[0].buttonRaw;
        const u16 pressed = held & ~holder->inputStates[1].buttonRaw;
        if((pressed & buttonOf(holder->curController->GetType())) != 0) return true;
    }
    return false;
}

bool EventTablePage::IsTogglePressed() {
    return IsButtonPressed(&GetToggleButton);
}

bool EventTablePage::IsQRPressed() {
    return IsButtonPressed(&GetQRButton);
}

bool EventTablePage::IsOnGameCube() {
    const Input::RealControllerHolder* holder = SectionMgr::sInstance->pad.padInfos[0].controllerHolder;
    return holder != nullptr && holder->curController != nullptr && holder->curController->GetType() == GCN;
}

u32 EventTablePage::GetHintBmg() {
    return IsOnGameCube() ? BMG_EVENT_TABLE_HINT : BMG_EVENT_TABLE_HINT_MINUS;
}

bool EventTablePage::IsRoomHost() {
    const RKNet::Controller* controller = RKNet::Controller::sInstance;
    if(controller == nullptr) return false;
    const RKNet::ControllerSub& sub = controller->subs[controller->currentSub];
    return sub.localAid == sub.hostAid;
}

//---------------- the page ----------------

//The table, styled as the race results' rows, in the layout's units (608 x 456, 0 in the middle; a row's panes are in et_null, which is
//location adjusted: in 16:9 they keep their 4:3 shape): a header, then a row per player, best first; left to right the place, the Mii's
//face, the name, the blocks' points and the total
static const float tableTop = 170.0f; //the header's top, below the title bar
static const float tableBottom = -162.0f; //the lowest the last row's shadow goes, above the bottom bar
static const float headerHeight = 22.0f;
static const float headerGap = 4.0f; //between the header and the first row
static const float rowGap = 2.0f; //between two rows' plates, where the upper row's shadow is
static const float raceRowHeight = 28.0f; //the race results' row, which the layout's sizes are for: the rows are never taller
static const float sidePadding = 10.0f;
static const float plateMargin = 4.0f; //on each side, between the table's edge and the plates
static const float borderSize = 2.0f; //the black border around this console's rows
static const float rankWidth = 62.0f; //"12th"
static const float iconWidth = 38.0f; //the face and its shadow
static const float nameWidth = 158.0f; //longer names are squeezed in
static const float nameGap = 6.0f; //between the name and the first block
static const float blockWidth = 50.0f; //"13-16" in the header
static const float blockGap = 4.0f;
static const float totalGap = 8.0f;
static const float totalWidth = 64.0f;

//A text box's font size and height. MKW squeezes a line taller than its text box (Text::GlobalHandler::Calc), and a line is as tall
//as the font: the race results' boxes are taller than their row, overlapping its edges, and so are these
struct TextSize {
    float x;
    float y;
    float boxHeight;
};
//the race results' (position_12players.brlyt's position, player_name, get_point and total_score), for a row of raceRowHeight
static const TextSize rankText ={ 29.4f, 35.7f, 34.0f };
static const TextSize nameText ={ 26.04f, 31.62f, 35.0f };
static const TextSize blockText ={ 23.1f, 28.0f, 35.0f };
static const TextSize totalText ={ 29.4f, 35.7f, 35.0f };
static const TextSize headerText ={ 17.0f, 20.6f, 22.0f }; //the header's, whatever the rows' height

//The font outlines every text in black; the colors fill it, as the race results' ("1st" yellow, the points light blue)
static const u32 rankColor = 0xFFFF39FF;
static const u32 nameColor = 0xFFFFFFFF;
static const u32 pointsColor = 0xA2C9FCFF;
static const u32 headerTextColor = 0xFFFFFFFF;
static const u32 headerPlateColor = 0x0000007F;
static const u32 plateColors[3] ={ 0xFFFFFF66, 0xFFFFFF24, 0xFFFFFF38 }; //a row's glass: its top, its middle and its bottom

//Extended Teams: a player's glass takes the team's color at these alphas (top, middle, bottom); a team's row is stronger
static const u8 teamPlayerAlphas[3] ={ 0x90, 0x40, 0x60 };
static const u8 teamRowAlphas[3] ={ 0xE0, 0xA8, 0xC8 };
static const float teamGap = 6.0f; //between the players and the teams' header
//this console's orange checker (EventTableRow's et_local: dark C0, light C1); with a team, the team's color darker and lighter
static const u8 localDark[3] ={ 255, 100, 0 };
static const u8 localLight[3] ={ 255, 180, 0 };

//The room mode's QR code view: the code (a square plate_top), a line over it saying what it is and one under it saying where the
//picture went
static const float qrSize = 268.0f;
static const float qrCenterY = 4.0f;
static const float qrCaptionY = 156.0f;
static const float qrStatusY = -149.0f;
static const float qrLineWidth = 560.0f;
static const TextSize qrCaptionText ={ 24.0f, 29.0f, 32.0f };
static const TextSize qrStatusText ={ 14.0f, 17.0f, 19.0f };
static const u32 qrStatusColor = 0xB4C3E0FF;

//The host's cursor: how much bigger than its cell the button is, on both sides together (a key is drawn smaller while it isn't chosen), and
//about what it takes of the section's memory
static const float cellMargin = 8.0f;
static const u32 cellMemory = 24000;

static const char* const blockPanes[EventTablePage::maxColumns] ={ "b0", "b1", "b2", "b3" };
static_assert(EventTablePage::maxTeams <= TEAM_COUNT, "Event Table: a row for each of the best Extended Teams teams");
static_assert(RoomTable::maxGPs <= EventTablePage::maxColumns, "Event Table: a column for each of the room table's GPs");

//What Show draws: a row per player (playerCount, order best first), their points per column and total; the columns are races of the
//vote's GP or the room table's GPs (isGPs)
struct EventTablePage::View {
    u32 playerCount;
    s32 columnCount;
    bool isGPs;
    s32 columnFirstRace[maxColumns];
    s32 columnLastRace[maxColumns];
    u32 order[maxPlayers];
    s32 sums[maxPlayers];
    s32 blockPoints[maxPlayers][maxColumns]; //-1 unknown, shown as "-"
    bool isLocal[maxPlayers];
    u32 teams[maxPlayers]; //TEAM_COUNT: none
    Mii* miis[maxPlayers]; //the vote's: its name and face
    const wchar_t* names[maxPlayers]; //the room's, without a Mii
    const MiiGroup* faces; //player i's face is this group's Mii faceIdx[i], noPlayer for none
    u32 faceIdx[maxPlayers];
    u32 ranks[maxPlayers]; //from 1; the same for equal sums
    u32 teamCount;
    u32 teamOrder[TEAM_COUNT];
    s32 teamSums[TEAM_COUNT];
    s32 teamBlocks[TEAM_COUNT][maxColumns];
};

EventTablePage::EventTablePage() : isClosing(false), isRoomPage(isNextInRoom), rowControls(maxPlayers), teamControls(maxTeams), isQRShown(false),
    hasQR(false), framesToRefresh(0), shownPictureState(0xFF), roomMiis(nullptr), qrTexture(nullptr), qrWork(nullptr), qrSide(0), qrChanges(0),
    canEdit(isNextInRoom && IsRoomHost()), isCellUp(false), isComingBack(false), cursorPlayer(0), cursorColumn(0), topRow(0), shownChanges(0),
    cell(nullptr) {
    hasBackButton = true;
    externControlCount = 0;
    if(this->isRoomPage) GetRoomControls(this->rowControls, this->teamControls);
    //the header, the rows, the teams' header and rows; Menu::OnInit adds its own after
    internControlCount = 1 + this->rowControls + (this->teamControls > 0 ? 1 + this->teamControls : 0);
    if(this->canEdit) { //the last one: it lies over the rows
        this->cell = new PushButton;
        ++internControlCount;
    }
    extraControlNumber = 0;
    controlSources = 2; //the title and the bottom bar
    titleBmg = BMG_EVENT_TABLE_TITLE;
    nextPageId = PAGE_NONE; //a layer that ends without a next page is taken off, and the VR page below goes on
    prevPageId = PAGE_NONE;
    nextSection = SECTION_NONE;
    movieStartFrame = -1;
    isLocked = false;
    activePlayerBitfield = 1;
    statusText[0] = 0;
    for(u32 i = 0; i < maxPlayers; ++i) {
        roomMiiPlayers[i] = noPlayer;
        rowPlayers[i] = noPlayer;
    }

    onButtonClickHandler.subject = this;
    onButtonClickHandler.ptmf = &EventTablePage::OnButtonClick;
    onButtonSelectHandler.subject = this;
    onButtonSelectHandler.ptmf = &EventTablePage::OnButtonSelect;
    onButtonDeselectHandler.subject = this;
    onButtonDeselectHandler.ptmf = &EventTablePage::OnButtonDeselect;
    onBackPressHandler.subject = this;
    onBackPressHandler.ptmf = &EventTablePage::OnBackPress;
    onBackButtonClickHandler.subject = this;
    onBackButtonClickHandler.ptmf = &EventTablePage::OnBackButtonClick;
    onDirectionPressHandler.subject = this;
    onDirectionPressHandler.ptmf = &EventTablePage::OnDirectionPress;
    onNamePickHandler.subject = this;
    onNamePickHandler.ptmf = &EventTablePage::OnNamePick;
    onPointsPickHandler.subject = this;
    onPointsPickHandler.ptmf = &EventTablePage::OnPointsPick;

    this->controlsManipulatorManager.Init(1, false);
    this->SetManipulatorManager(this->controlsManipulatorManager);
    this->controlsManipulatorManager.SetGlobalHandler(BACK_PRESS, this->onBackPressHandler, false, false);
    for(int action = UP_PRESS; this->canEdit && action <= RIGHT_PRESS; ++action) { //with a handler for them, the game doesn't move the cursor itself
        this->controlsManipulatorManager.SetGlobalHandler(static_cast<Action>(action), this->onDirectionPressHandler, false, false);
    }
}

//the room's page's own memory (its section's heap): its faces and the QR code's
EventTablePage::~EventTablePage() {
    delete this->roomMiis;
    delete this->cell;
    if(this->qrTexture != nullptr) EGG::Heap::free(this->qrTexture, nullptr);
    if(this->qrWork != nullptr) EGG::Heap::free(this->qrWork, nullptr);
}

//The room's table's rows: its players, as many as the page shows; with Extended Teams, its teams in play, as many as it shows
void EventTablePage::GetRoomControls(u8& rows, u8& teams) {
    rows = 1;
    teams = 0;
    if(!RoomTable::HasTable()) return;
    const RoomTable::Table& table = RoomTable::Get();
    rows = table.playerCount < maxPlayers ? table.playerCount : maxPlayers;
    if(rows == 0) rows = 1;
    if(!table.hasTeams || isRoomTeamSectionDropped) return;
    bool isInPlay[TEAM_COUNT];
    for(u32 t = 0; t < TEAM_COUNT; ++t) isInPlay[t] = false;
    u32 count = 0;
    for(u32 i = 0; i < table.playerCount; ++i) {
        const u32 t = table.players[i].team;
        if(t >= TEAM_COUNT || isInPlay[t]) continue;
        isInPlay[t] = true;
        ++count;
    }
    teams = count < maxTeams ? count : maxTeams;
}

//At most what the room's page takes from its section's heap. In the room all of a layout comes from that heap (in the vote and offline
//its panes come from the scene's other one), so these are the room's figures, measured 2026-12-15 with LoadRow's text sizes: the first
//row 34,860 bytes (it keeps the usual text size), every other line 12,488, the menu's own title, bottom bar and Back 47,500 together;
//then the QR code's texture and its encoder's memory (both kept at their biggest since 2026-12-23: the table can change), the faces' group,
//the page itself, and for the host the cursor's button. (Before the text sizes every line took 34,860 there, and the 25,600 this counted
//with was the offline figure: with 16 lines or more, 12 players in teams, the page would not have fit the 630 KB the room had)
u32 EventTablePage::GetRoomPageSize() {
    u8 rows;
    u8 teams;
    GetRoomControls(rows, teams);
    const u32 lines = 1 + rows + (teams > 0 ? 1 + teams : 0);
    return 36000 + (lines - 1) * 13000 + 60000 + qrTextureSide * qrTextureSide + RoomTable::QRWorkSize + 4096 + sizeof(EventTablePage)
        + (IsRoomHost() ? cellMemory + sizeof(PushButton) : 0);
}

void EventTablePage::OnInit() {
    Menu::OnInit();
    this->backButton.SetOnClickHandler(this->onBackButtonClickHandler, 0);
    //the header's plate_top as it is: the room's QR view puts the code there for a while
    nw4r::lyt::Pane* plate = this->header.layout.GetPaneByName("plate_top");
    nw4r::lyt::Material* material = plate != nullptr ? plate->GetMaterial() : static_cast<nw4r::lyt::Material*>(nullptr);
    if(material != nullptr && material->GXMemNum.texMap > 0) {
        this->headerTexMap = material->GetTexMapAry()[0];
        this->headerColors[0] = material->tevColours[0];
        this->headerColors[1] = material->tevColours[1];
    }
    //in a friend room (not its vote), the room's table: its faces and QR code need memory, which the section only gives while it loads
    if(this->isRoomPage) {
        this->roomMiis = new MiiGroup;
        this->roomMiis->Init(this->rowControls, 4, nullptr);
        this->qrTexture = EGG::Heap::alloc<u8>(qrTextureSide * qrTextureSide, 0x20);
        this->qrWork = EGG::Heap::alloc<u8>(RoomTable::QRWorkSize, 0x20);
        this->CheckQR();
    }
}

void EventTablePage::LoadRow(LayoutUIControl& row) {
    //A line's texts are a place, a name and points: 24 characters a text box and not the usual 147, which made a line take 25 KB of the
    //menu's memory, 35 KB in the room (UI::TextBoxChars). The first row keeps the 147: the room's QR view writes its caption and where
    //the picture went there (ShowQRView)
    TextBoxChars chars(this->isRoomPage && &row == &this->rows[0] ? TextBoxChars::usual : lineTextChars);
    this->AddControl(this->controlCount++, row, 0);
    ControlLoader loader(&row);
    loader.Load(UI::controlFolder, "EventTableRow", "EventTableRow", nullptr);
    //centered between the face and the first block, like the other columns (the user's ask, 2026-12-12): the layout has the name at the left, 3
    nw4r::lyt::TextBox* name = static_cast<nw4r::lyt::TextBox*>(row.layout.GetPaneByName("name"));
    if(name != nullptr) name->alignment = 4;
}

UIControl* EventTablePage::CreateControl(u32 id) {
    LayoutUIControl* line = nullptr;
    const u32 rows = this->rowControls;
    if(id == 0) line = &this->header;
    else if(id <= rows) line = &this->rows[id - 1];
    else if(this->teamControls > 0 && id == rows + 1) line = &this->teamHeader;
    else if(this->teamControls > 0 && id <= rows + 1 + this->teamControls) line = &this->teamRows[id - rows - 2];
    else if(this->cell != nullptr) {
        TextBoxChars chars(lineTextChars);
        this->AddControl(this->controlCount++, *this->cell, 0);
        this->cell->Load(UI::buttonFolder, "NumberPadKeyboard", "Key1", this->activePlayerBitfield, 0, false);
        this->cell->SetPaneVisibility("shadow", false); //it would darken the row below
        this->cell->buttonId = 1;
        this->SetButtonHandlers(*this->cell);
        return this->cell;
    }
    if(line == nullptr) return nullptr;
    this->LoadRow(*line);
    return line;
}

UIControl* EventTablePage::CreateExternalControl(u32 id) {
    return nullptr;
}

void EventTablePage::SetButtonHandlers(PushButton& button) {
    button.SetOnClickHandler(this->onButtonClickHandler, 0);
    button.SetOnSelectHandler(this->onButtonSelectHandler);
    button.SetOnDeselectHandler(this->onButtonDeselectHandler);
}

int EventTablePage::GetActivePlayerBitfield() const {
    return this->activePlayerBitfield;
}

int EventTablePage::GetPlayerBitfield() const {
    return this->playerBitfield;
}

ManipulatorManager& EventTablePage::GetManipulatorManager() {
    return this->controlsManipulatorManager;
}

static ExpVR* GetVRPage() {
    return SectionMgr::sInstance->curSection->Get<ExpVR>();
}

//"After race 6 of 12" (or "After race 6" with no set number of races, a KO room's; "Before race 1 ..." at the start)
static void GetProgress(s32& played, s32& length, bool& hasEnd) {
    played = GetRaceNumber();
    if(played < 0) played = 0;
    const u8 racesPerGP = System::sInstance->netMgr.racesPerGP; //the races' count less 1 (ROOM packet), 0xFE in a KO room
    hasEnd = racesPerGP < 0xFE;
    length = racesPerGP + 1;
    if(hasEnd && played > length) played = length;
}

void EventTablePage::OnActivate() {
    this->isClosing = false;
    this->nextPageId = PAGE_NONE;
    this->prevPageId = PAGE_NONE;
    this->header.isHidden = false;
    if(this->isRoomPage) {
        //the room's table: a GP that just ended is seen now, its picture is made
        RoomTable::ClearPending();
        this->isQRShown = false;
        if(!this->isComingBack) {
            this->isCellUp = false;
            this->topRow = 0;
        }
        this->isComingBack = false;
        this->RestoreHeader();
        this->CheckQR();
        this->FillRoom();
        RoomTable::StartPicture(false);
        this->shownPictureState = 0xFF;
        this->framesToRefresh = refreshFrames;
        MenuInteractable::OnActivate();
        this->SetRoomBottomText();
        //coming back from the keyboard, Menu keeps the button the cursor was on
        if(this->isCellUp) this->cell->SelectInitial(0);
        else if(this->canEdit) this->backButton.SelectInitial(0);
        return;
    }
    ExpVR* vr = GetVRPage();
    if(vr != nullptr) vr->SetEventTableUp(true);
    this->Fill();
    this->framesToRefresh = refreshFrames;
    MenuInteractable::OnActivate();
    s32 played; s32 length; bool hasEnd;
    GetProgress(played, length, hasEnd);
    Text::Info info;
    info.intToPass[0] = played;
    info.intToPass[1] = length;
    u32 bmgId;
    if(played == 0) bmgId = hasEnd ? BMG_EVENT_TABLE_NO_RACE : BMG_EVENT_TABLE_NO_RACE_ENDLESS;
    else bmgId = hasEnd ? BMG_EVENT_TABLE_AFTER_RACE : BMG_EVENT_TABLE_AFTER_RACE_ENDLESS;
    this->bottomText->SetMessage(bmgId, &info);
}

void EventTablePage::OnDeactivate() {
    if(!this->isRoomPage) {
        ExpVR* vr = GetVRPage();
        if(vr != nullptr) vr->SetEventTableUp(false);
    }
    MenuInteractable::OnDeactivate();
}

void EventTablePage::BeforeControlUpdate() {
    if(this->currentState != STATE_ACTIVE || this->isClosing) return;
    if(this->isRoomPage) {
        if(IsRoomClosing() || IsTogglePressed()) {
            this->Close(1, 0.0f);
            return;
        }
        if(this->shownChanges != RoomTable::Get().changeCount) this->OnTableChanged(); //the host's, on another console
        if(this->hasQR && IsQRPressed()) this->SetQRShown(!this->isQRShown);
        if(this->framesToRefresh > 0 && --this->framesToRefresh == 0) {
            if(!this->isQRShown) this->FillRoom(); //the faces, once they're made
            RoomTable::StartPicture(false); //if the last picture was still being written, or the table changed
            this->framesToRefresh = refreshFrames;
        }
        if(this->isQRShown) this->UpdateQRStatus();
        else if(this->canEdit) this->HandleCursor();
        return;
    }
    if(GetVoteTimeLeft() <= closeBeforeVoteEnd || IsTogglePressed()) {
        this->Close(1, 0.0f);
        return;
    }
    if(this->framesToRefresh > 0 && --this->framesToRefresh == 0) { //totals arriving late in the vote's packets
        this->Fill();
        this->framesToRefresh = refreshFrames;
    }
}

void EventTablePage::OnBackPress(u32 hudSlotId) {
    if(this->isQRShown) {
        this->SetQRShown(false);
        return;
    }
    this->Close(1, 0.0f);
}

void EventTablePage::OnBackButtonClick(PushButton& button, u32 hudSlotId) {
    if(this->isQRShown) {
        this->SetQRShown(false);
        return;
    }
    this->Close(1, button.GetAnimationFrameSize());
}

void EventTablePage::Close(u32 animDirection, float delay) {
    if(this->isClosing) return;
    this->isClosing = true;
    this->nextPageId = PAGE_NONE;
    if(this->isRoomPage) RoomTable::StartPicture(true); //the last changes too, before the room goes on
    this->EndStateAnimated(animDirection, delay);
}

//A picture's color, top to bottom (its vertex colors: top left, top right, bottom left, bottom right)
static void SetPlateColor(LayoutUIControl& row, const char* pane, u32 top, u32 bottom) {
    nw4r::lyt::Picture* plate = static_cast<nw4r::lyt::Picture*>(row.layout.GetPaneByName(pane));
    if(plate == nullptr) return;
    plate->vertexColours[0] = top;
    plate->vertexColours[1] = top;
    plate->vertexColours[2] = bottom;
    plate->vertexColours[3] = bottom;
}

static u32 Rgba(u8 r, u8 g, u8 b, u8 a) {
    return (static_cast<u32>(r) << 24) | (static_cast<u32>(g) << 16) | (static_cast<u32>(b) << 8) | a;
}

//A line's glass (plate_top over plate_bot), its color going from the top to the middle and back down to the bottom's
static void SetGlass(LayoutUIControl& row, u32 top, u32 middle, u32 bottom) {
    SetPlateColor(row, "plate_top", top, middle);
    SetPlateColor(row, "plate_bot", middle, bottom);
}

//The checker of this console's row (et_local): its dark color (C0) and its light one (C1)
static void SetCheckerColors(LayoutUIControl& row, const u8* dark, const u8* light) {
    nw4r::lyt::Pane* pane = row.layout.GetPaneByName("local");
    if(pane == nullptr) return;
    nw4r::lyt::Material* material = pane->GetMaterial();
    if(material == nullptr) return;
    const u8* colors[2] ={ dark, light };
    for(int i = 0; i < 2; ++i) {
        material->tevColours[i].r = colors[i][0];
        material->tevColours[i].g = colors[i][1];
        material->tevColours[i].b = colors[i][2];
        material->tevColours[i].a = 255;
    }
}

static void SetTextColor(LayoutUIControl& row, const char* pane, u32 color) {
    nw4r::lyt::TextBox* text = static_cast<nw4r::lyt::TextBox*>(row.layout.GetPaneByName(pane));
    if(text == nullptr) return;
    text->color1[0] = color;
    text->color1[1] = color;
}

static void PlacePane(LayoutUIControl& row, const char* pane, float x, float y, float width, float height) {
    nw4r::lyt::Pane* p = row.layout.GetPaneByName(pane);
    if(p == nullptr) return;
    p->trans.x = x;
    p->trans.y = y;
    p->size.x = width;
    p->size.z = height; //VEC2's second member is z here
}

//A text box centered on the line at x, its font and height scaled; set before its message, which is laid out for them
static void PlaceText(LayoutUIControl& row, const char* pane, float x, float width, const TextSize& size, float scale) {
    PlacePane(row, pane, x, 0.0f, width, size.boxHeight * scale);
    nw4r::lyt::TextBox* text = static_cast<nw4r::lyt::TextBox*>(row.layout.GetPaneByName(pane));
    if(text == nullptr) return;
    text->fontSizeX = size.x * scale;
    text->fontSizeY = size.y * scale;
}

static void ScalePane(LayoutUIControl& row, const char* pane, float scale) {
    nw4r::lyt::Pane* p = row.layout.GetPaneByName(pane);
    if(p == nullptr) return;
    p->scale.x = scale;
    p->scale.z = scale;
}

//A line's plates, centered on the line, height tall: the glass (two halves, as its color goes down and up again), this console's
//orange plate and its black border, the white line along the top and the shadow below
static void PlacePlates(LayoutUIControl& line, float width, float height) {
    PlacePane(line, "plate_top", 0.0f, height / 4.0f, width, height / 2.0f);
    PlacePane(line, "plate_bot", 0.0f, -height / 4.0f, width, height / 2.0f);
    PlacePane(line, "local", 0.0f, 0.0f, width, height);
    PlacePane(line, "border", 0.0f, 0.0f, width + borderSize * 2.0f, height + borderSize * 2.0f);
    PlacePane(line, "hilite", 0.0f, height / 2.0f - 0.5f, width, 1.0f);
    PlacePane(line, "shade", 0.0f, -height / 2.0f - rowGap / 2.0f, width, rowGap);
}

//Mii idx's face in SetMiiPane's texture 2 is made: that texture's MiiTexObj::hasMiiObj, after its GX::TexObj (what
//MiiGroup::HasMiiTexObjs looks at in each texture); SetMiiPane leaves a pane without one as it is
static bool HasFace(const MiiGroup& group, u32 idx) {
    if(idx >= group.miiCount) return false;
    const u8* faces = reinterpret_cast<const u8*>(group.texObj[2]);
    return faces != nullptr && faces[idx * sizeof(MiiTexObj) + sizeof(GX::TexObj)] != 0;
}

static const char* const rowPanes[] ={ "plate_top", "plate_bot", "local", "border", "hilite", "shade", "icon_null", "rank", "name", "b0",
    "b1", "b2", "b3", "total" };

//Only one of the row's panes shows (nullptr: all of them)
static void ShowOnlyPane(LayoutUIControl& line, const char* shown) {
    for(u32 i = 0; i < sizeof(rowPanes) / sizeof(rowPanes[0]); ++i) line.SetPaneVisibility(rowPanes[i], shown == nullptr || strcmp(rowPanes[i], shown) == 0);
}

static void PlaceRow(LayoutUIControl& row, float y) {
    PositionAndScale& place = row.positionAndscale[0];
    place.position.x = 0.0f;
    place.position.y = y;
    row.CalcPositions();
}

static void SetNumber(LayoutUIControl& row, const char* pane, s32 value) {
    if(value < 0) {
        row.SetTextBoxMessage(pane, BMG_EVENT_TABLE_UNKNOWN);
        return;
    }
    Text::Info info;
    info.intToPass[0] = value;
    row.SetTextBoxMessage(pane, BMG_NUMBER_RACE, &info);
}

//The teams in play (a member in the view), best first; ties keep the teams' order. A row for each of the best maxTeams (15 teams since
//2026-12-14, up to 12 in a room, but rarely more than 6)
static void OrderTeams(EventTablePage::View& view, const bool* isTeamShown) {
    view.teamCount = 0;
    for(u32 t = 0; t < TEAM_COUNT; ++t) {
        if(!isTeamShown[t]) continue;
        u32 k = view.teamCount++;
        while(k > 0 && view.teamSums[view.teamOrder[k - 1]] < view.teamSums[t]) {
            view.teamOrder[k] = view.teamOrder[k - 1];
            --k;
        }
        view.teamOrder[k] = t;
    }
    if(view.teamCount > EventTablePage::maxTeams) view.teamCount = EventTablePage::maxTeams;
}

void EventTablePage::Fill() {
    const Pages::SELECTStageMgr* stage = SectionMgr::sInstance->curSection->Get<Pages::SELECTStageMgr>();
    View view;
    view.isGPs = false;
    view.playerCount = 0;
    view.faces = stage != nullptr ? &stage->miiGroup : static_cast<const MiiGroup*>(nullptr);
    if(stage != nullptr && RKNet::SELECTHandler::sInstance != nullptr && RKNet::Controller::sInstance != nullptr) {
        view.playerCount = stage->playerCount < maxPlayers ? stage->playerCount : maxPlayers;
    }
    const u32 playerCount = view.playerCount;
    s32 played; s32 length; bool hasEnd;
    GetProgress(played, length, hasEnd);
    if(played > static_cast<s32>(maxRaces)) played = maxRaces;

    //the columns: blocks of 4 races, the one being played so far; with more blocks than columns the first column takes the oldest ones
    s32 blockCount = played == 0 ? 1 : (played + 3) / 4;
    const s32 columnCount = blockCount < static_cast<s32>(maxColumns) ? blockCount : maxColumns;
    view.columnCount = columnCount;
    const s32 firstColumnBlocks = blockCount - columnCount + 1;
    for(s32 c = 0; c < columnCount; ++c) {
        view.columnFirstRace[c] = c == 0 ? 0 : (firstColumnBlocks + c - 1) * 4;
        view.columnLastRace[c] = (firstColumnBlocks + c) * 4 - 1;
        if(hasEnd && view.columnLastRace[c] > length - 1) view.columnLastRace[c] = length - 1;
    }

    //the races this console has points for: from its first one of this GP, if it set up every race since (OnRaceSetUp)
    const bool hasHistory = firstSeenRace >= 0 && lastSetUpRace == played - 1;
    const s32 seenFrom = hasHistory ? firstSeenRace : played;

    //every player's total after each race: total[k] after k races, -1 if unknown
    s32 totals[maxPlayers][maxRaces + 1];
    const RKNet::Controller* controller = RKNet::Controller::sInstance;
    for(u32 i = 0; i < playerCount; ++i) {
        const PlayerInfo& info = stage->infos[i];
        view.miis[i] = const_cast<MiiGroup&>(stage->miiGroup).GetMii(i);
        view.names[i] = nullptr;
        view.isLocal[i] = info.aid == controller->subs[controller->currentSub].localAid;
        view.sums[i] = GetSumPoints(info.aid, info.hudSlotid);
        RFL::CreateID noMii;
        u8* noMiiBytes = reinterpret_cast<u8*>(&noMii);
        for(u32 b = 0; b < sizeof(RFL::CreateID); ++b) noMiiBytes[b] = 0;
        const PointsRecord* rec = FindRecord(info.aid, info.hudSlotid, view.miis[i] != nullptr ? view.miis[i]->info.createID : noMii, false);
        s32* total = totals[i];
        total[0] = 0; //everyone starts a GP at 0
        for(s32 race = 0; race < played; ++race) {
            s32 after = -1;
            if(race >= seenFrom) {
                if(rec != nullptr && rec->before[race] != unknownPoints && total[race] < 0) total[race] = rec->before[race];
                if(rec != nullptr && rec->after[race] != unknownPoints) after = rec->after[race];
                else after = total[race]; //not in this race's results: they weren't racing
            }
            total[race + 1] = after;
        }
        //a player's packet can come late in the vote, their total 0 until then: a GP total never goes down, this console's is kept
        if(total[played] > view.sums[i]) view.sums[i] = total[played];
        total[played] = view.sums[i];
    }

    //best first; ties keep the vote's order and share their place
    for(u32 i = 0; i < playerCount; ++i) {
        u32 k = i;
        while(k > 0 && view.sums[view.order[k - 1]] < view.sums[i]) {
            view.order[k] = view.order[k - 1];
            --k;
        }
        view.order[k] = i;
    }
    for(u32 r = 0; r < playerCount; ++r) {
        const u32 i = view.order[r];
        view.ranks[i] = r > 0 && view.sums[i] == view.sums[view.order[r - 1]] ? view.ranks[view.order[r - 1]] : r + 1;
        view.faceIdx[i] = view.miis[i] != nullptr ? i : noPlayer;
    }

    //each player's points in each column: -1 when unknown, 0 for a column not started yet (no race played)
    for(u32 i = 0; i < playerCount; ++i) {
        const s32* total = totals[i];
        for(s32 c = 0; c < columnCount; ++c) {
            s32 points = 0;
            s32 last = view.columnLastRace[c];
            if(last > played - 1) last = played - 1;
            if(last >= view.columnFirstRace[c]) {
                const s32 end = total[last + 1];
                const s32 start = total[view.columnFirstRace[c]];
                points = end < 0 || start < 0 || end < start ? -1 : end - start;
            }
            view.blockPoints[i][c] = points;
        }
    }

    //Extended Teams: each player's team (TEAM_COUNT: none), and each team's sums, as the member list has them (VotingVRPage_SetControlState)
    bool isTeamShown[TEAM_COUNT];
    for(u32 t = 0; t < TEAM_COUNT; ++t) {
        view.teamSums[t] = 0;
        isTeamShown[t] = false;
        for(s32 c = 0; c < columnCount; ++c) view.teamBlocks[t][c] = 0;
    }
    const bool hasTeams = ExtendedTeamManager::IsActivated() && ExtendedTeamManager::sInstance != nullptr;
    for(u32 i = 0; i < playerCount; ++i) {
        view.teams[i] = TEAM_COUNT;
        if(hasTeams) view.teams[i] = ExtendedTeamManager::sInstance->GetPlayerTeamByAID(stage->infos[i].aid, stage->infos[i].hudSlotid);
        const u32 t = view.teams[i];
        if(t >= TEAM_COUNT) continue;
        isTeamShown[t] = true;
        view.teamSums[t] += view.sums[i];
        for(s32 c = 0; c < columnCount; ++c) {
            if(view.teamBlocks[t][c] < 0) continue;
            view.teamBlocks[t][c] = view.blockPoints[i][c] < 0 ? -1 : view.teamBlocks[t][c] + view.blockPoints[i][c]; //a member's unknown block: the team's too
        }
    }
    OrderTeams(view, isTeamShown);
    this->Show(view);
}

//The room's table: a column per GP, and of its players (those who left too), best first, the rows' from topRow on
void EventTablePage::FillRoom() {
    const RoomTable::Table& table = RoomTable::Get();
    View view;
    view.isGPs = true;
    view.columnCount = table.gpCount > 0 ? table.gpCount : 1;
    view.faces = this->roomMiis;
    u8 order[RoomTable::maxPlayers];
    const u32 count = RoomTable::SortPlayers(order);
    const u32 rows = this->rowControls;
    view.playerCount = count < rows ? count : rows;
    this->shownChanges = table.changeCount;
    if(this->isCellUp) { //the cursor stays with its player, whose place may be another one now
        u32 place = 0;
        while(place < count && order[place] != this->cursorPlayer) ++place;
        if(place < this->topRow) this->topRow = place;
        else if(place >= this->topRow + rows) this->topRow = place + 1 - rows;
    }
    if(this->topRow + view.playerCount > count) this->topRow = count - view.playerCount;
    for(u32 r = 0; r < rows; ++r) this->rowPlayers[r] = r < view.playerCount ? order[this->topRow + r] : noPlayer;
    this->LoadRoomMiis();
    bool isTeamShown[TEAM_COUNT];
    for(u32 t = 0; t < TEAM_COUNT; ++t) {
        view.teamSums[t] = 0;
        isTeamShown[t] = false;
        for(u32 c = 0; c < maxColumns; ++c) view.teamBlocks[t][c] = 0;
    }
    u32 rank = 0;
    s32 lastTotal = -1;
    for(u32 place = 0; place < count; ++place) {
        const RoomTable::Player& player = table.players[order[place]];
        const s32 total = RoomTable::GetPlayerTotal(player);
        if(total != lastTotal) rank = place + 1;
        lastTotal = total;
        const u32 team = table.hasTeams ? player.team : TEAM_COUNT;
        if(team < TEAM_COUNT) { //the teams count every player, those not shown too
            isTeamShown[team] = true;
            view.teamSums[team] += total;
            for(s32 c = 0; c < view.columnCount; ++c) if(player.points[c] > 0) view.teamBlocks[team][c] += player.points[c];
        }
        if(place < this->topRow || place >= this->topRow + view.playerCount) continue;
        const u32 r = place - this->topRow;
        view.order[r] = r; //the rows are in the table's order already
        view.ranks[r] = rank;
        view.faceIdx[r] = noPlayer;
        for(u32 f = 0; f < rows; ++f) if(this->roomMiiPlayers[f] == order[place]) view.faceIdx[r] = f;
        view.sums[r] = total;
        for(s32 c = 0; c < view.columnCount; ++c) view.blockPoints[r][c] = player.points[c] < 0 ? -1 : player.points[c];
        view.isLocal[r] = player.isLocal;
        view.teams[r] = team;
        view.miis[r] = nullptr;
        view.names[r] = player.name;
    }
    OrderTeams(view, isTeamShown);
    this->Show(view);
    this->ShowCell();
}

//The room's faces: those who are still shown keep theirs, whatever their row now; the others' places are free for new ones
void EventTablePage::LoadRoomMiis() {
    if(this->roomMiis == nullptr) return;
    const RoomTable::Table& table = RoomTable::Get();
    const u32 rows = this->rowControls;
    for(u32 f = 0; f < rows; ++f) {
        if(this->roomMiiPlayers[f] == noPlayer) continue;
        bool isShown = false;
        for(u32 r = 0; r < rows; ++r) if(this->rowPlayers[r] == this->roomMiiPlayers[f]) isShown = true;
        if(isShown) continue;
        this->roomMiis->DeleteMii(f);
        this->roomMiiPlayers[f] = noPlayer;
    }
    for(u32 r = 0; r < rows; ++r) {
        const u8 player = this->rowPlayers[r];
        if(player == noPlayer || !table.players[player].hasMii) continue;
        u32 place = rows;
        for(u32 f = 0; f < rows; ++f) {
            if(this->roomMiiPlayers[f] == player) {
                place = rows;
                break;
            }
            if(this->roomMiiPlayers[f] == noPlayer && place == rows) place = f;
        }
        if(place == rows) continue; //they have one
        this->roomMiis->LoadMii(place, const_cast<RFL::StoreData*>(&table.players[player].mii));
        this->roomMiiPlayers[place] = player;
    }
}

void EventTablePage::Show(const View& view) {
    const u32 rowControls = this->rowControls;
    const u32 teamControls = this->teamControls;
    const u32 playerCount = view.playerCount < rowControls ? view.playerCount : rowControls;
    const s32 columnCount = view.columnCount;
    const u32 teamCount = view.teamCount < teamControls ? view.teamCount : teamControls;

    //the rows' height: the race results' if they all fit, less with many players (and teams)
    const u32 shown = playerCount > 0 ? playerCount : 1;
    const float teamSection = teamCount > 0 ? teamGap + headerHeight + headerGap : 0.0f;
    float pitch = (tableTop - headerHeight - headerGap - tableBottom - teamSection) / (shown + teamCount);
    if(pitch > raceRowHeight + rowGap) pitch = raceRowHeight + rowGap;
    const float rowHeight = pitch - rowGap;
    const float scale = rowHeight / raceRowHeight; //the texts' and the face's

    //the cells, left to right
    const float tableWidth = sidePadding * 2.0f + rankWidth + iconWidth + nameWidth + nameGap + columnCount * blockWidth
        + (columnCount - 1) * blockGap + totalGap + totalWidth;
    float x = -tableWidth / 2.0f + sidePadding;
    const float rankX = x + rankWidth / 2.0f;
    x += rankWidth;
    const float iconX = x + iconWidth / 2.0f;
    x += iconWidth;
    const float nameX = x + nameWidth / 2.0f;
    x += nameWidth + nameGap;
    float blockX[maxColumns];
    for(s32 c = 0; c < static_cast<s32>(maxColumns); ++c) {
        blockX[c] = x + blockWidth / 2.0f;
        if(c < columnCount) x += blockWidth + (c < columnCount - 1 ? blockGap : 0.0f);
    }
    x += totalGap;
    const float totalX = x + totalWidth / 2.0f;
    const float plateWidth = tableWidth - plateMargin * 2.0f;

    //the lines made (the room's page makes only those its table needs): all their panes shown first, as the QR view hid some
    LayoutUIControl* lines[2 + maxPlayers + maxTeams];
    bool isHeaderLine[2 + maxPlayers + maxTeams];
    u32 lineCount = 0;
    lines[lineCount] = &this->header;
    isHeaderLine[lineCount++] = true;
    for(u32 r = 0; r < rowControls; ++r) {
        lines[lineCount] = &this->rows[r];
        isHeaderLine[lineCount++] = false;
    }
    if(teamControls > 0) {
        lines[lineCount] = &this->teamHeader;
        isHeaderLine[lineCount++] = true;
        for(u32 t = 0; t < teamControls; ++t) {
            lines[lineCount] = &this->teamRows[t];
            isHeaderLine[lineCount++] = false;
        }
    }
    for(u32 l = 0; l < lineCount; ++l) {
        LayoutUIControl& line = *lines[l];
        const bool isHeader = isHeaderLine[l];
        ShowOnlyPane(line, nullptr);
        const float height = isHeader ? headerHeight : rowHeight;
        const float textScale = isHeader ? 1.0f : scale;
        PlacePlates(line, plateWidth, height);
        PlacePane(line, "icon_null", iconX, 0.0f, iconWidth, height);
        ScalePane(line, "icon_null", scale);
        PlaceText(line, "rank", rankX, rankWidth, rankText, textScale);
        PlaceText(line, "name", nameX, nameWidth, nameText, textScale);
        for(s32 c = 0; c < static_cast<s32>(maxColumns); ++c) {
            PlaceText(line, blockPanes[c], blockX[c], blockWidth, isHeader ? headerText : blockText, textScale);
            line.SetPaneVisibility(blockPanes[c], c < columnCount);
        }
        PlaceText(line, "total", totalX, totalWidth, isHeader ? headerText : totalText, textScale);
    }

    //the headers: each column's races (or GP), "Total", on a dark plate; the teams' header is the same, over their section
    LayoutUIControl* headers[2] ={ &this->header, &this->teamHeader };
    for(u32 h = 0; h < (teamControls > 0 ? 2u : 1u); ++h) {
        LayoutUIControl& line = *headers[h];
        SetGlass(line, headerPlateColor, headerPlateColor, headerPlateColor);
        line.SetPaneVisibility("local", false);
        line.SetPaneVisibility("border", false);
        line.SetPaneVisibility("icon_null", false);
        line.SetPaneVisibility("rank", false);
        line.SetPaneVisibility("name", false);
        for(s32 c = 0; c < columnCount; ++c) {
            Text::Info info;
            u32 bmgId;
            if(view.isGPs) {
                info.intToPass[0] = c + 1;
                bmgId = BMG_EVENT_TABLE_GP;
            }
            else {
                info.intToPass[0] = view.columnFirstRace[c] + 1;
                info.intToPass[1] = view.columnLastRace[c] + 1;
                bmgId = view.columnFirstRace[c] == view.columnLastRace[c] ? BMG_NUMBER_RACE : BMG_EVENT_TABLE_RACES;
            }
            line.SetTextBoxMessage(blockPanes[c], bmgId, &info);
            SetTextColor(line, blockPanes[c], headerTextColor);
        }
        line.SetTextBoxMessage("total", BMG_EVENT_TABLE_TOTAL);
        SetTextColor(line, "total", headerTextColor);
    }
    PlaceRow(this->header, tableTop - headerHeight / 2.0f);

    //the players: glass plates, this console's orange in a black border (as the race results' own row); with Extended Teams, in the
    //player's team's color
    const float firstRowY = tableTop - headerHeight - headerGap - rowHeight / 2.0f;
    this->grid.firstRowY = firstRowY;
    this->grid.pitch = pitch;
    this->grid.rowHeight = rowHeight;
    this->grid.x[0] = nameX;
    this->grid.width[0] = nameWidth;
    for(u32 c = 0; c < maxColumns; ++c) {
        this->grid.x[1 + c] = blockX[c];
        this->grid.width[1 + c] = blockWidth;
    }
    for(u32 r = 0; r < rowControls; ++r) {
        LayoutUIControl& row = this->rows[r];
        row.isHidden = r >= playerCount;
        if(row.isHidden) continue;
        const u32 i = view.order[r];
        PlaceRow(row, firstRowY - r * pitch);
        if(view.teams[i] < TEAM_COUNT) {
            u8 color[3];
            ExtendedTeamSelect::GetTeamColor(static_cast<ExtendedTeamID>(view.teams[i]), color[0], color[1], color[2]);
            SetGlass(row, Rgba(color[0], color[1], color[2], teamPlayerAlphas[0]), Rgba(color[0], color[1], color[2], teamPlayerAlphas[1]),
                Rgba(color[0], color[1], color[2], teamPlayerAlphas[2]));
            u8 dark[3];
            u8 light[3];
            for(int k = 0; k < 3; ++k) {
                dark[k] = static_cast<u8>(color[k] * 7 / 10);
                light[k] = static_cast<u8>(color[k] + (255 - color[k]) / 4);
            }
            SetCheckerColors(row, dark, light);
        }
        else {
            SetGlass(row, plateColors[0], plateColors[1], plateColors[2]);
            SetCheckerColors(row, localDark, localLight);
        }
        row.SetPaneVisibility("plate_top", !view.isLocal[i]);
        row.SetPaneVisibility("plate_bot", !view.isLocal[i]);
        row.SetPaneVisibility("local", view.isLocal[i]);
        row.SetPaneVisibility("border", view.isLocal[i]);

        //the face (the vote's member list's, or the room's own), once its textures are made: until then the panes have none
        const u32 faceIdx = view.faceIdx[i];
        const bool hasFace = view.faces != nullptr && HasFace(*view.faces, faceIdx);
        row.SetPaneVisibility("icon_null", hasFace);
        if(hasFace) {
            row.SetMiiPane("chara_icon", *view.faces, faceIdx, 2);
            row.SetMiiPane("chara_icon_sha", *view.faces, faceIdx, 2);
        }

        if(view.miis[i] != nullptr) {
            Text::Info nameInfo;
            nameInfo.miis[0] = view.miis[i];
            row.SetTextBoxMessage("name", BMG_MII_NAME, &nameInfo);
        }
        else if(view.names[i] != nullptr && view.names[i][0] != 0) {
            Text::Info nameInfo;
            nameInfo.strings[0] = const_cast<wchar_t*>(view.names[i]);
            row.SetTextBoxMessage("name", BMG_TEXT, &nameInfo);
        }
        else row.SetTextBoxMessage("name", BMG_EVENT_TABLE_UNKNOWN);
        SetTextColor(row, "name", nameColor);

        for(s32 c = 0; c < columnCount; ++c) {
            SetNumber(row, blockPanes[c], view.blockPoints[i][c]);
            SetTextColor(row, blockPanes[c], pointsColor);
        }
        SetNumber(row, "total", view.sums[i]);
        SetTextColor(row, "total", pointsColor);

        if(view.ranks[i] <= maxPlayers) row.SetTextBoxMessage("rank", BMG_EVENT_TABLE_RANK + view.ranks[i] - 1);
        else { //only the room's table, scrolled
            wchar_t text[8];
            RoomTable::GetRankText(text, 8, view.ranks[i]);
            Text::Info rankInfo;
            rankInfo.strings[0] = text;
            row.SetTextBoxMessage("rank", BMG_TEXT, &rankInfo);
        }
        SetTextColor(row, "rank", rankColor);
    }

    //Extended Teams: under the players (after the last one's shadow), the teams' header and a row per team, best first, in the team's
    //color: its place, its name, its members' sums
    if(teamControls > 0) this->teamHeader.isHidden = teamCount == 0;
    const float teamHeaderY = firstRowY - (shown - 1) * pitch - rowHeight / 2.0f - rowGap - teamGap - headerHeight / 2.0f;
    if(teamCount > 0) PlaceRow(this->teamHeader, teamHeaderY);
    const float firstTeamRowY = teamHeaderY - headerHeight / 2.0f - headerGap - rowHeight / 2.0f;
    u32 teamRank = 0;
    for(u32 k = 0; k < teamControls; ++k) {
        LayoutUIControl& row = this->teamRows[k];
        row.isHidden = k >= teamCount;
        if(row.isHidden) continue;
        const u32 t = view.teamOrder[k];
        if(k == 0 || view.teamSums[t] != view.teamSums[view.teamOrder[k - 1]]) teamRank = k + 1;
        PlaceRow(row, firstTeamRowY - k * pitch);
        u8 color[3];
        ExtendedTeamSelect::GetTeamColor(static_cast<ExtendedTeamID>(t), color[0], color[1], color[2]);
        SetGlass(row, Rgba(color[0], color[1], color[2], teamRowAlphas[0]), Rgba(color[0], color[1], color[2], teamRowAlphas[1]),
            Rgba(color[0], color[1], color[2], teamRowAlphas[2]));
        row.SetPaneVisibility("plate_top", true);
        row.SetPaneVisibility("plate_bot", true);
        row.SetPaneVisibility("local", false);
        row.SetPaneVisibility("border", false);
        row.SetPaneVisibility("icon_null", false);

        row.SetTextBoxMessage("name", BMG_EXTENDEDTEAMS_TEAM_NAME + t); //"Team Red"...
        SetTextColor(row, "name", nameColor);
        for(s32 c = 0; c < columnCount; ++c) {
            SetNumber(row, blockPanes[c], view.teamBlocks[t][c]);
            SetTextColor(row, blockPanes[c], pointsColor);
        }
        SetNumber(row, "total", view.teamSums[t]);
        SetTextColor(row, "total", pointsColor);
        row.SetTextBoxMessage("rank", BMG_EVENT_TABLE_RANK + teamRank - 1);
        SetTextColor(row, "rank", rankColor);
    }
}

//---------------- the host's changes ----------------

//the table changed: its rows, or its code
void EventTablePage::OnTableChanged() {
    this->CheckQR();
    if(this->isQRShown && this->hasQR) {
        this->shownChanges = RoomTable::Get().changeCount;
        this->ShowQRView();
    }
    else if(this->isQRShown) this->SetQRShown(false); //the longer names don't fit
    else {
        this->FillRoom();
        this->SetRoomBottomText();
    }
}

u32 EventTablePage::GetFirstColumn() const {
    return ExpSection::GetSection()->GetPulPage<Keyboard>() != nullptr ? 0 : 1;
}

//Where the pointer is in the table. It is measured on the screen, as the panes' matrices of the last drawn frame are
bool EventTablePage::GetPointedCell(const Vec2& pointer, u32& row, u32& column) {
    const u32 columns = 1 + RoomTable::Get().gpCount;
    for(u32 r = 0; r < this->rowControls && this->rowPlayers[r] != noPlayer; ++r) {
        const nw4r::lyt::Pane* pane = this->rows[r].layout.GetPaneByName("et_null");
        if(pane == nullptr) return false;
        const Mtx& mtx = pane->effectiveMtx;
        if(mtx[0][0] == 0.0f || mtx[1][1] == 0.0f) return false;
        const float y = (pointer.z - mtx[1][3]) / mtx[1][1];
        if(y > this->grid.pitch / 2.0f || y < -this->grid.pitch / 2.0f) continue;
        const float x = (pointer.x - mtx[0][3]) / mtx[0][0];
        for(u32 c = this->GetFirstColumn(); c < columns; ++c) {
            const float reach = (this->grid.width[c] + blockGap) / 2.0f;
            if(x > this->grid.x[c] + reach || x < this->grid.x[c] - reach) continue;
            row = r;
            column = c;
            return true;
        }
        return false;
    }
    return false;
}

void EventTablePage::HandleCursor() {
    const ControlManipulatorHolder& holder = this->controlsManipulatorManager.holders[0];
    const u32 columns = 1 + RoomTable::Get().gpCount;
    const u32 first = this->GetFirstColumn();

    //when the game looks at the pointer: a second after the last direction (ControlButtonInfo::GetFramesOnCurControl)
    if(holder.info.isPointerActive && holder.info.direction == DIRECTION_NONE && holder.info.framesOnCurControl >= 60) {
        u32 row;
        u32 column;
        if(this->GetPointedCell(holder.info.pointerPosition, row, column)) {
            if(!this->isCellUp || this->rowPlayers[row] != this->cursorPlayer || column != this->cursorColumn) {
                this->MoveCell(this->rowPlayers[row], column, true);
            }
        }
        else if(this->isCellUp && holder.curManipulator == &this->backButton.manipulator) {
            this->isCellUp = false;
            this->ShowCell();
        }
        return;
    }

    const u32* const held = holder.info.pressTimes;
    if(!this->isCellUp) { //on Back
        u32 shown = 0;
        while(shown < this->rowControls && this->rowPlayers[shown] != noPlayer) ++shown;
        if(shown == 0) return;
        const u32 column = this->cursorColumn < first || this->cursorColumn >= columns ? first : this->cursorColumn;
        if(held[UP_PRESS] == 0) this->MoveCell(this->rowPlayers[shown - 1], column, false);
        else if(held[DOWN_PRESS] == 0) {
            u8 order[RoomTable::maxPlayers];
            RoomTable::SortPlayers(order);
            this->MoveCell(order[0], column, false);
        }
        return;
    }
    s32 x = 0;
    s32 y = 0;
    if(Keyboard::IsRepeated(held[UP_PRESS], 8, 4)) y = -1;
    else if(Keyboard::IsRepeated(held[DOWN_PRESS], 8, 4)) y = 1;
    else if(Keyboard::IsRepeated(held[LEFT_PRESS], 8, 4)) x = -1;
    else if(Keyboard::IsRepeated(held[RIGHT_PRESS], 8, 4)) x = 1;
    else return;
    if(x != 0) {
        const s32 count = columns - first;
        this->MoveCell(this->cursorPlayer, first + (this->cursorColumn - first + count + x) % count, false);
        return;
    }
    u8 order[RoomTable::maxPlayers];
    const s32 count = RoomTable::SortPlayers(order);
    s32 place = 0;
    while(place < count && order[place] != this->cursorPlayer) ++place;
    place += y;
    if(place >= 0 && place < count) this->MoveCell(order[place], this->cursorColumn, false);
    else if(held[y < 0 ? UP_PRESS : DOWN_PRESS] == 0) this->LeaveCells(); //a held direction stops at the end
}

void EventTablePage::MoveCell(u32 player, u32 column, bool isByPointer) {
    this->isCellUp = true;
    this->cursorPlayer = player;
    this->cursorColumn = column;
    bool isShown = false;
    for(u32 r = 0; r < this->rowControls; ++r) if(this->rowPlayers[r] == player) isShown = true;
    if(isShown) this->ShowCell();
    else this->FillRoom(); //scrolls to them
    if(this->controlsManipulatorManager.holders[0].curManipulator == &this->cell->manipulator) this->PlaySound(SOUND_ID_BUTTON_SELECT, -1);
    else if(!isByPointer) this->cell->Select(0); //plays its sound. The pointer's button is the game's to choose, the next frame
}

void EventTablePage::LeaveCells() {
    this->backButton.Select(0);
    this->isCellUp = false;
    this->ShowCell();
}

//The button over the cursor's cell, with its text, which hides in the row; or away. The pointer finds hidden buttons too, so it isn't any
//player's then
void EventTablePage::ShowCell() {
    if(this->cell == nullptr) return;
    PushButton& cell = *this->cell;
    const RoomTable::Table& table = RoomTable::Get();
    u32 row = this->rowControls;
    for(u32 r = 0; r < this->rowControls && this->rowPlayers[r] != noPlayer; ++r) {
        if(this->isCellUp && this->rowPlayers[r] == this->cursorPlayer) row = r;
        for(u32 c = 0; c <= table.gpCount; ++c) {
            this->rows[r].SetPaneVisibility(c == 0 ? "name" : blockPanes[c - 1], row != r || c != this->cursorColumn);
        }
    }
    const bool isUp = row < this->rowControls;
    cell.isHidden = !isUp;
    cell.manipulator.inaccessible = !isUp;
    cell.SetPlayerBitfield(isUp ? this->activePlayerBitfield : 0);
    if(!isUp) return;

    const u32 c = this->cursorColumn;
    const TextSize& size = c == 0 ? nameText : blockText;
    const float scale = this->grid.rowHeight / raceRowHeight;
    Keyboard::ShapeKey(cell, this->grid.width[c] + cellMargin * scale, this->grid.rowHeight + cellMargin * scale, this->grid.width[c] + blockGap,
        this->grid.pitch, size.x * scale, size.y * scale);
    Keyboard::PlaceKey(cell, this->grid.x[c], this->grid.firstRowY - row * this->grid.pitch);
    const RoomTable::Player& player = table.players[this->cursorPlayer];
    Text::Info info;
    if(c == 0) {
        info.strings[0] = const_cast<wchar_t*>(player.name);
        cell.SetMessage(player.name[0] != 0 ? BMG_TEXT : BMG_EVENT_TABLE_UNKNOWN, &info);
    }
    else {
        const s16 points = player.points[c - 1];
        info.intToPass[0] = points;
        cell.SetMessage(points >= 0 ? BMG_NUMBER_RACE : BMG_EVENT_TABLE_UNKNOWN, &info);
    }
}

void EventTablePage::OnButtonClick(PushButton& button, u32 hudSlotId) {
    if(this->isClosing || !this->isCellUp || this->isQRShown) return;
    const RoomTable::Player& player = RoomTable::Get().players[this->cursorPlayer];
    if(this->cursorColumn == 0) {
        Keyboard* keyboard = ExpSection::GetSection()->GetPulPage<Keyboard>();
        if(keyboard == nullptr) return;
        keyboard->Prepare(BMG_EVENT_TABLE_NAME, player.name, RoomTable::maxNameLength, id, this->onNamePickHandler);
        this->nextPageId = static_cast<PageId>(Keyboard::id);
    }
    else {
        NumberPad* pad = ExpSection::GetSection()->GetPulPage<NumberPad>();
        if(pad == nullptr) return;
        const s16 points = player.points[this->cursorColumn - 1];
        pad->Prepare(BMG_EVENT_TABLE_POINTS, points > 0 ? points : 0, RoomTable::maxPoints, id, this->onPointsPickHandler);
        pad->SetTableBottom(BMG_EVENT_TABLE_POINTS_BOTTOM, player.name, this->cursorColumn);
        this->nextPageId = static_cast<PageId>(NumberPad::id);
    }
    this->isComingBack = true;
    this->isClosing = true;
    this->EndStateAnimated(0, button.GetAnimationFrameSize());
}

void EventTablePage::OnNamePick(const wchar_t* name) {
    RoomTable::SetName(this->cursorPlayer, name);
}

void EventTablePage::OnPointsPick(u32 points) {
    RoomTable::SetPoints(this->cursorPlayer, this->cursorColumn - 1, points);
}

//---------------- the room mode's QR code ----------------

void EventTablePage::CheckQR() {
    char link[RoomTable::linkSize];
    const u32 side = RoomTable::QRSideFor(RoomTable::MakeLink(link, sizeof(link)));
    this->hasQR = side != 0 && side + 8 <= qrTextureSide && this->qrTexture != nullptr && this->qrWork != nullptr;
}

//The code of the table's link (RoomTable::MakeLink) as an IA4 texture, one texel a module with a light border of 4 or more: made when it is
//shown, and again after a change of the table
void EventTablePage::MakeQR() {
    const u32 changes = RoomTable::Get().changeCount;
    if(this->qrSide != 0 && this->qrChanges == changes) return;
    char link[RoomTable::linkSize];
    const u32 length = RoomTable::MakeLink(link, sizeof(link));
    const u32 side = length == 0 ? 0 : RoomTable::MakeQR(link, length, this->qrWork);
    if(side == 0) return; //CheckQR said there is one
    const u32 textureSide = (side + 8 + 7) & ~7;
    const u32 offset = (textureSide - side) / 2;
    for(u32 y = 0; y < textureSide; ++y) {
        for(u32 x = 0; x < textureSide; ++x) {
            const bool isInCode = x >= offset && y >= offset && x - offset < side && y - offset < side;
            const bool isDark = isInCode && RoomTable::QRModule(this->qrWork, side, x - offset, y - offset);
            //IA4: 8x4 texel tiles of 32 bytes, alpha in the high nibble
            this->qrTexture[((y >> 2) * (textureSide >> 3) + (x >> 3)) * 32 + (y & 3) * 8 + (x & 7)] = isDark ? 0xF0 : 0xFF;
        }
    }
    OS::DCFlushRange(this->qrTexture, textureSide * textureSide);
    this->qrSide = textureSide;
    this->qrChanges = changes;
    OS::Report("Pulsar: room table QR code, %d modules, link %d bytes\n", side, length);
}

//The header's plate_top: the code's texture (black and white, sampled without blending so that the modules stay sharp), or its own
static void SetPlateTexture(LayoutUIControl& line, const nw4r::lyt::TexMap* own, const GX::ColorS10* ownColors, u8* code, u32 side) {
    nw4r::lyt::Pane* pane = line.layout.GetPaneByName("plate_top");
    nw4r::lyt::Material* material = pane != nullptr ? pane->GetMaterial() : static_cast<nw4r::lyt::Material*>(nullptr);
    if(material == nullptr || material->GXMemNum.texMap == 0) return;
    nw4r::lyt::TexMap& map = material->GetTexMapAry()[0];
    if(code == nullptr) {
        map = *own;
        material->tevColours[0] = ownColors[0];
        material->tevColours[1] = ownColors[1];
        return;
    }
    map.image = code;
    map.palette = nullptr;
    map.width = side;
    map.height = side;
    map.minLOD = 0.0f;
    map.maxLOD = 0.0f;
    map.LODBias = 0;
    map.paletteEntryNum = 0;
    map.bits.textureFormat = GX::GX_TF_IA4;
    map.bits.mipmap = 0;
    map.bits.wrapS = 0; //clamp
    map.bits.wrapT = 0;
    map.bits.minFilter = 0; //near
    map.bits.magFilter = 0;
    map.bits.biasClampEnable = 0;
    map.bits.edgeLODEnable = 0;
    map.bits.anisotropy = 0;
    map.bits.paletteFormat = 0;
    //black and white as the material's two colors, should it map the texture between them
    material->tevColours[0].r = 0;
    material->tevColours[0].g = 0;
    material->tevColours[0].b = 0;
    material->tevColours[0].a = 255;
    material->tevColours[1].r = 255;
    material->tevColours[1].g = 255;
    material->tevColours[1].b = 255;
    material->tevColours[1].a = 255;
    GXInvalidateTexAll(); //the texture cache may hold what was at that address before
}

void EventTablePage::RestoreHeader() {
    SetPlateTexture(this->header, &this->headerTexMap, this->headerColors, nullptr, 0);
}

//The QR view, with the table's own lines: the header holds the code (its plate_top), the first row the line over it (its name box) and
//the one under it (its total box); the other rows hide. Show puts them all back
void EventTablePage::ShowQRView() {
    LayoutUIControl& code = this->header;
    ShowOnlyPane(code, "plate_top");
    PlacePane(code, "plate_top", 0.0f, 0.0f, qrSize, qrSize);
    SetPlateColor(code, "plate_top", 0xFFFFFFFF, 0xFFFFFFFF);
    this->MakeQR();
    SetPlateTexture(code, &this->headerTexMap, this->headerColors, this->qrTexture, this->qrSide);
    PlaceRow(code, qrCenterY);
    LayoutUIControl& lines = this->rows[0];
    lines.isHidden = false;
    ShowOnlyPane(lines, "name");
    lines.SetPaneVisibility("total", true);
    PlaceText(lines, "name", 0.0f, qrLineWidth, qrCaptionText, 1.0f);
    PlaceText(lines, "total", 0.0f, qrLineWidth, qrStatusText, 1.0f);
    nw4r::lyt::Pane* caption = lines.layout.GetPaneByName("name");
    if(caption != nullptr) caption->trans.y = qrCaptionY;
    nw4r::lyt::Pane* status = lines.layout.GetPaneByName("total");
    if(status != nullptr) status->trans.y = qrStatusY;
    SetTextColor(lines, "name", nameColor);
    SetTextColor(lines, "total", qrStatusColor);
    PlaceRow(lines, 0.0f);
    lines.SetTextBoxMessage("name", BMG_EVENT_TABLE_QR_CAPTION);
    for(u32 r = 1; r < this->rowControls; ++r) this->rows[r].isHidden = true;
    if(this->teamControls > 0) {
        this->teamHeader.isHidden = true;
        for(u32 t = 0; t < this->teamControls; ++t) this->teamRows[t].isHidden = true;
    }
}

void EventTablePage::SetQRShown(bool isShown) {
    this->isQRShown = isShown;
    if(isShown) {
        if(this->isCellUp) this->LeaveCells();
        this->shownChanges = RoomTable::Get().changeCount;
        this->ShowQRView();
        this->shownPictureState = 0xFF;
        this->UpdateQRStatus();
    }
    else {
        this->RestoreHeader();
        this->FillRoom(); //Show places, sizes and shows everything again
    }
    this->SetRoomBottomText();
}

//The line under the code: where the table's picture went, or that it's still being written
void EventTablePage::UpdateQRStatus() {
    const u32 state = RoomTable::GetPictureState();
    if(state == this->shownPictureState) return;
    this->shownPictureState = state;
    const u32 size = sizeof(this->statusText) / sizeof(wchar_t);
    switch(state) {
        case RoomTable::PICTURE_SAVING:
            swprintf(this->statusText, size, L"Saving the table's picture...");
            break;
        case RoomTable::PICTURE_SAVED: {
            wchar_t location[80];
            RoomTable::GetPictureLocation(location, 80);
            swprintf(this->statusText, size, L"Picture saved: %ls", location);
            break;
        }
        case RoomTable::PICTURE_FAILED:
            swprintf(this->statusText, size, L"The table's picture could not be saved");
            break;
        default:
            this->statusText[0] = 0;
    }
    Text::Info info;
    info.strings[0] = this->statusText;
    this->rows[0].SetTextBoxMessage("total", BMG_TEXT, &info);
}

//"After GP 2 of 3", and the QR code's button when there's a code; for the host, that the names and scores can be changed
void EventTablePage::SetRoomBottomText() {
    Text::Info info;
    info.intToPass[0] = RoomTable::Get().gpCount;
    info.intToPass[1] = RoomTable::maxGPs;
    const bool isEditing = this->canEdit && !this->isQRShown;
    u32 bmgId = isEditing ? BMG_EVENT_TABLE_EDIT : BMG_EVENT_TABLE_AFTER_GP;
    if(this->hasQR && IsOnGameCube()) bmgId = isEditing ? BMG_EVENT_TABLE_EDIT_Y : BMG_EVENT_TABLE_AFTER_GP_Y;
    else if(this->hasQR) bmgId = isEditing ? BMG_EVENT_TABLE_EDIT_PLUS : BMG_EVENT_TABLE_AFTER_GP_PLUS;
    this->bottomText->SetMessage(bmgId, &info);
}

}//namespace UI
}//namespace Pulsar
