#include <MarioKartWii/Race/Raceinfo/Raceinfo.hpp>
#include <MarioKartWii/Scene/GameScene.hpp>
#include <core/rvl/PAD.hpp>
#include <core/rvl/WPAD.hpp>
#include <Extensions/SP/SaveStateManager.hpp>
#include <IO/SpareMemory.hpp>

/*Rewind (2026-12-27), in the time trials whose pause menu has Save States & Item Wheel switched on: the last 20 seconds are kept as save states, and as long
as the button is held the kart goes back over them, about three times as fast as it came. Let go, and the run goes on from there. Such a run saves nothing
(SetRunUsed), as with a state that was loaded. The race's clock runs on, as it does for the save states*/
namespace Pulsar {
namespace SP {

static const u32 framesPerState = 8; //two of them are this far apart
static const u32 stateCount = 150; //20 s
static const u32 framesPerStep = 3; //how long each is shown on the way back
static const u32 wheelTapFrames = 20; //a Wii Wheel's - for less: the item wheel's

static const u32 statesSize = sizeof(KartSaveState) * stateCount; //130 KB

//They lie in the memory that only the game's start needs (IO/SpareMemory.cpp), from the first time the switch is on, and stay. The native version (WiiCompiled)
//has no such memory: there each time trial takes it from its own when it is loaded (PrepareRewind)
static KartSaveState* states = nullptr; //a ring of stateCount
static bool isStatesForGood = false;
static u32 newest = 0;
static u32 count = 0; //0: nothing kept
static u32 frames = 0; //since the newest one was kept, or shown
static u32 heldFrames = 0;
static bool isRewinding = false;

void ResetRewind() {
    count = 0;
    frames = 0;
    heldFrames = 0;
    isRewinding = false;
}

void PrepareRewind() {
    ResetRewind();
    if(isStatesForGood) return;
    states = nullptr; //the last race's memory is gone
    if(!IsActive() || GetSpareHeap(statesSize, nullptr) != nullptr) return;
    const GameScene* scene = GameScene::GetCurrent();
    if(scene == nullptr) return;
    EGG::ExpHeap* heap = scene->structsHeaps.heaps[1]; //in MEM2, where a time trial has more than 10 MB left
    if(heap != nullptr && heap->getAllocatableSize(0x20) >= statesSize) states = EGG::Heap::alloc<KartSaveState>(statesSize, 0x20, heap);
}

static u16 GetButton(ControllerType type) { //the first two look back too, where the game has another button for that as well
    switch(type) {
        case GCN: return PAD::PAD_BUTTON_Z;
        case CLASSIC: return WPAD::WPAD_CL_TRIGGER_ZR;
        case NUNCHUCK: return WPAD::WPAD_BUTTON_MINUS;
        case WHEEL: return WPAD::WPAD_BUTTON_MINUS;
    }
    return 0;
}

static void Keep() {
    if(IsKartRespawning()) return;
    if(count != 0 && ++frames < framesPerState) return;
    const u32 next = count == 0 ? 0 : (newest + 1) % stateCount;
    if(!SaveStateManager::SaveTo(states[next])) return;
    newest = next;
    if(count < stateCount) ++count;
    frames = 0;
}

static void GoBack() {
    if(count == 0 || IsKartRespawning()) return;
    if(!isRewinding) {
        isRewinding = true;
        frames = 0;
    }
    else if(++frames >= framesPerStep) {
        frames = 0;
        if(count > 1) { //the oldest one stays: it's where the kart waits
            newest = (newest + stateCount - 1) % stateCount;
            --count;
        }
    }
    if(SaveStateManager::LoadFrom(states[newest])) SetRunUsed();
}

bool UpdateRewind(ControllerType type, u16 buttons, u16& actions) {
    if(states == nullptr) {
        EGG::Heap* heap = GetSpareHeap(statesSize, nullptr);
        if(heap != nullptr) states = EGG::Heap::alloc<KartSaveState>(statesSize, 0x20, heap); //else no rewind
        isStatesForGood = states != nullptr;
        ResetRewind();
    }
    const u16 button = GetButton(type);
    const bool isHeld = button != 0 && (buttons & button) != 0;
    const bool isTap = !isHeld && heldFrames != 0 && heldFrames < wheelTapFrames;
    if(isHeld) ++heldFrames;
    else heldFrames = 0;
    if(states == nullptr) return isTap;
    if(isHeld && (type != WHEEL || heldFrames >= wheelTapFrames)) {
        actions &= ~0x20; //no look back
        GoBack();
        return false;
    }
    if(isRewinding) {
        isRewinding = false;
        frames = 0;
    }
    Keep();
    return isTap;
}

}//namespace SP
}//namespace Pulsar
