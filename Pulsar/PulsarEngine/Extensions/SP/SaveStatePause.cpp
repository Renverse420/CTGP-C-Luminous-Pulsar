#include <kamek.hpp>
#include <MarioKartWii/UI/Page/RaceMenu/TTPause.hpp>
#include <MarioKartWii/UI/Page/RaceHUD/RaceHUD.hpp>
#include <MarioKartWii/UI/Ctrl/PushButton.hpp>
#include <MarioKartWii/UI/Section/SectionMgr.hpp>
#include <MarioKartWii/UI/Layout/ControlLoader.hpp>
#include <MarioKartWii/Input/ControllerHolder.hpp>
#include <MarioKartWii/Input/Controller.hpp>
#include <PulsarSystem.hpp>
#include <UI/UI.hpp>
#include <Extensions/SP/SaveStateManager.hpp>
#include <Extensions/SP/SaveStatePause.hpp>

/*
The time trial pause menu's save state buttons (mkw-sp's TaRaceMenuPage and RaceMenuPage). In the time trials of the local player it has
8 buttons instead of the game's 5, from RaceAssets' PauseMenuTimeAttackSP.brctr (.claude/tools/packconfig/pausemenu_assets.ps1): Continue,
Restart, Save States & Item Wheel, Save State, Load State, Change Course, Change Character, Quit. Save States & Item Wheel switches both features on
or off (its text says which, the user's wish of 2026-12-16: one button); while it's off, Save State and Load State are hidden under it and
the other 6 have the game's own size, and switching it on slides the two out while all shrink to the brctr's size and places (the open
menu). The new buttons keep the menu open, as in mkw-sp.
Pages::RaceMenu::OnInit names each button from a list, by the button's id (the game's 37 names at 808da7a8, which other data follows):
every race menu reads this file's copy instead, which goes on with the 3 new names (ids 37 to 39). The game's press handler (RaceMenu::
OnButtonClick) knows ids up to 35 and ends the menu for any other, so the time trial pause menu takes this file's handler, which passes the
game's buttons on to it. The menu is made when the race's section loads: whether it gets the buttons goes by that section
*/
namespace Pulsar {
namespace SP {

enum PauseButtonId {
    PAUSEBUTTON_SAVESTATE = 37,
    PAUSEBUTTON_LOADSTATE = 38,
    PAUSEBUTTON_SWITCH = 39 //Save States & Item Wheel
};

//the game's 37 (mkw-sp's sButtonStrings has the same), then the time trial pause menu's 3: brctr variants
static const char* buttonVariants[] ={
    "ButtonContinue", "ButtonQuit", "ButtonRestart", "ButtonRestart", "ButtonReplay", "ButtonChangeCourse", "ButtonChangeCharacter",
    "ButtonNext", "ButtonRanking", "ButtonContinueReplay", "ButtonRestartReplay", "ButtonQuitReplay", "ButtonContinue", "ButtonQuit",
    "ButtonBattleGhost", "ButtonRestart", "ButtonContinue", "ButtonQuit", "ButtonChangeMission", "ButtonSend", "ButtonNoSend",
    "ButtonGoRanking", "ButtonNotGoRanking", "ButtonConfirmContinue", "ButtonConfirmQuit", "ButtonSendRecord", "ButtonSend",
    "ButtonNoSend", "ButtonFriendGhostBattle", "ButtonGoFriendRoom", "ButtonNotGoFriendRoom", "ButtonNextGhost", "ButtonYes", "ButtonNo",
    "ButtonQuit", "ButtonYes", "ButtonNo",
    "ButtonSaveState", "ButtonLoadState", "ButtonSaveStates"
};

asmFunc LoadButtonVariants() {
    ASM(
        nofralloc;
    lis r15, buttonVariants@ha;
    addi r15, r15, buttonVariants@l;
    blr;
        )
}
kmCall(0x80858eec, LoadButtonVariants); //lis r15,0x808e (the game's list) in Pages::RaceMenu::OnInit; r3 and the rest are left alone
kmWrite32(0x80858ef4, 0x60000000); //addi r15,r15,-22616

//Continue, Restart, Save States & Item Wheel, Save State, Load State, Change Course, Change Character, Quit, in page->buttons' order (the game's:
//Continue, Restart, Change Course, Change Character, Quit)
static const u32 pauseButtons[] ={ 0, 2, PAUSEBUTTON_SWITCH, PAUSEBUTTON_SAVESTATE, PAUSEBUTTON_LOADSTATE, 5, 6, 1 };
static const u32 pauseButtonCount = sizeof(pauseButtons) / sizeof(pauseButtons[0]);
static const u32 switchIdx = 2; //page->buttons[2]
static const u32 firstStateIdx = 3; //Save State, then Load State
static const u32 lastStateIdx = 4;

//a time trial's or a ghost race's section (as UI::TTSplitsGetNextPage): the local player drives. The race's own settings (Racedata's
//racesScenario) may not be there yet when its pages are made
static bool HasSaveStateButtons() {
    const SectionMgr* mgr = SectionMgr::sInstance;
    if(mgr == nullptr || mgr->curSection == nullptr) return false;
    const SectionId id = mgr->curSection->sectionId;
    return (id == SECTION_TT || id == SECTION_GHOST_RACE_1 || id == SECTION_GHOST_RACE_2) && !System::sInstance->IsContext(PULSAR_MODE_OTT);
}

class PauseButtons : public Pages::RaceMenu { //never made: only its press handler, which the time trial pause menu takes
public:
    void OnButtonClick(PushButton& button, u32 hudSlotId);
};

static void ShowSwitch(PushButton& button) {
    button.SetMessage(IsSaveStatesOn() ? UI::BMG_SAVESTATES_ON : UI::BMG_SAVESTATES_OFF);
}

void PauseButtons::OnButtonClick(PushButton& button, u32 hudSlotId) {
    switch(button.buttonId) {
        case PAUSEBUTTON_SAVESTATE:
            SaveState();
            return;
        case PAUSEBUTTON_LOADSTATE:
            LoadState();
            return;
        case PAUSEBUTTON_SWITCH: //AfterControlUpdate slides Save State and Load State out or in
            SetSaveStates(!IsSaveStatesOn());
            ShowSwitch(button);
            return;
    }
    this->Pages::RaceMenu::OnButtonClick(button, hudSlotId);
}

//Pages::TTPause's vtable: the button count (RaceMenu::OnInit reads it once, then names and loads the buttons), their ids, their brctr
static u32 GetButtonCount(Pages::TTPause* page) {
    if(!HasSaveStateButtons()) return page->Pages::TTPause::GetButtonCount();
    page->onButtonClickHandler.ptmf = &PauseButtons::OnButtonClick;
    return pauseButtonCount;
}
kmWritePointer(0x808bded8, GetButtonCount);

static const u32* GetVariantsIdxArray(const Pages::TTPause* page) {
    if(!HasSaveStateButtons()) return page->Pages::TTPause::GetVariantsIdxArray();
    return pauseButtons;
}
kmWritePointer(0x808bdedc, GetVariantsIdxArray);

static const char* GetButtonsBRCTRName(const Pages::TTPause* page) {
    if(!HasSaveStateButtons()) return page->Pages::TTPause::GetButtonsBRCTRName();
    return "PauseMenuTimeAttackSP";
}
kmWritePointer(0x808bdee4, GetButtonsBRCTRName);

//The menu with the save state buttons: one time trial pause menu at a time, every one sets this when made (InitPauseHelp). The line under
//the buttons (RaceAssets' game_image/ctrl/PULPauseHelp.brctr, the game's GhostMessage layout lower down) shows while Save States & Item Wheel
//is selected and says that controller's item wheel button
static const u32 slideFrames = 10; //as the settings panel's HUD rows
static struct {
    const Pages::RaceMenu* page;
    LayoutUIControl* help;
    LayoutUIControl* otherHint; //where the line's end would be
    bool isRead; //openY etc. read from the brctr's places, once the buttons are there (the first OnActivate)
    float openY[pauseButtonCount]; //each button's place with Save State and Load State shown
    float openScale; //and their size then
    u32 players; //the players RaceMenu::OnInit let use the buttons (PushButton::Load's localPlayerBitfield)
    u32 openFrames; //0: Save State and Load State hidden under the switch, slideFrames: out
} pauseMenu;

bool InitPauseHelp(Pages::RaceMenu& page, u32 gameControlCount, u32 furtherControls) {
    if(page.pageId != PAGE_TT_PAUSE_MENU) return false;
    pauseMenu.page = nullptr;
    pauseMenu.help = nullptr;
    pauseMenu.otherHint = nullptr;
    pauseMenu.isRead = false;
    if(!HasSaveStateButtons()) return false;
    page.InitControlGroup(gameControlCount + 1 + furtherControls);
    LayoutUIControl* help = new LayoutUIControl;
    page.AddControl(gameControlCount, *help, 0);
    ControlLoader loader(help);
    loader.Load(UI::raceFolder, "PULPauseHelp", "PULPauseHelp", nullptr);
    help->isHidden = true;
    pauseMenu.help = help;
    pauseMenu.page = &page;
    return true;
}

void SetPauseOtherHint(LayoutUIControl* hint) { pauseMenu.otherHint = hint; }

static void ShowHelp(bool isShown) {
    if(pauseMenu.help == nullptr) return;
    pauseMenu.help->isHidden = !isShown;
    if(pauseMenu.otherHint != nullptr) pauseMenu.otherHint->isHidden = isShown;
}

static bool IsMenuReady(const Pages::TTPause* page) {
    return pauseMenu.page == page && page->buttons != nullptr && page->buttonCount == pauseButtonCount;
}

//a button the cursor skips (as the settings panel's rows): no player may use it, so its Init, which runs after OnActivate, keeps it so
static void SetButtonUsable(PushButton& button, bool isUsable) {
    button.manipulator.inaccessible = !isUsable;
    button.localPlayerBitfield = isUsable ? pauseMenu.players : 0;
    button.manipulator.enabledHudSlotsBitfield = button.localPlayerBitfield;
}

static void SetPlace(UIControl& control, float y, u8 opacity, float scale) {
    control.positionAndscale[0].position.y = y;
    control.positionAndscale[0].scale.x = scale;
    control.positionAndscale[0].scale.z = scale;
    control.positionAndscale[0].opacity = opacity;
    control.CalcPositions();
}

//While the switch is off the 6 buttons are near the game's own size (the brctr's, for 8, is smaller: the user's wish of 2026-12-16), this far
//apart from the top one down (a bit more room between them than at 1.0 and 64, also the user's wish); the line under them keeps its place
//under both (Quit's lowest edge: -177 off, -178 on, the line from -180)
static const float closedScale = 0.92f;
static const float closedSpacing = 67.5f;

//the buttons at openFrames: Save State and Load State come out from under the switch, the buttons go from their closed size and places to the
//brctr's
static void PlaceButtons(Pages::TTPause* page) {
    const float x = static_cast<float>(pauseMenu.openFrames) / slideFrames;
    const float t = x * x * (3.0f - 2.0f * x);
    const float scale = closedScale + (pauseMenu.openScale - closedScale) * t;
    const float closedSwitchY = pauseMenu.openY[0] - switchIdx * closedSpacing;
    u32 shown = 0; //place among the buttons that are always there
    for(u32 i = 0; i < pauseButtonCount; ++i) {
        PushButton& button = page->buttons[i];
        if(i >= firstStateIdx && i <= lastStateIdx) {
            SetPlace(button, closedSwitchY + (pauseMenu.openY[i] - closedSwitchY) * t, static_cast<u8>(255.0f * t), scale);
            button.isHidden = pauseMenu.openFrames == 0;
            SetButtonUsable(button, pauseMenu.openFrames == slideFrames);
        }
        else {
            const float closedY = pauseMenu.openY[0] - static_cast<float>(shown) * closedSpacing;
            ++shown;
            SetPlace(button, closedY + (pauseMenu.openY[i] - closedY) * t, 255, scale);
        }
    }
}

static u32 GetPauseHelpText() {
    const SectionMgr* mgr = SectionMgr::sInstance;
    ControllerType type = GCN;
    if(mgr != nullptr) {
        const Input::RealControllerHolder* holder = mgr->pad.padInfos[0].controllerHolder;
        if(holder != nullptr && holder->curController != nullptr) type = holder->curController->GetType();
    }
    switch(type) {
        case CLASSIC: return UI::BMG_ITEMWHEEL_HELP_CLASSIC;
        case NUNCHUCK: return UI::BMG_ITEMWHEEL_HELP_NUNCHUCK;
        case WHEEL: return UI::BMG_ITEMWHEEL_HELP_WHEEL;
    }
    return UI::BMG_ITEMWHEEL_HELP_GCN;
}

//each time the menu opens: the switch's text, Save State and Load State out or hidden (no slide), the line under the buttons gets the
//controller's button, and the HUD's ghost message (bottom left, where Quit Game is) is hidden until the race goes on (SaveStateHooks.cpp's
//SetGhostMessageHidden shows it again then)
static void OnActivate(Pages::TTPause* page) {
    page->Pages::RaceMenu::OnActivate();
    if(!IsMenuReady(page)) return;
    if(!pauseMenu.isRead) {
        for(u32 i = 0; i < pauseButtonCount; ++i) pauseMenu.openY[i] = page->buttons[i].positionAndscale[0].position.y;
        pauseMenu.openScale = page->buttons[0].positionAndscale[0].scale.x;
        pauseMenu.players = page->buttons[0].localPlayerBitfield;
        pauseMenu.isRead = true;
    }
    pauseMenu.openFrames = IsSaveStatesOn() ? slideFrames : 0;
    ShowSwitch(page->buttons[switchIdx]);
    PlaceButtons(page);
    if(pauseMenu.help != nullptr) {
        pauseMenu.help->SetMessage(GetPauseHelpText(), nullptr);
        ShowHelp(false);
    }
    Pages::RaceHUD* hud = Pages::RaceHUD::sInstance;
    if(hud != nullptr && hud->ghostMessage != nullptr) hud->ghostMessage->isHidden = true;
}
kmWritePointer(0x808bde9c, OnActivate);

//each frame the menu is up: the slide after the switch was pressed, and the line under the buttons while the switch is selected
static void AfterControlUpdate(Pages::TTPause* page) {
    page->Pages::RaceMenu::AfterControlUpdate();
    if(!IsMenuReady(page) || !pauseMenu.isRead) return;
    const u32 target = IsSaveStatesOn() ? slideFrames : 0;
    if(pauseMenu.openFrames != target) {
        if(pauseMenu.openFrames < target) ++pauseMenu.openFrames;
        else --pauseMenu.openFrames;
        PlaceButtons(page);
    }
    ShowHelp(page->buttons[switchIdx].IsSelected());
}
kmWritePointer(0x808bdeb8, AfterControlUpdate);

}//namespace SP
}//namespace Pulsar
