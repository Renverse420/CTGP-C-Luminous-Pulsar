#include <core/nw4r/math/Triangular.hpp>
#include <core/rvl/PAD.hpp>
#include <core/rvl/WPAD.hpp>
#include <core/rvl/kpad.hpp>
#include <MarioKartWii/3D/Camera/CameraMgr.hpp>
#include <MarioKartWii/3D/Camera/RaceCamera.hpp>
#include <MarioKartWii/Input/Controller.hpp>
#include <MarioKartWii/Input/ControllerHolder.hpp>
#include <MarioKartWii/Race/Racedata.hpp>
#include <MarioKartWii/UI/Layout/ControlLoader.hpp>
#include <MarioKartWii/UI/Page/RaceMenu/RaceMenu.hpp>
#include <MarioKartWii/UI/Section/SectionMgr.hpp>
#include <Ghost/ReplaySpeed.hpp>
#include <PulsarSystem.hpp>
#include <Race/PhotoMode.hpp>
#include <UI/CtrlRaceBase/CustomCtrlRaceBase.hpp>
#include <UI/UI.hpp>

/*Photo mode (2026-12-27): nothing but the race on the screen, and a camera the player flies. From the pause menu of an offline race with one player, and in a
ghost replay also while it runs (with the replay speed: Ghost/ReplaySpeed.cpp). The game moves its cameras even while the race is paused, only that they do
nothing then: what they left is written over right after. The menu pages wait as long as it lasts, so they see none of its buttons.
    GameCube Z, Classic ZR, Wii Remote -      photo mode on and off; B leaves it too
    the stick (Wii Wheel: 2 and 1)            forward, back and to the sides
    C stick, right stick or D-Pad             looks around
    L and R (Nunchuk C and Z, Wii Wheel A)    down and up
    D-Pad up and down, Nunchuk: 1 and 2       closer and farther (the zoom), where the D-Pad doesn't look around
    A held                                    three times as fast*/
extern "C" {
    void RaceUIScreenDraw2nd(); //the two functions' second instructions
    void RaceUIOrthoDraw2nd();
}

