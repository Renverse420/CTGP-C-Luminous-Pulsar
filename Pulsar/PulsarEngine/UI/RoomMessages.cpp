#include <Permanent.hpp>
#include <MarioKartWii/Race/Racedata.hpp>
#include <MarioKartWii/Race/RaceInfo/RaceInfo.hpp>
#include <MarioKartWii/RKNet/RKNetController.hpp>
#include <MarioKartWii/RKNet/USER.hpp>
#include <MarioKartWii/UI/Ctrl/CtrlRace/CtrlRaceBase.hpp>
#include <MarioKartWii/UI/Layout/ControlGroup.hpp>
#include <MarioKartWii/UI/Layout/ControlLoader.hpp>
#include <MarioKartWii/UI/Page/RaceHUD/RaceHUD.hpp>
#include <MarioKartWii/UI/Text/Text.hpp>
#include <core/System/SystemManager.hpp>
#include <core/nw4r/lyt/TextBox.hpp>
#include <core/rvl/OS/OS.hpp>
#include <include/c_wchar.h>
#include <PulsarSystem.hpp>
#include <UI/CtrlRaceBase/CustomCtrlRaceBase.hpp>
#include <UI/RoomMessages.hpp>
#include <DirectJoin/FindRoom.hpp>
#include <Network/HostSwitch.hpp>
#include <Network/RoomTrailer.hpp>
#include <UI/UI.hpp>
#include <Gamemodes/OnlineTT/OnlineTT.hpp>
#include <MarioKartWii/RKNet/PacketHolder.hpp>

extern "C" int DWC_GetNumConnectionHost(); //800d2158: this console included

