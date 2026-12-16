#include <UI/EventTable/EventTable.hpp>
#include <UI/ChangeCombo/ChangeCombo.hpp>
#include <UI/ExtendedTeamSelect/ExtendedTeamManager.hpp>
#include <UI/ExtendedTeamSelect/ExtendedTeamSelect.hpp>
#include <core/nw4r/lyt/Material.hpp>
#include <core/rvl/PAD.hpp>
#include <core/rvl/WPAD.hpp>
#include <core/nw4r/lyt/Picture.hpp>
#include <core/nw4r/lyt/TextBox.hpp>
#include <MarioKartWii/UI/Section/SectionMgr.hpp>
#include <MarioKartWii/UI/Page/Other/SELECTStageMgr.hpp>
#include <MarioKartWii/RKNet/RKNetController.hpp>
#include <MarioKartWii/Input/ControllerHolder.hpp>
#include <Network/PacketExpansion.hpp>
#include <PulsarSystem.hpp>

namespace Pulsar {
namespace UI {

//---------------- the points ----------------

static const u32 maxRaces = 48; //races of a GP this console keeps points for: the host can set up to 34, a KO room has no end
static const u16 unknownPoints = 0xFFFF;
static const u32 maxRecords = 24; //this GP's players, those who left included

struct PointsRecord {
    RFL::CreateID createID; //the player's Mii, all 0 if the game gave none: a new player on the same console slot is another record
    u8 aid;
    u8 hudSlot;
    bool isUsed;
    u8 padding;
    u16 before[maxRaces]; //the player's GP total before and after race r (0-based), unknownPoints if they weren't in it
    u16 after[maxRaces];
};

static PointsRecord records[maxRecords];
static s32 firstSeenRace = -1; //the first race of this GP this console set up (SELECTStageMgr::PrepareRace)
static s32 lastSetUpRace = -1;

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
    if(race <= 0 || race != lastSetUpRace + 1) {
        for(u32 i = 0; i < maxRecords; ++i) records[i].isUsed = false;
        firstSeenRace = race < 0 ? 0 : race;
    }
    lastSetUpRace = race;
}

//Right after the game adds the race's points (RacedataScenario::UpdatePoints on the menu scenario: score = previousScore + the race's)
void EventTablePage::RecordRace(const RacedataScenario& scenario) {
    if(!IsFriendRoomRace(SectionMgr::sInstance->curSection->sectionId)) return;
    const s32 race = GetRaceNumber();
    if(race < 0 || race >= static_cast<s32>(maxRaces) || race != lastSetUpRace) return; //a race this console set up
    const RKNet::Controller* controller = RKNet::Controller::sInstance;
    if(controller == nullptr) return;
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
    }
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

static u16 GetToggleButton(ControllerType type) {
    switch(type) {
        case GCN: return PAD::PAD_BUTTON_Z;
        case CLASSIC: return WPAD::WPAD_CL_BUTTON_MINUS;
        default: return WPAD::WPAD_BUTTON_MINUS; //Wii Remote, with a Nunchuk or not
    }
}

//Input::State's buttonRaw is the controller's own: PAD for the GameCube controller, WPAD_CL for the Classic Controller, WPAD otherwise
bool EventTablePage::IsTogglePressed() {
    const SectionMgr* sectionMgr = SectionMgr::sInstance;
    u32 localCount = sectionMgr->sectionParams->localPlayerCount;
    if(localCount > 2) localCount = 2;
    if(localCount == 0) localCount = 1;
    for(u32 i = 0; i < localCount; ++i) {
        const Input::RealControllerHolder* holder = sectionMgr->pad.padInfos[i].controllerHolder;
        if(holder == nullptr || holder->curController == nullptr) continue;
        const u16 held = holder->inputStates[0].buttonRaw;
        const u16 pressed = held & ~holder->inputStates[1].buttonRaw;
        if((pressed & GetToggleButton(holder->curController->GetType())) != 0) return true;
    }
    return false;
}

u32 EventTablePage::GetHintBmg() {
    const Input::RealControllerHolder* holder = SectionMgr::sInstance->pad.padInfos[0].controllerHolder;
    if(holder != nullptr && holder->curController != nullptr && holder->curController->GetType() == GCN) return BMG_EVENT_TABLE_HINT;
    return BMG_EVENT_TABLE_HINT_MINUS;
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

static const char* const blockPanes[EventTablePage::maxColumns] ={ "b0", "b1", "b2", "b3" };
static_assert(EventTablePage::maxTeams == TEAM_COUNT, "Event Table: a row per Extended Teams team");

EventTablePage::EventTablePage() : isClosing(false), framesToRefresh(0) {
    hasBackButton = true;
    externControlCount = 0;
    internControlCount = 1 + maxPlayers + 1 + maxTeams; //the header, the rows, the teams' header and rows; Menu::OnInit adds its own after
    extraControlNumber = 0;
    controlSources = 2; //the title and the bottom bar
    titleBmg = BMG_EVENT_TABLE_TITLE;
    nextPageId = PAGE_NONE; //a layer that ends without a next page is taken off, and the VR page below goes on
    prevPageId = PAGE_NONE;
    nextSection = SECTION_NONE;
    movieStartFrame = -1;
    isLocked = false;
    activePlayerBitfield = 1;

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

    this->controlsManipulatorManager.Init(1, false);
    this->SetManipulatorManager(this->controlsManipulatorManager);
    this->controlsManipulatorManager.SetGlobalHandler(BACK_PRESS, this->onBackPressHandler, false, false);
}

void EventTablePage::OnInit() {
    Menu::OnInit();
    this->backButton.SetOnClickHandler(this->onBackButtonClickHandler, 0);
}

void EventTablePage::LoadRow(LayoutUIControl& row) {
    this->AddControl(this->controlCount++, row, 0);
    ControlLoader loader(&row);
    loader.Load(UI::controlFolder, "EventTableRow", "EventTableRow", nullptr);
}

UIControl* EventTablePage::CreateControl(u32 id) {
    LayoutUIControl* line;
    if(id == 0) line = &this->header;
    else if(id < 1 + maxPlayers) line = &this->rows[id - 1];
    else if(id == 1 + maxPlayers) line = &this->teamHeader;
    else if(id < 2 + maxPlayers + maxTeams) line = &this->teamRows[id - 2 - maxPlayers];
    else return nullptr;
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
    ExpVR* vr = GetVRPage();
    if(vr != nullptr) vr->SetEventTableUp(false);
    MenuInteractable::OnDeactivate();
}

void EventTablePage::BeforeControlUpdate() {
    if(this->currentState != STATE_ACTIVE || this->isClosing) return;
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
    this->Close(1, 0.0f);
}

void EventTablePage::OnBackButtonClick(PushButton& button, u32 hudSlotId) {
    this->Close(1, button.GetAnimationFrameSize());
}

void EventTablePage::Close(u32 animDirection, float delay) {
    if(this->isClosing) return;
    this->isClosing = true;
    this->nextPageId = PAGE_NONE;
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
    const u8* faces = reinterpret_cast<const u8*>(group.texObj[2]);
    return faces != nullptr && faces[idx * sizeof(MiiTexObj) + sizeof(GX::TexObj)] != 0;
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

void EventTablePage::Fill() {
    const Pages::SELECTStageMgr* stage = SectionMgr::sInstance->curSection->Get<Pages::SELECTStageMgr>();
    u32 playerCount = 0;
    if(stage != nullptr && RKNet::SELECTHandler::sInstance != nullptr && RKNet::Controller::sInstance != nullptr) {
        playerCount = stage->playerCount < maxPlayers ? stage->playerCount : maxPlayers;
    }
    s32 played; s32 length; bool hasEnd;
    GetProgress(played, length, hasEnd);
    if(played > static_cast<s32>(maxRaces)) played = maxRaces;

    //the columns: blocks of 4 races, the one being played so far; with more blocks than columns the first column takes the oldest ones
    s32 blockCount = played == 0 ? 1 : (played + 3) / 4;
    const s32 columnCount = blockCount < static_cast<s32>(maxColumns) ? blockCount : maxColumns;
    const s32 firstColumnBlocks = blockCount - columnCount + 1;
    s32 columnFirstRace[maxColumns];
    s32 columnLastRace[maxColumns];
    for(s32 c = 0; c < columnCount; ++c) {
        columnFirstRace[c] = c == 0 ? 0 : (firstColumnBlocks + c - 1) * 4;
        columnLastRace[c] = (firstColumnBlocks + c) * 4 - 1;
        if(hasEnd && columnLastRace[c] > length - 1) columnLastRace[c] = length - 1;
    }

    //the races this console has points for: from its first one of this GP, if it set up every race since (OnRaceSetUp)
    const bool hasHistory = firstSeenRace >= 0 && lastSetUpRace == played - 1;
    const s32 seenFrom = hasHistory ? firstSeenRace : played;

    //every player's total after each race: total[k] after k races, -1 if unknown
    s32 totals[maxPlayers][maxRaces + 1];
    s32 sums[maxPlayers];
    Mii* miis[maxPlayers];
    bool isLocal[maxPlayers];
    const RKNet::Controller* controller = RKNet::Controller::sInstance;
    for(u32 i = 0; i < playerCount; ++i) {
        const PlayerInfo& info = stage->infos[i];
        miis[i] = const_cast<MiiGroup&>(stage->miiGroup).GetMii(i);
        isLocal[i] = info.aid == controller->subs[controller->currentSub].localAid;
        sums[i] = GetSumPoints(info.aid, info.hudSlotid);
        RFL::CreateID noMii;
        u8* noMiiBytes = reinterpret_cast<u8*>(&noMii);
        for(u32 b = 0; b < sizeof(RFL::CreateID); ++b) noMiiBytes[b] = 0;
        const PointsRecord* rec = FindRecord(info.aid, info.hudSlotid, miis[i] != nullptr ? miis[i]->info.createID : noMii, false);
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
        if(total[played] > sums[i]) sums[i] = total[played];
        total[played] = sums[i];
    }

    //best first; ties keep the vote's order and share their place
    u32 order[maxPlayers];
    for(u32 i = 0; i < playerCount; ++i) {
        u32 k = i;
        while(k > 0 && sums[order[k - 1]] < sums[i]) {
            order[k] = order[k - 1];
            --k;
        }
        order[k] = i;
    }

    //each player's points in each column: -1 when unknown, 0 for a column not started yet (no race played)
    s32 blockPoints[maxPlayers][maxColumns];
    for(u32 i = 0; i < playerCount; ++i) {
        const s32* total = totals[i];
        for(s32 c = 0; c < columnCount; ++c) {
            s32 points = 0;
            s32 last = columnLastRace[c];
            if(last > played - 1) last = played - 1;
            if(last >= columnFirstRace[c]) {
                const s32 end = total[last + 1];
                const s32 start = total[columnFirstRace[c]];
                points = end < 0 || start < 0 || end < start ? -1 : end - start;
            }
            blockPoints[i][c] = points;
        }
    }

    //Extended Teams: each player's team (TEAM_COUNT: none), and each team's sums, as the member list has them (VotingVRPage_SetControlState)
    u32 teams[maxPlayers];
    s32 teamSums[maxTeams];
    s32 teamBlocks[maxTeams][maxColumns];
    bool isTeamShown[maxTeams];
    for(u32 t = 0; t < maxTeams; ++t) {
        teamSums[t] = 0;
        isTeamShown[t] = false;
        for(s32 c = 0; c < columnCount; ++c) teamBlocks[t][c] = 0;
    }
    const bool hasTeams = ExtendedTeamManager::IsActivated() && ExtendedTeamManager::sInstance != nullptr;
    for(u32 i = 0; i < playerCount; ++i) {
        teams[i] = TEAM_COUNT;
        if(hasTeams) teams[i] = ExtendedTeamManager::sInstance->GetPlayerTeamByAID(stage->infos[i].aid, stage->infos[i].hudSlotid);
        const u32 t = teams[i];
        if(t >= maxTeams) continue;
        isTeamShown[t] = true;
        teamSums[t] += sums[i];
        for(s32 c = 0; c < columnCount; ++c) {
            if(teamBlocks[t][c] < 0) continue;
            teamBlocks[t][c] = blockPoints[i][c] < 0 ? -1 : teamBlocks[t][c] + blockPoints[i][c]; //a member's unknown block: the team's too
        }
    }
    //the teams shown, best first; ties keep the teams' order and share their place
    u32 teamOrder[maxTeams];
    u32 teamCount = 0;
    for(u32 t = 0; t < maxTeams; ++t) {
        if(!isTeamShown[t]) continue;
        u32 k = teamCount++;
        while(k > 0 && teamSums[teamOrder[k - 1]] < teamSums[t]) {
            teamOrder[k] = teamOrder[k - 1];
            --k;
        }
        teamOrder[k] = t;
    }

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

    static const u32 lineCount = 2 + maxPlayers + maxTeams;
    LayoutUIControl* lines[lineCount];
    lines[0] = &this->header;
    for(u32 r = 0; r < maxPlayers; ++r) lines[1 + r] = &this->rows[r];
    lines[1 + maxPlayers] = &this->teamHeader;
    for(u32 t = 0; t < maxTeams; ++t) lines[2 + maxPlayers + t] = &this->teamRows[t];
    for(u32 l = 0; l < lineCount; ++l) {
        LayoutUIControl& line = *lines[l];
        const bool isHeader = l == 0 || l == 1 + maxPlayers;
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

    //the headers: each column's races, "Total", on a dark plate; the teams' header is the same, over their section
    LayoutUIControl* headers[2] ={ &this->header, &this->teamHeader };
    for(u32 h = 0; h < 2; ++h) {
        LayoutUIControl& line = *headers[h];
        SetGlass(line, headerPlateColor, headerPlateColor, headerPlateColor);
        line.SetPaneVisibility("local", false);
        line.SetPaneVisibility("border", false);
        line.SetPaneVisibility("icon_null", false);
        line.SetPaneVisibility("rank", false);
        line.SetPaneVisibility("name", false);
        for(s32 c = 0; c < columnCount; ++c) {
            Text::Info info;
            info.intToPass[0] = columnFirstRace[c] + 1;
            info.intToPass[1] = columnLastRace[c] + 1;
            const u32 bmgId = columnFirstRace[c] == columnLastRace[c] ? BMG_NUMBER_RACE : BMG_EVENT_TABLE_RACES;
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
    u32 rank = 0;
    for(u32 r = 0; r < maxPlayers; ++r) {
        LayoutUIControl& row = this->rows[r];
        row.isHidden = r >= playerCount;
        if(row.isHidden) continue;
        const u32 i = order[r];
        if(r == 0 || sums[i] != sums[order[r - 1]]) rank = r + 1;
        PlaceRow(row, firstRowY - r * pitch);
        if(teams[i] < maxTeams) {
            u8 color[3];
            ExtendedTeamSelect::GetTeamColor(static_cast<ExtendedTeamID>(teams[i]), color[0], color[1], color[2]);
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
        row.SetPaneVisibility("plate_top", !isLocal[i]);
        row.SetPaneVisibility("plate_bot", !isLocal[i]);
        row.SetPaneVisibility("local", isLocal[i]);
        row.SetPaneVisibility("border", isLocal[i]);

        //the face, the vote's (the member list's, SetMiiPane's texture 2), once its textures are made: until then the panes have none
        const bool hasFace = miis[i] != nullptr && HasFace(stage->miiGroup, i); //a row shown: stage is there
        row.SetPaneVisibility("icon_null", hasFace);
        if(hasFace) {
            row.SetMiiPane("chara_icon", stage->miiGroup, i, 2);
            row.SetMiiPane("chara_icon_sha", stage->miiGroup, i, 2);
        }

        if(miis[i] != nullptr) {
            Text::Info nameInfo;
            nameInfo.miis[0] = miis[i];
            row.SetTextBoxMessage("name", BMG_MII_NAME, &nameInfo);
        }
        else row.SetTextBoxMessage("name", BMG_EVENT_TABLE_UNKNOWN);
        SetTextColor(row, "name", nameColor);

        for(s32 c = 0; c < columnCount; ++c) {
            SetNumber(row, blockPanes[c], blockPoints[i][c]);
            SetTextColor(row, blockPanes[c], pointsColor);
        }
        SetNumber(row, "total", sums[i]);
        SetTextColor(row, "total", pointsColor);

        row.SetTextBoxMessage("rank", BMG_EVENT_TABLE_RANK + rank - 1);
        SetTextColor(row, "rank", rankColor);
    }

    //Extended Teams: under the players (after the last one's shadow), the teams' header and a row per team, best first, in the team's
    //color: its place, its name, its members' sums
    this->teamHeader.isHidden = teamCount == 0;
    const float teamHeaderY = firstRowY - (shown - 1) * pitch - rowHeight / 2.0f - rowGap - teamGap - headerHeight / 2.0f;
    if(teamCount > 0) PlaceRow(this->teamHeader, teamHeaderY);
    const float firstTeamRowY = teamHeaderY - headerHeight / 2.0f - headerGap - rowHeight / 2.0f;
    u32 teamRank = 0;
    for(u32 k = 0; k < maxTeams; ++k) {
        LayoutUIControl& row = this->teamRows[k];
        row.isHidden = k >= teamCount;
        if(row.isHidden) continue;
        const u32 t = teamOrder[k];
        if(k == 0 || teamSums[t] != teamSums[teamOrder[k - 1]]) teamRank = k + 1;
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
            SetNumber(row, blockPanes[c], teamBlocks[t][c]);
            SetTextColor(row, blockPanes[c], pointsColor);
        }
        SetNumber(row, "total", teamSums[t]);
        SetTextColor(row, "total", pointsColor);
        row.SetTextBoxMessage("rank", BMG_EVENT_TABLE_RANK + teamRank - 1);
        SetTextColor(row, "rank", rankColor);
    }
}

}//namespace UI
}//namespace Pulsar
