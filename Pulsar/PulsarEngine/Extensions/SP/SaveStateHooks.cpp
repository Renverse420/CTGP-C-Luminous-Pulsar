#include <PulsarSystem.hpp>
#include <MarioKartWii/Race/RaceData.hpp>
#include <MarioKartWii/Race/RaceInfo/RaceInfo.hpp>
#include <MarioKartWii/Input/ControllerHolder.hpp>
#include <MarioKartWii/Input/Controller.hpp>
#include <MarioKartWii/Kart/KartManager.hpp>
#include <MarioKartWii/Kart/KartStatus.hpp>
#include <MarioKartWii/Item/ItemManager.hpp>
#include <MarioKartWii/UI/Section/SectionMgr.hpp>
#include <MarioKartWii/UI/Page/RaceHUD/RaceHUD.hpp>
#include <MarioKartWii/UI/Layout/ControlLoader.hpp>
#include <core/rvl/PAD.hpp>
#include <core/rvl/WPAD.hpp>
#include <Extensions/SP/SaveStateManager.hpp>

//Save states and the item wheel in time trials while driving (see SaveStateManager.hpp; the pause menu's buttons are SaveStatePause.cpp)
namespace Pulsar {
namespace SP {

static bool isRunUsed = false; //a state was loaded or the item wheel used since this race was loaded
static bool isWheelUsed = false; //the item wheel was used in this run: while it stays on, the kart's items don't run out (mkw-sp)
static u16 minusFrames = 0; //frames the Classic Controller's - has been held
static u16 lastButtons = 0; //the local player's buttons in the last race frame these hooks saw

bool IsActive() {
    const Racedata* racedata = Racedata::sInstance;
    if(racedata == nullptr) return false;
    const RacedataScenario& scenario = racedata->racesScenario;
    return scenario.settings.gamemode == MODE_TIME_TRIAL && scenario.players[0].playerType == PLAYER_REAL_LOCAL
        && !System::sInstance->IsContext(PULSAR_MODE_OTT);
}

//the pause menu's switch: off whenever a race loads, so a restart or a new time trial after leaving one starts with it off (the user's wish,
//2026-12-16); not in the settings file
static bool isSaveStatesOn = false;

bool IsSaveStatesOn() { return isSaveStatesOn; }

void SetSaveStates(bool isOn) { isSaveStatesOn = isOn; }

bool IsRunUsed() { return isRunUsed && IsActive(); }

void SetRunUsed() { isRunUsed = true; }

//out of bounds or respawning (the kart's status bits): a state is neither saved nor loaded then
bool IsKartRespawning() {
    const Kart::Manager* karts = Kart::Manager::sInstance;
    if(karts == nullptr || karts->playerCount == 0) return true;
    const Kart::Player* player = karts->GetKartPlayer(0);
    if(player == nullptr || player->pointers.kartStatus == nullptr) return true;
    const Kart::Status* status = player->pointers.kartStatus;
    return (status->bitfield0 & 0x10) || (status->bitfield1 & 0x2) || (status->bitfield2 & 0x2000) || (status->bitfield2 & 0x4000);
}

//the pause menu's switch is on (it also shows Save State and Load State), racing, not out of bounds
static bool CanUseState() {
    const Raceinfo* raceinfo = Raceinfo::sInstance;
    return IsActive() && IsSaveStatesOn() && raceinfo != nullptr && raceinfo->stage == RACESTAGE_RACE && !IsKartRespawning();
}

bool SaveState() {
    if(!CanUseState()) return false;
    SaveStateManager::Instance()->save();
    return SaveStateManager::Instance()->hasState();
}

bool LoadState() {
    if(!CanUseState() || !SaveStateManager::Instance()->reload()) return false;
    isRunUsed = true;
    return true;
}

//the item wheel's button (mkw-sp's KartItem::calc): GameCube Y, Classic ZL, Wii Remote + Nunchuk D-Pad Down, Wii Wheel -
static u16 GetWheelButton(ControllerType type) {
    switch(type) {
        case GCN: return PAD::PAD_BUTTON_Y;
        case CLASSIC: return WPAD::WPAD_CL_TRIGGER_ZL;
        case NUNCHUCK: return WPAD::WPAD_BUTTON_DOWN;
        case WHEEL: return WPAD::WPAD_BUTTON_MINUS;
    }
    return 0;
}

bool TakesButton(ControllerType type, u16 button) {
    if(!IsActive() || !IsSaveStatesOn()) return false;
    const u16 wheel = GetWheelButton(type);
    return wheel != 0 && (button & wheel) != 0;
}

//mkw-sp's order; any other item (the Triple Mushrooms a time trial starts with) gives the first
static const ItemId wheelItems[] ={ MUSHROOM, GOLDEN_MUSHROOM, STAR, MEGA_MUSHROOM, BULLET_BILL, BANANA, FAKE_ITEM_BOX, GREEN_SHELL,
    BOBOMB, THUNDER_CLOUD };
static const u32 wheelItemCount = sizeof(wheelItems) / sizeof(wheelItems[0]);

static void TurnItemWheel() {
    Item::Manager* items = Item::Manager::sInstance;
    if(items == nullptr || items->players == nullptr) return;
    Item::PlayerInventory& inventory = items->players[0].inventory;
    ItemId next = wheelItems[0];
    for(u32 i = 0; i + 1 < wheelItemCount; ++i) {
        if(wheelItems[i] == inventory.currentItemId) {
            next = wheelItems[i + 1];
            break;
        }
    }
    inventory.SetItem(next, false);
    isWheelUsed = true;
    isRunUsed = true;
}

//each race frame (Raceinfo::Update, not while paused): the item wheel, and the Classic Controller's - (released after a tap: save; after
//1 s or more: load, as mkw-sp's SaveStateManager::processInput), and the rewind (Rewind.cpp)
static void OnRaceFrame() {
    if(!IsActive()) return;
    const Raceinfo* raceinfo = Raceinfo::sInstance;
    const SectionMgr* sectionMgr = SectionMgr::sInstance;
    if(raceinfo == nullptr || raceinfo->stage != RACESTAGE_RACE || sectionMgr == nullptr) { minusFrames = 0; lastButtons = 0; return; }
    Input::RealControllerHolder* holder = sectionMgr->pad.padInfos[0].controllerHolder;
    if(holder == nullptr || holder->curController == nullptr) return;
    const ControllerType type = holder->curController->GetType();
    const u16 buttons = holder->inputStates[0].buttonRaw;
    const u16 pressed = buttons & ~lastButtons;
    lastButtons = buttons;

    const u16 wheel = GetWheelButton(type);
    if(IsSaveStatesOn()) {
        const bool isTap = UpdateRewind(type, buttons, holder->inputStates[0].buttonActions);
        if(type == WHEEL ? isTap : wheel != 0 && (pressed & wheel) != 0) TurnItemWheel();
    }
    else ResetRewind();

    if(type == CLASSIC) {
        if((buttons & WPAD::WPAD_CL_BUTTON_MINUS) != 0) {
            if(minusFrames < 0xFFFF) ++minusFrames;
        }
        else if(minusFrames != 0) {
            if(minusFrames >= 60) LoadState();
            else SaveState();
            minusFrames = 0;
        }
    }
}
static RaceFrameHook raceFrame(OnRaceFrame);

//every race and restart starts with the switch off, no state, unused, with the items running out as usual
static void OnRaceLoad() {
    isSaveStatesOn = false;
    SaveStateManager::Instance()->reset();
    PrepareRewind();
    isRunUsed = false;
    isWheelUsed = false;
    minusFrames = 0;
    lastButtons = 0;
}
static RaceLoadHook raceLoad(OnRaceLoad);

//The kart's items don't run out or get lost (mkw-sp skips these two with its wheel on) once the item wheel was used in this time trial and
//while it stays on; other items players (the ghosts) as the game does. Both replace the game's functions entirely (the same stores, at the
//same offsets: the header's struct has isItemForcedDueToCapacity at 0x28, the game writes 0x29)
static bool AreItemsKept(const Item::PlayerInventory* inventory) {
    const Item::Manager* items = Item::Manager::sInstance;
    return isWheelUsed && items != nullptr && items->players != nullptr && inventory == &items->players[0].inventory
        && IsActive() && IsSaveStatesOn();
}

static void ClearInventory(Item::PlayerInventory* inventory) {
    u8* p = reinterpret_cast<u8*>(inventory);
    *reinterpret_cast<u32*>(p + 0x4) = ITEM_NONE;
    *reinterpret_cast<u32*>(p + 0x8) = 0;
    p[0x29] = 0;
    *reinterpret_cast<u32*>(p + 0x18) = 0;
    *reinterpret_cast<u32*>(p + 0xC) = 0;
    *reinterpret_cast<u32*>(p + 0x10) = 0;
    *reinterpret_cast<u32*>(p + 0x14) = 0;
    p[0x1C] = 0;
    *reinterpret_cast<u32*>(p + 0x20) = 0;
    *reinterpret_cast<u32*>(p + 0x24) = 0;
}

static void ClearAll(Item::PlayerInventory* inventory) { //Item::PlayerInventory::ClearAll
    if(AreItemsKept(inventory)) return;
    ClearInventory(inventory);
}
kmBranch(0x807bc9c0, ClearAll);

static void RemoveItems(Item::PlayerInventory* inventory, u32 count) { //Item::PlayerInventory::RemoveItems: an item used
    if(AreItemsKept(inventory)) return;
    u32& itemCount = *reinterpret_cast<u32*>(reinterpret_cast<u8*>(inventory) + 0x8);
    itemCount -= count;
    if(itemCount != 0) return;
    ClearInventory(inventory);
}
kmBranch(0x807bc97c, RemoveItems);

//Pages::RaceHUD loads the ghost message from game_image/ctrl/GhostMessage.brctr; RaceAssets' PULGhostMessage.brctr (pausemenu_assets.ps1)
//is that layout at the game's height but right of the speedometers on the left (where the user marked it). Its own name: the race's own
//archive, which has the game's, is searched before RaceAssets
static void LoadGhostMessage(ControlLoader* loader, const char* folder, const char*, const char* variant, const char** anims) {
    loader->Load(folder, "PULGhostMessage", variant, anims);
}
kmCall(0x8085853c, LoadGhostMessage);

//the time trial pause menu with the save state buttons is up: its Quit Game button is where the ghost message is (bottom left)
static bool IsPauseMenuUp() {
    const SectionMgr* mgr = SectionMgr::sInstance;
    if(!IsActive() || mgr == nullptr || mgr->curSection == nullptr) return false;
    const Page* top = mgr->curSection->GetTopLayerPage();
    return top != nullptr && top->pageId == PAGE_TT_PAUSE_MENU;
}

//Pages::RaceHUD::AfterControlUpdate hides or shows the game's ghost message every frame (shown past 6 minutes, stb r4,0x80(r3)): also
//shown once a state was loaded or the item wheel used in this run, and hidden while the pause menu is up (SaveStatePause.cpp hides it
//when the menu opens)
static bool isGhostMessageUp = false;
bool IsGhostMessageUp() { return isGhostMessageUp; }

static void SetGhostMessageHidden(LayoutUIControl* message, bool isHidden) {
    isGhostMessageUp = !isHidden || IsRunUsed();
    message->isHidden = !isGhostMessageUp || IsPauseMenuUp();
}
kmCall(0x80857aac, SetGhostMessageHidden);

}//namespace SP
}//namespace Pulsar