namespace Pulsar {
namespace UI {
namespace RoomMessages {

//---------------------------------------------------------------------------------------------------------------------------------
//The messages: written on the network thread, read on the menu thread. A ring, by the number of the message
enum Kind {
    KIND_NONE, //taken back
    KIND_LEFT,
    KIND_NEW_HOST,
    KIND_OWN_ROOM, //this console is the new host
    KIND_ALL_LEFT //everybody at once: it was this console's connection
};
static const u32 nameChars = 10;
struct Message {
    wchar_t name[2 * nameChars + 6]; //"Toad and Toadette", for two players at one console
    u32 ms;
    vu8 kind;
};
static const u32 messageCount = 16;
struct Messages {
    Message all[messageCount];
};
static Permanent<Messages> messages;
static vu32 written = 0;
static u32 firstOfRace = 0; //the first message since the last race was loaded, for the vote after it
static bool isRaceShown = true; //those have been said again (or there was no race yet)
static u8 nextHost = 0xFF; //OnNextHost's, until the lost host's message is written

static const u32 waitMs = 350; //before a message is shown: when everybody is lost at once, there is only one message
static const u32 burstMs = 2000;

static u32 NowMs() { return static_cast<u32>(OS::TicksToMilliseconds(OS::GetTime())); }

static void CopyName(wchar_t* dest, const wchar_t* name) {
    u32 i = 0;
    for(; i < nameChars && name[i] != 0; ++i) dest[i] = name[i];
    dest[i] = 0;
}

//The Mii names of that console's players, as it sent them when it came into the room
static void GetName(u8 aid, wchar_t* dest) {
    dest[0] = 0;
    const RKNet::Controller* controller = RKNet::Controller::sInstance;
    const RKNet::USERHandler* user = RKNet::USERHandler::sInstance;
    if(user == nullptr || !user->isInitialized || aid >= 12) return;
    const RKNet::ControllerSub& sub = controller->subs[controller->currentSub];
    const bool isOwn = aid == sub.localAid;
    if(!isOwn && (user->aidsThatHaveGivenMiis >> aid & 1) == 0) return;
    const RKNet::USERPacket& packet = isOwn ? user->toSendPacket : user->receivedPackets[aid];
    CopyName(dest, packet.rflPacket.rawMiis[0].miiName);
    const u32 players = isOwn ? sub.localPlayerCount : sub.connectionUserDatas[aid].playersAtConsole;
    if(players < 2 || dest[0] == 0) return;
    wchar_t second[nameChars + 1];
    CopyName(second, packet.rflPacket.rawMiis[1].miiName);
    if(second[0] != 0) swprintf(dest + wcslen(dest), nameChars + 6, L" and %ls", second);
}

static Message& Write(Kind kind) {
    Message& message = messages->all[written % messageCount];
    message.kind = kind;
    message.name[0] = 0;
    message.ms = NowMs();
    return message;
}

void OnNextHost(u8 aid) { nextHost = aid; }

static void WriteNewHost(u8 aid) {
    const RKNet::Controller* controller = RKNet::Controller::sInstance;
    GetName(aid, Write(aid == controller->subs[controller->currentSub].localAid ? KIND_OWN_ROOM : KIND_NEW_HOST).name);
    ++written;
}
void OnOtherHost(u8 aid) { if(aid < 12) WriteNewHost(aid); }

void OnOutOfRoom() { //the next room's lobby has nothing to do with it
    firstOfRace = written;
    isRaceShown = true;
}
void OnRaceShown() { isRaceShown = true; }

void OnConsoleLost(u8 aid, bool isGoodbye) {
    static u32 burstFirst = 0, burstCount = 0, burstLast = 0;
    static bool isBurstGoodbye = false;
    const u8 next = nextHost;
    nextHost = 0xFF;
    const RKNet::Controller* controller = RKNet::Controller::sInstance;
    if(controller == nullptr || controller->roomType == RKNet::ROOMTYPE_NONE || controller->shutdownScheduled || Network::HostSwitch::IsKicked()) return;
    if(*reinterpret_cast<const u32*>(controller->unknown_0xec) == 1) return; //this console leaves the room: it closes the connections itself
    const RKNet::ControllerSub& sub = controller->subs[controller->currentSub];
    if(aid >= 12 || aid == sub.localAid || sub.localAid >= 12) return;
    const u32 now = NowMs();
    if(burstCount == 0 || now - burstLast > burstMs) {
        burstFirst = written;
        burstCount = 0;
        isBurstGoodbye = false;
    }
    ++burstCount;
    burstLast = now;
    if(isGoodbye) isBurstGoodbye = true; //somebody left on purpose: the connection is fine
    if(burstCount >= 2 && !isBurstGoodbye && DWC_GetNumConnectionHost() <= 1) {
        for(u32 i = burstFirst; i != written; ++i) messages->all[i % messageCount].kind = KIND_NONE;
        Write(KIND_ALL_LEFT);
        ++written;
        return;
    }
    GetName(aid, Write(KIND_LEFT).name);
    ++written;
    if(next < 12) WriteNewHost(next);
}

static void OnRaceLoad() {
    firstOfRace = written;
    isRaceShown = false;
}
static RaceLoadHook onRaceLoad(OnRaceLoad);

//---------------------------------------------------------------------------------------------------------------------------------
//The bubbles
static const u32 framesIn = 10;
static const u32 framesStay = 270;
static const u32 framesOut = 16;
static const float capWidth = 37.0f; //the pill's round ends (ModeBubble.cpp)
static const float textMargin = 14.0f; //between the text and them
static const float textMarginRace = -12.0f; //as little room beside the text as its round ends allow
static const float pillHeight = 70.0f;
static const float pillGap = 4.0f;
static const float pillDistanceRace = 68.0f; //its picture is only 60 high
static const u32 textChars = 2 * nameChars + 6 + 24;

void Bubbles::Load(LayoutUIControl& pill, const char* folder, const char* name) {
    static const char* noAnimGroups[2] = { nullptr, nullptr }; //see ModeBubble::Load
    TextBoxChars chars(textChars);
    ControlLoader loader(&pill);
    loader.Load(folder, name, "Comment", noAnimGroups);
    pill.SetPaneVisibility("window_c", false);
    pill.isHidden = true;
}

void Bubbles::Init(LayoutUIControl* upper, LayoutUIControl* lower, Look look, float x, float y, float scale, float maxWidth) {
    this->pills[0].control = upper;
    this->pills[1].control = lower;
    this->look = look;
    this->x = x;
    this->y = y;
    this->scale = scale;
    this->maxWidth = maxWidth;
    for(u32 i = 0; i < count; ++i) {
        this->pills[i].frame = 0;
        this->pills[i].width = 0.0f;
        this->pills[i].scale = scale;
    }
    this->next = isRaceShown ? written : firstOfRace;
    if(written - this->next > messageCount) this->next = written - messageCount;
}

void Bubbles::Place(u32 index) {
    const Pill& pill = this->pills[index];
    PositionAndScale& place = pill.control->positionAndscale[0];
    place.position.x = this->look == LOOK_RACE ? this->x + 0.5f * pill.width * pill.scale : this->x;
    place.position.y = this->y - static_cast<float>(index) * (this->look == LOOK_RACE ? pillDistanceRace : pillHeight + pillGap) * this->scale;
    place.scale.x = pill.scale;
    place.scale.z = pill.scale;
    pill.control->CalcPositions();
}

void Bubbles::Move(float x, float y) {
    if(this->x == x && this->y == y) return;
    this->x = x;
    this->y = y;
    for(u32 i = 0; i < count; ++i) if(this->pills[i].control != nullptr && this->pills[i].frame != 0) this->Place(i);
}

bool Bubbles::IsBusy() const { return this->next != written || this->pills[0].frame != 0 || this->pills[1].frame != 0; }

static float GetTextWidth(const LayoutUIControl& control, const wchar_t* text) {
    const nw4r::lyt::TextBox* box = static_cast<const nw4r::lyt::TextBox*>(const_cast<LayoutUIControl&>(control).layout.GetPaneByName("text"));
    const nw4r::ut::Font* font = Text::FontMgr::sInstance->fonts[Text::KART_KANJI_FONT];
    const float scale = box->fontSizeX / static_cast<float>(font->GetWidth());
    float width = 0.0f;
    for(; *text != 0; ++text) width += static_cast<float>(font->GetCharWidth(*text)) * scale;
    return width;
}

void Bubbles::Show(Pill& pill, u32 number) {
    const Message& message = messages->all[number % messageCount];
    wchar_t text[textChars + 1];
    const bool hasName = message.name[0] != 0;
    const wchar_t* name = hasName ? message.name : L"A player";
    switch(message.kind) {
        case KIND_NEW_HOST:
            swprintf(text, textChars + 1, L"New host: %ls", hasName ? message.name : L"another player");
            break;
        case KIND_OWN_ROOM:
            swprintf(text, textChars + 1, L"You are the new host");
            break;
        case KIND_ALL_LEFT:
            swprintf(text, textChars + 1, L"Your connection was lost");
            break;
        default:
            swprintf(text, textChars + 1, L"%ls disconnected", name);
            break;
    }
    LayoutUIControl& control = *pill.control;
    Text::Info info;
    info.strings[0] = text;
    control.SetMessage(BMG_TEXT, &info);
    const float half = 0.5f * GetTextWidth(control, text) + (this->look == LOOK_RACE ? textMarginRace : textMargin);
    pill.width = 2.0f * (half + capWidth);
    pill.scale = pill.width * this->scale > this->maxWidth ? this->maxWidth / pill.width : this->scale;
    this->Place(&pill - this->pills);
    lyt::Pane* left = control.layout.GetPaneByName("window_normal_l"); //its right side is its place
    lyt::Pane* right = control.layout.GetPaneByName("window_normal_r"); //its left side is
    left->trans.x = 0.0f;
    left->size.x = half;
    right->trans.x = 0.0f;
    right->size.x = half;
    control.layout.GetPaneByName("window_l")->trans.x = -(half + capWidth / 2);
    control.layout.GetPaneByName("window_r")->trans.x = half + capWidth / 2;
    const bool isLoss = message.kind == KIND_LEFT || message.kind == KIND_ALL_LEFT;
    static const char* pieces[4] = { "window_normal_l", "window_normal_r", "window_l", "window_r" };
    const bool isInRace = this->look == LOOK_RACE;
    control.layout.GetPaneByName("text")->alpha = isInRace ? 225 : 255;
    for(u32 i = 0; i < 4; ++i) {
        lyt::Pane* pane = control.layout.GetPaneByName(pieces[i]);
        pane->alpha = isInRace ? 140 : 255;
        GX::ColorS10& color = pane->GetMaterial()->tevColours[1];
        color.r = isLoss ? 176 : 24;
        color.g = isLoss ? 28 : 62;
        color.b = isLoss ? 44 : 156;
    }
    pill.frame = 1;
}

void Bubbles::Update(bool isHidden) {
    if(isHidden) {
        for(u32 i = 0; i < count; ++i) if(this->pills[i].control != nullptr) this->pills[i].control->isHidden = true;
        return;
    }
    for(u32 i = 0; i < count; ++i) {
        Pill& pill = this->pills[i];
        if(pill.frame != 0 && ++pill.frame > framesIn + framesStay + framesOut) pill.frame = 0;
    }
    const u32 end = written;
    const u32 now = NowMs();
    while(this->next != end) {
        const Message& message = messages->all[this->next % messageCount];
        if(message.kind != KIND_NONE) {
            if(now - message.ms < waitMs) break;
            Pill* free = nullptr;
            for(u32 i = 0; i < count && free == nullptr; ++i) if(this->pills[i].control != nullptr && this->pills[i].frame == 0) free = &this->pills[i];
            if(free == nullptr) break;
            this->Show(*free, this->next);
        }
        ++this->next;
    }
    for(u32 i = 0; i < count; ++i) {
        Pill& pill = this->pills[i];
        if(pill.control == nullptr) continue;
        pill.control->isHidden = pill.frame == 0;
        if(pill.control->isHidden) continue;
        u32 alpha = 255;
        if(pill.frame < framesIn) alpha = 255 * pill.frame / framesIn;
        else if(pill.frame > framesIn + framesStay) alpha = 255 * (framesIn + framesStay + framesOut - pill.frame) / framesOut;
        pill.control->layout.GetPaneByName("fukidashi_null")->alpha = static_cast<u8>(alpha);
    }
}

//---------------------------------------------------------------------------------------------------------------------------------
//In the race
static const float raceScale = 0.34f; //half as large as at the vote
static const float raceScale2P = 0.3f;
static const float itemHalfHeight = 20.5f; //the item's picture with its frame, before its scale; how wide the frame is: UI::itemFrameLeft
static const float itemGap = 3.0f;
static const float itemGap2P = 1.0f; //the position number is right under them
static const float pillInset = 5.5f; //the pill's picture begins that much inside of its panes, before its scale
static const float liveMessageLeft = -240.0f; //the live view's text, seen from its place: three lines
static const float liveMessageBottom = -36.0f;
class CtrlRaceRoomMessage : public CtrlRaceBase {
public:
    static u32 Count() {
        const RKNet::Controller* controller = RKNet::Controller::sInstance;
        if(controller == nullptr || controller->roomType == RKNet::ROOMTYPE_NONE || Racedata::sInstance->racesScenario.settings.gamemode < MODE_PRIVATE_VS) return 0;
        return HasRaceControl("PULRoomMessage") ? Bubbles::count : 0;
    }
    static void Create(Page& page, u32 index, u32 count) {
        CtrlRaceRoomMessage* first = nullptr;
        CtrlRaceRoomMessage* last = nullptr;
        for(u32 i = 0; i < count; ++i) {
            last = new(CtrlRaceRoomMessage);
            last->hudSlotId = 0;
            last->isFirst = i == 0;
            if(i == 0) first = last;
            page.AddControl(index + i, *last, 0);
            Bubbles::Load(*last, UI::raceFolder, "PULRoomMessage");
        }
        const bool isWide = SystemManager::sInstance->isWideScreen == 1;
        const float scale = Racedata::sInstance->racesScenario.localPlayerCount > 1 ? raceScale2P : raceScale;
        first->bubbles.Init(first, last, Bubbles::LOOK_RACE, isWide ? -374.0f : -281.0f, 90.0f, scale, isWide ? 320.0f : 240.0f);
        first->scale = scale;
    }
    const char* GetClassName() const override { return "CtrlRaceRoomMessage"; } //the wide HUD leaves it alone: it goes with the item box
    void OnUpdate() override {
        if(!this->isFirst || !this->bubbles.IsBusy()) return;
        this->FollowItemBox();
        this->bubbles.Update(false);
    }
private:
    //under the item box, of two players the upper one's. A console that watches has the live view's text there, and it goes under that
    void FollowItemBox() {
        const ControlGroup& group = Pages::RaceHUD::sInstance->controlGroup;
        const float gap = Racedata::sInstance->racesScenario.localPlayerCount > 1 ? itemGap2P : itemGap;
        for(u32 i = 0; i < group.controlCount; ++i) {
            const UIControl* control = group.controlArray[i];
            if(control == nullptr) continue;
            const char* name = control->GetClassName();
            const bool isLiveMessage = strcmp(name, "CtrlRaceLiveMessage") == 0;
            if(!isLiveMessage && (strcmp(name, "CtrlRaceItemWindow") != 0 || static_cast<const CtrlRaceBase*>(control)->hudSlotId != 0)) continue;
            const PositionAndScale& place = control->positionAndscale[0];
            const float left = isLiveMessage ? liveMessageLeft : -itemFrameLeft * place.scale.x;
            const float bottom = isLiveMessage ? liveMessageBottom : -itemHalfHeight * place.scale.z;
            this->bubbles.Move(place.position.x + left - pillInset * this->scale, place.position.y + bottom - gap - 0.5f * pillHeight * this->scale);
            if(isLiveMessage) return;
        }
    }

