#include <core/rvl/PAD.hpp>
#include <core/rvl/WPAD.hpp>
#include <MarioKartWii/3D/Camera/Camera.hpp>
#include <MarioKartWii/Input/ControllerHolder.hpp>
#include <MarioKartWii/Input/InputManager.hpp>
#include <MarioKartWii/Race/Raceinfo/Raceinfo.hpp>
#include <MarioKartWii/Scene/RaceScene.hpp>
#include <MarioKartWii/UI/Ctrl/CtrlRace/CtrlRaceBase.hpp>
#include <MarioKartWii/UI/Layout/ControlLoader.hpp>
#include <MarioKartWii/UI/Page/RaceMenu/RaceMenu.hpp>
#include <MarioKartWii/UI/Section/SectionMgr.hpp>
#include <core/nw4r/lyt/Material.hpp>
#include <Ghost/ReplaySpeed.hpp>
#include <PulsarSystem.hpp>
#include <UI/CtrlRaceBase/CustomCtrlRaceBase.hpp>
#include <UI/UI.hpp>

/*The speed of a watched ghost (2026-12-27, after Retro Rewind's Ghost/ReplaySpeed.cpp): 0.25x, 0.5x, 1x and 2x, with L and R (Nunchuk C and Z, Wii Wheel D-Pad:
its 1 and 2 change the ghost that is watched). Slower: the race only goes on in every 4th or 2nd frame, and in the ones between everything is as while it is paused, except the pages. Faster: two
steps in a frame. The ghosts' inputs are read once for every step, so they drive as always*/
namespace Pulsar {

enum Speed { SPEED_QUARTER, SPEED_HALF, SPEED_NORMAL, SPEED_DOUBLE, SPEED_COUNT };
static u32 speed = SPEED_NORMAL;
static u32 frame = 0;
static u32 steps = 1;
static u8 isStepSkipped = false;
static bool isSecondStep = false;
static u16 lastButtons = 0;
static u32 shownFrames = 0; //how much longer 1x is shown

bool IsReplay() {
    const SectionId sectionId = SectionMgr::sInstance->curSection->sectionId;
    return sectionId >= SECTION_WATCH_GHOST_FROM_CHANNEL && sectionId <= SECTION_WATCH_GHOST_FROM_MENU;
}

static bool IsReplayRacing() {
    const Raceinfo* raceinfo = Raceinfo::sInstance;
    return raceinfo != nullptr && IsReplay() && raceinfo->stage == RACESTAGE_RACE;
}

static bool IsMenuUp() { //the replay goes on behind it
    const Page* page = SectionMgr::sInstance->curSection->GetTopLayerPage();
    return page == nullptr || page->pageId == PAGE_GHOST_REPLAY_PAUSE_MENU;
}

static bool IsRealController(const Input::Controller* controller) {
    if(controller == nullptr) return false;
    switch(controller->GetType()) {
        case GCN: case CLASSIC: case NUNCHUCK: case WHEEL: return true;
    }
    return false;
}

const Input::Controller* GetPlayersController() {
    const Input::RealControllerHolder* holder = SectionMgr::sInstance->pad.padInfos[0].controllerHolder;
    if(holder == nullptr) return nullptr;
    if(!IsReplay() && IsRealController(holder->curController)) return holder->curController;
    if(IsRealController(holder->prevController)) return holder->prevController;
    return IsRealController(holder->curController) ? holder->curController : static_cast<const Input::Controller*>(nullptr);
}

static void ReadSpeedButtons() {
    const Input::Controller* controller = GetPlayersController();
    if(controller == nullptr) return;
    u16 slower = 0;
    u16 faster = 0;
    switch(controller->GetType()) {
        case GCN: slower = PAD::PAD_BUTTON_L; faster = PAD::PAD_BUTTON_R; break;
        case CLASSIC: slower = WPAD::WPAD_CL_TRIGGER_L; faster = WPAD::WPAD_CL_TRIGGER_R; break;
        case NUNCHUCK: slower = WPAD::WPAD_BUTTON_C; faster = WPAD::WPAD_BUTTON_Z; break;
        case WHEEL: slower = WPAD::WPAD_BUTTON_UP; faster = WPAD::WPAD_BUTTON_DOWN; break; //held sideways: left and right
    }
    const u16 buttons = controller->uiinputState.rawButtons;
    const u16 pressed = buttons & ~lastButtons;
    lastButtons = buttons;
    u32 wanted = speed;
    if((pressed & slower) != 0 && speed > SPEED_QUARTER) --wanted;
    else if((pressed & faster) != 0 && speed + 1 < SPEED_COUNT) ++wanted;
    if(wanted == speed) return;
    speed = wanted;
    frame = 0;
    shownFrames = 60;
}

//Input::Manager::Update asks for the controllers' new states here, the ghosts' only while the race isn't paused: once a frame, before the race's step
static void UpdateControllers(Input::Manager* manager, u8 isPaused) {
    if(!isSecondStep) {
        steps = 1;
        if(!IsReplayRacing()) {
            if(!isPaused) speed = SPEED_NORMAL; //not in a pause: it goes on as it was
            lastButtons = 0xffff;
        }
        else if(!isPaused) {
            if(IsMenuUp()) lastButtons = 0xffff; //its own buttons
            else ReadSpeedButtons();
            if(speed == SPEED_QUARTER) steps = frame % 4 == 0 ? 1 : 0;
            else if(speed == SPEED_HALF) steps = frame % 2 == 0 ? 1 : 0;
            else if(speed == SPEED_DOUBLE) steps = 2;
            ++frame;
        }
        isStepSkipped = steps == 0;
    }
    manager->UpdateControllers(isPaused || steps == 0);
}
kmCall(0x80523928, UpdateControllers);

//RaceScene::OnCalc: lbz r0, 0x2540(r3), is the race paused
asmFunc GetIsPaused() {
    ASM(
        nofralloc;
    lis r12, isStepSkipped@ha;
    lbz r12, isStepSkipped@l(r12);
    lbz r0, 0x2540(r3);
    or r0, r0, r12;
    blr;
        )
}
kmCall(0x80554e78, GetIsPaused);

void StepRace() { //RaceScene::UpdateRaceInstances; a skipped step doesn't come here
    RaceScene::UpdateRaceInstances();
    if(steps < 2) return;
    isSecondStep = true;
    Input::Manager::sInstance->Update();
    isSecondStep = false;
    RaceScene::UpdateRaceInstances();
}

static void UpdateCameras() {
    CameraLink::UpdateAllCameras();
    if(steps > 1) CameraLink::UpdateAllCameras(); //twice as fast
}
kmCall(0x8051b60c, UpdateCameras); //GameScene::calc, two ways
kmCall(0x8051b5f0, UpdateCameras);

static void ResetReplaySpeed() {
    speed = SPEED_NORMAL;
    frame = 0;
    steps = 1;
    isStepSkipped = false;
    shownFrames = 0;
    lastButtons = 0xffff;
}
static RaceLoadHook resetReplaySpeedHook(ResetReplaySpeed);

namespace UI {

//the speed, while it isn't 1x and for a second after it became that: at the bottom, under the kart, as the live gap (where the user marked it)
class CtrlRaceReplaySpeed : public CtrlRaceBase {
public:
    static u32 Count() { return IsReplay() && HasRaceControl("PULLiveGap") ? 1 : 0; }
    static void Create(Page& page, u32 index, u32) {
        CtrlRaceReplaySpeed* label = new(CtrlRaceReplaySpeed);
        page.AddControl(index, *label, 0);
        label->hudSlotId = 0;
        TextBoxChars chars(16);
        ControlLoader loader(label);
        loader.Load(UI::raceFolder, "PULLiveGap", "ReplaySpeed", nullptr);
        if(HasLiveGap()) { //a replay with more than one ghost: beside it
            label->positionAndscale[0].position.x = 95.0f;
            label->CalcPositions();
        }
        label->text = label->layout.GetPaneByName("number");
        label->text->alpha = 255;
        label->text->flag &= ~1;
        label->shown = SPEED_COUNT;
        GX::ColorS10& color = label->text->material->tevColours[1];
        color.r = color.g = color.b = color.a = 255;
    }
    void OnUpdate() override {
        this->UpdatePausePosition();
        if(shownFrames != 0) --shownFrames;
        const bool isShown = speed != SPEED_NORMAL || shownFrames != 0;
        this->text->flag = isShown ? this->text->flag | 1 : this->text->flag & ~1;
        if(!isShown || this->shown == speed) return;
        this->shown = speed;
        this->SetMessage(BMG_REPLAY_SPEED + speed);
    }

private:
    nw4r::lyt::Pane* text;
    u32 shown;
};
static CustomCtrlBuilder replaySpeedBuilder(CtrlRaceReplaySpeed::Count, CtrlRaceReplaySpeed::Create);

bool HasReplayHint(const Pages::RaceMenu& page) { return page.pageId == PAGE_GHOST_REPLAY_PAUSE_MENU && HasRaceControl("PULReplayHint"); }

void AddReplayHint(Pages::RaceMenu& page, u32 index) {
    LayoutUIControl* hint = new LayoutUIControl;
    page.AddControl(index, *hint, 0);
    TextBoxChars chars(40);
    ControlLoader loader(hint);
    loader.Load(UI::raceFolder, "PULReplayHint", "PULReplayHint", nullptr);
    u32 controller = 0;
    const Input::Controller* player = GetPlayersController();
    if(player != nullptr) switch(player->GetType()) {
        case CLASSIC: controller = 1; break;
        case NUNCHUCK: controller = 2; break;
        case WHEEL: controller = 3; break;
    }
    hint->SetMessage(BMG_REPLAY_HINT + controller);
}

}//namespace UI
}//namespace Pulsar