namespace Pulsar {
namespace Race {

static const float maxPitch = 60.0f; //256 is a full turn, 64 straight up
static const float turnSpeed = 1.6f; //a frame
static const float moveSpeed = 45.0f; //a kart at full speed goes about 80
static const float minFov = 8.0f;
static const float maxFov = 100.0f;

struct Pad {
    float side; //right
    float ahead;
    float turn; //right
    float look; //up
    float rise;
    float zoom; //1: closer
    bool isFast;
    bool isSwitch; //the button that turns photo mode on and off
    bool isBack;
};

static u8 isPhotoMode = false;
static bool isLeaving = false; //until every button is up again: the pause menu behind it must not take them
static bool wasSwitch = true;
static Vec3 position;
static float yaw; //0: along z, 64: along x
static float pitch;
static float fov;
static struct { Vec3 position; Vec3 target; Vec3 up; float fov; float cotangent; } before; //what the game's camera had

bool IsPhotoMode() { return isPhotoMode; }

static float ToStick(float value) { //without a stick's middle, where it never quite rests
    const float size = value < 0.0f ? -value : value;
    if(size < 0.15f) return 0.0f;
    const float moved = size > 1.0f ? 1.0f : (size - 0.15f) / 0.85f;
    return value < 0.0f ? -moved : moved;
}
static float ToAxis(u32 buttons, u32 more, u32 less) { return ((buttons & more) != 0 ? 1.0f : 0.0f) - ((buttons & less) != 0 ? 1.0f : 0.0f); }

static bool ReadPad(Pad& pad) {
    const Input::Controller* controller = GetPlayersController();
    if(controller == nullptr) return false;
    memset(&pad, 0, sizeof(Pad));
    const ControllerType type = controller->GetType();
    if(type == GCN) {
        //in a replay at 2x the pads are read twice in a frame, and the second time they have no news (PAD_ERR_TRANSFER): as they were, then
        static PAD::Status status;
        const PAD::Status& now = static_cast<const Input::GCNController*>(controller)->padStatus;
        if(now.error == 0) status = now;
        else if(now.error != -3 || status.error != 0) return false;
        pad.side = ToStick(status.stickX / 70.0f);
        pad.ahead = ToStick(status.stickY / 70.0f);
        pad.turn = ToStick(status.cStickX / 60.0f);
        pad.look = ToStick(status.cStickY / 60.0f);
        pad.rise = ToAxis(status.buttons, PAD::PAD_BUTTON_R, PAD::PAD_BUTTON_L);
        pad.zoom = ToAxis(status.buttons, PAD::PAD_BUTTON_UP, PAD::PAD_BUTTON_DOWN);
        pad.isFast = (status.buttons & PAD::PAD_BUTTON_A) != 0;
        pad.isSwitch = (status.buttons & PAD::PAD_BUTTON_Z) != 0;
        pad.isBack = (status.buttons & PAD::PAD_BUTTON_B) != 0;
        return true;
    }
    const KPAD::Status& status = static_cast<const Input::WiiController*>(controller)->kpadStatus[0];
    if(type == CLASSIC) {
        const u32 buttons = static_cast<const Input::WiiController*>(controller)->clButtons;
        pad.side = ToStick(status.extStatus.cl.stickL.x);
        pad.ahead = ToStick(status.extStatus.cl.stickL.z);
        pad.turn = ToStick(status.extStatus.cl.stickR.x);
        pad.look = ToStick(status.extStatus.cl.stickR.z);
        pad.rise = ToAxis(buttons, WPAD::WPAD_CL_TRIGGER_R, WPAD::WPAD_CL_TRIGGER_L);
        pad.zoom = ToAxis(buttons, WPAD::WPAD_CL_BUTTON_UP, WPAD::WPAD_CL_BUTTON_DOWN);
        pad.isFast = (buttons & WPAD::WPAD_CL_BUTTON_A) != 0;
        pad.isSwitch = (buttons & WPAD::WPAD_CL_TRIGGER_ZR) != 0;
        pad.isBack = (buttons & WPAD::WPAD_CL_BUTTON_B) != 0;
        return true;
    }
    const u32 buttons = status.hold;
    pad.isSwitch = (buttons & WPAD::WPAD_BUTTON_MINUS) != 0;
    pad.isBack = (buttons & WPAD::WPAD_BUTTON_B) != 0;
    if(type == NUNCHUCK) {
        pad.side = ToStick(status.extStatus.fs.stick.x);
        pad.ahead = ToStick(status.extStatus.fs.stick.z);
        pad.turn = ToAxis(buttons, WPAD::WPAD_BUTTON_RIGHT, WPAD::WPAD_BUTTON_LEFT);
        pad.look = ToAxis(buttons, WPAD::WPAD_BUTTON_UP, WPAD::WPAD_BUTTON_DOWN);
        pad.rise = ToAxis(buttons, WPAD::WPAD_BUTTON_Z, WPAD::WPAD_BUTTON_C);
        pad.zoom = ToAxis(buttons, WPAD::WPAD_BUTTON_1, WPAD::WPAD_BUTTON_2);
        pad.isFast = (buttons & WPAD::WPAD_BUTTON_A) != 0;
        return true;
    }
    pad.ahead = ToAxis(buttons, WPAD::WPAD_BUTTON_2, WPAD::WPAD_BUTTON_1);
    pad.turn = ToAxis(buttons, WPAD::WPAD_BUTTON_DOWN, WPAD::WPAD_BUTTON_UP); //held sideways
    pad.look = ToAxis(buttons, WPAD::WPAD_BUTTON_RIGHT, WPAD::WPAD_BUTTON_LEFT);
    pad.rise = ToAxis(buttons, WPAD::WPAD_BUTTON_A, 0);
    return true;
}

static bool IsAnyDown(const Pad& pad) {
    return pad.isSwitch || pad.isBack || pad.isFast || pad.rise != 0.0f || pad.zoom != 0.0f;
}

static RaceCamera* GetCamera() {
    const RaceCameraMgr* mgr = RaceCameraMgr::sInstance;
    if(mgr == nullptr || mgr->sortedCameras == nullptr || mgr->cameraCount == 0) return nullptr;
    return mgr->sortedCameras[0];
}

static bool HasPhotoMode() { //an offline race with one player, or a replay
    const SectionMgr* mgr = SectionMgr::sInstance;
    if(mgr == nullptr || mgr->curSection == nullptr) return false;
    const SectionId sectionId = mgr->curSection->sectionId;
    return sectionId >= SECTION_GP && sectionId <= SECTION_WATCH_GHOST_FROM_MENU && Racedata::sInstance->racesScenario.localPlayerCount < 2;
}

bool IsPauseMenuUp() {
    const Page* page = SectionMgr::sInstance->curSection->GetTopLayerPage();
    if(page != nullptr) switch(page->pageId) {
        case PAGE_GP_PAUSE_MENU:
        case PAGE_TT_PAUSE_MENU:
        case PAGE_VS_RACE_PAUSE_MENU:
        case PAGE_BATTLE_PAUSE_MENU:
        case PAGE_GHOST_RACE_PAUSE_MENU: //a ghost from the Mario Kart Channel
        case PAGE_GHOST_REPLAY_PAUSE_MENU:
            return true;
    }
    return false;
}

static bool CanStart() {
    if(!HasPhotoMode() || GetCamera() == nullptr || SectionMgr::sInstance->nextSectionId != SECTION_NONE) return false;
    return IsPauseMenuUp() ? SectionMgr::sInstance->curSection->GetTopLayerPage()->currentState == STATE_ACTIVE : IsReplayRunning();
}

static void Start() {
    const RaceCamera& camera = *GetCamera();
    before.position = reinterpret_cast<const Vec3&>(camera.position);
    before.target = reinterpret_cast<const Vec3&>(camera.targetPosition);
    before.up = reinterpret_cast<const Vec3&>(camera.targetDir);
    before.fov = camera.screen.fovy;
    before.cotangent = camera.screen.tanFovy; //of half the angle, 1 / the tangent
    position = before.position;
    const float x = before.target.x - position.x;
    const float y = before.target.y - position.y;
    const float z = before.target.z - position.z;
    yaw = nw4r::math::Atan2FIdx(x, z);
    pitch = nw4r::math::Atan2FIdx(y, x * nw4r::math::SinFIdx(yaw) + z * nw4r::math::CosFIdx(yaw));
    fov = before.fov;
    isPhotoMode = true;
    isLeaving = false;
}

static void SetCamera(const Vec3& at, const Vec3& target, const Vec3& up, float angle, float cotangent) {
    RaceCamera* camera = GetCamera();
    if(camera == nullptr) return;
    reinterpret_cast<Vec3&>(camera->position) = at;
    reinterpret_cast<Vec3&>(camera->targetPosition) = target;
    reinterpret_cast<Vec3&>(camera->targetDir) = up;
    camera->DoUpdateMatrix(); //what is drawn with
    camera->screen.fovy = angle;
    camera->screen.tanFovy = cotangent;
}

static void Stop() {
    isPhotoMode = false;
    isLeaving = true;
    SetCamera(before.position, before.target, before.up, before.fov, before.cotangent); //while the race is paused nothing else does it
}

static void Fly(const Pad& pad) {
    const float mirror = (Racedata::sInstance->racesScenario.settings.modeFlags & 1) != 0 ? -1.0f : 1.0f; //the picture is turned around
    const float zoom = fov / before.fov; //closer: slower
    yaw -= pad.turn * mirror * turnSpeed * zoom;
    pitch += pad.look * turnSpeed * zoom;
    if(pitch > maxPitch) pitch = maxPitch;
    if(pitch < -maxPitch) pitch = -maxPitch;
    fov -= pad.zoom * fov * 0.02f;
    if(fov < minFov) fov = minFov;
    if(fov > maxFov) fov = maxFov;
    const float speed = pad.isFast ? 3.0f * moveSpeed : moveSpeed;
    const float sinYaw = nw4r::math::SinFIdx(yaw), cosYaw = nw4r::math::CosFIdx(yaw);
    const float sinPitch = nw4r::math::SinFIdx(pitch), cosPitch = nw4r::math::CosFIdx(pitch);
    const float side = pad.side * mirror;
    position.x += (sinYaw * cosPitch * pad.ahead - cosYaw * side) * speed;
    position.y += (sinPitch * pad.ahead + pad.rise) * speed;
    position.z += (cosYaw * cosPitch * pad.ahead + sinYaw * side) * speed;
}

//each frame of a race's scene, for SectionMgr::Update (every page): not while photo mode is on, or being left
static void UpdatePages(SectionMgr* mgr) {
    Pad pad;
    const bool isRead = HasPhotoMode() && ReadPad(pad);
    if(isPhotoMode) {
        if(!isRead || (pad.isSwitch && !wasSwitch) || pad.isBack || mgr->nextSectionId != SECTION_NONE) Stop();
        else Fly(pad);
        wasSwitch = isRead && pad.isSwitch;
        if(isPhotoMode) return;
    }
    if(isLeaving) {
        if(isRead && IsAnyDown(pad)) return;
        isLeaving = false;
    }
    else if(isRead && pad.isSwitch && !wasSwitch && CanStart()) {
        Start();
        wasSwitch = true;
        return;
    }
    wasSwitch = isRead && pad.isSwitch;
    mgr->Update();
}
kmCall(0x80554f20, UpdatePages);

static void ResetPhotoMode() {
    isPhotoMode = false;
    isLeaving = false;
    wasSwitch = true;
}
static RaceLoadHook resetPhotoModeHook(ResetPhotoMode);

static void UpdateCameras() {
    CameraLink::UpdateAllCameras();
    if(GetReplaySteps() > 1) CameraLink::UpdateAllCameras(); //twice as fast
    if(!isPhotoMode) return;
    Vec3 target;
    const float cosPitch = nw4r::math::CosFIdx(pitch);
    target.x = position.x + nw4r::math::SinFIdx(yaw) * cosPitch * 1000.0f;
    target.y = position.y + nw4r::math::SinFIdx(pitch) * 1000.0f;
    target.z = position.z + nw4r::math::CosFIdx(yaw) * cosPitch * 1000.0f;
    const float half = fov * (256.0f / 720.0f); //half of it, 256 for a full turn
    Vec3 up;
    up.x = 0.0f;
    up.y = 1.0f;
    up.z = 0.0f;
    SetCamera(position, target, up, fov, nw4r::math::CosFIdx(half) / nw4r::math::SinFIdx(half));
}
kmCall(0x8051b60c, UpdateCameras); //GameScene::calc, two ways
kmCall(0x8051b5f0, UpdateCameras);

//the two that draw the race's pages: nothing in photo mode. The first instruction is the game's own
asmFunc DrawScreenUI() {
    ASM(
        nofralloc;
    lis r12, isPhotoMode@ha;
    lbz r12, isPhotoMode@l(r12);
    cmpwi r12, 0;
    bnelr;
    stwu r1, -0x10(r1);
    b RaceUIScreenDraw2nd;
        )
}
kmBranch(0x805b41ac, DrawScreenUI); //RendererRaceUIScreen::Draw
asmFunc DrawOrthoUI() {
    ASM(
        nofralloc;
    lis r12, isPhotoMode@ha;
    lbz r12, isPhotoMode@l(r12);
    cmpwi r12, 0;
    bnelr;
    stwu r1, -0x10(r1);
    b RaceUIOrthoDraw2nd;
        )
}
kmBranch(0x805b42d8, DrawOrthoUI); //RendererRaceUIOrtho::Draw

bool HasPhotoHint(const Pages::RaceMenu& page) {
    return (page.IsPausePage() || page.pageId == PAGE_GHOST_REPLAY_PAUSE_MENU) && HasPhotoMode() && UI::HasRaceControl("PULPhotoHint");
}

LayoutUIControl* AddPhotoHint(Pages::RaceMenu& page, u32 index) {
    LayoutUIControl* hint = new LayoutUIControl;
    page.AddControl(index, *hint, 0);
    UI::TextBoxChars chars(40);
    ControlLoader loader(hint);
    const bool isReplay = IsReplay();
    loader.Load(UI::raceFolder, "PULPhotoHint", isReplay ? "PULReplayHint" : "PULPhotoHint", nullptr);
    u32 controller = 0;
    const Input::Controller* player = GetPlayersController();
    if(player != nullptr) switch(player->GetType()) {
        case CLASSIC: controller = 1; break;
        case NUNCHUCK: controller = 2; break;
        case WHEEL: controller = 3; break;
    }
    hint->SetMessage((isReplay ? UI::BMG_REPLAY_HINT : UI::BMG_PHOTO_HINT) + controller);
    return hint;
}

}//namespace Race
}//namespace Pulsar