    float scale;
    Bubbles bubbles; //the first one's
    bool isFirst;
};
static CustomCtrlBuilder roomMessageBuilder(CtrlRaceRoomMessage::Count, CtrlRaceRoomMessage::Create);

}//namespace RoomMessages

//---------------------------------------------------------------------------------------------------------------------------------
//At the vote
kmWrite32(0x8064fdcc, 0x38800002); //SELECTStageMgr::OnInit: li r4, 1 (the clock) -> 2, room for the bubble

void ExpSELECTStageMgr::OnInit() {
    Network::RoomTrailer::OnVoteBegin();
    DirectJoin::FindRoom::OnVoteBegin();
    Pages::SELECTStageMgr::OnInit();
    this->AddControl(1, this->pill, 0);
    RoomMessages::Bubbles::Load(this->pill, UI::controlFolder, "PULModeBubble");
    const bool isWide = SystemManager::sInstance->isWideScreen == 1; //the title and the clock are further apart there (the game spreads a menu's places, not its sizes)
    this->bubbles.Init(&this->pill, nullptr, RoomMessages::Bubbles::LOOK_MENU, 37.0f, 194.0f, 0.5f, isWide ? 300.0f : 220.0f);
}

void ExpSELECTStageMgr::BeforeControlUpdate() { OTT::BeforeVotePageUpdate(this); }

void ExpSELECTStageMgr::AfterControlUpdate() {
    Pages::SELECTStageMgr::AfterControlUpdate();
    DirectJoin::FindRoom::UpdateVote(*this);
    this->bubbles.Update(this->status < STATUS_VR_PAGE || this->status > STATUS_VOTES_PAGE);
}

void ExpSELECTStageMgr::OnDeactivate() {
    RoomMessages::OnRaceShown();
    Network::RoomTrailer::OnVoteEnd();
    Pages::SELECTStageMgr::OnDeactivate();
}

}//namespace UI
}//namespace Pulsar
