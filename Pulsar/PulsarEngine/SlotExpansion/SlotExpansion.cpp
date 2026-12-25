
#include <MarioKartWii/UI/Page/Menu/CupSelect.hpp>
#include <MarioKartWii/UI/Page/Menu/CourseSelect.hpp>
#include <MarioKartWii/UI/Page/Other/Votes.hpp>
#include <MarioKartWii/GlobalFunctions.hpp>
#include <MarioKartWii/Archive/ArchiveMgr.hpp>
#include <MarioKartWii/Race/Racedata.hpp>
#include <SlotExpansion/CupsConfig.hpp>
#include <SlotExpansion/BattleArenas.hpp>
#include <SlotExpansion/UI/ExpCupSelect.hpp>

namespace Pulsar {

//TrackSlot
//Patches course buttons IDs so that it goes vertical than horizontal rather than the opposite
kmWrite32(0x807e525c, 0x937403CC); //Course buttons ids

//CourseId of 1st button is 4*CupID due to reordering
kmWrite32(0x8084182c, 0x5400103A);
kmWrite32(0x80841830, 0x60000000);

//CourseSelect::LoadNextPage patch mentioned above
int UpdateSlot(const Pages::CourseSelect* page, const CtrlMenuCourseSelectCourse* control, const PushButton* button) {
    CupsConfig* cupsConfig = CupsConfig::sInstance;
    cupsConfig->SaveSelectedCourse(*button);
    return cupsConfig->GetCorrectTrackSlot();
}

asmFunc UpdateSlotWrapper() {
    ASM(
        nofralloc;
    mflr r31;
    bl UpdateSlot;
    mtlr r31;
    mr r31, r3;
    blr;
        )
}
kmCall(0x80840858, UpdateSlotWrapper);

void SetVotedTrack(Pages::Vote* vote) { //cast because we actually want to transmit a pulsarId
    CupsConfig* config = CupsConfig::sInstance;
    PulsarId id = config->GetSelected();
    vote->SetVotedCourseId(static_cast<CourseId>(id));
}
kmCall(0x8084099c, SetVotedTrack);

//CtrlMenuCupSelectCup::OnCupButtonClick patch that updates lastSelectCup so that the game remembers it in btw races
void UpdateLastSelCup(Pages::CupSelect* page, CtrlMenuCupSelectCup& cups, PushButton& button, u32 hudSlotId) {
    CupsConfig* cupsConfig = CupsConfig::sInstance;
    if (button.buttonId != cupsConfig->lastSelectedCup) {
        cupsConfig->lastSelectedCup = static_cast<PulsarCupId>(button.buttonId);
        cupsConfig->SetSelected(cupsConfig->ConvertTrack_PulsarCupToTrack(cupsConfig->lastSelectedCup, 0));
    }
    for (u32 i = 0; i < CupsConfig::cupButtonCount; ++i) { //the game's 8 and the 2 ExpCupSelect adds
        if (&UI::ExpCupSelect::GetCupButton(cups, i) == &button) cupsConfig->lastSelectedCupButtonIdx = i;
    }
    page->LoadNextPage(cups, button, hudSlotId);
    Racedata::sInstance->menusScenario.settings.cupId = cupsConfig->lastSelectedCup % 8;
}
kmCall(0x807e5da8, UpdateLastSelCup);



//Loads correct file
static void FormatTrackPath(char* path, u32 length, const char* format, const char* fileName) {
    const CupsConfig* cupsConfig = CupsConfig::sInstance;
    const PulsarId pulsarId = cupsConfig->GetWinning(); //fileName already set through racedata's courseId, which has been set to slot before
    if (IsBattle() || CupsConfig::IsReg(pulsarId)) snprintf(path, 0x80, format, fileName);
    else {

        const u8 variantIdx = cupsConfig->GetCurVariantIdx();
        const char* format;
        if (variantIdx == 0) format = "Race/Course/%d";
        else format = "Race/Course/%d_%d";

        snprintf(path, 0x80, format, CupsConfig::ConvertTrack_PulsarIdToRealId(pulsarId), variantIdx);
    }
}
kmCall(0x80541bc4, FormatTrackPath); //the online vote's early load (AsyncCourseArchiveLoader), which the race doesn't reuse (0x805407d4)

//The race's own load (ArchiveMgr::LoadCourseArchive, right after Racedata::InitRace): a custom battle arena has its own file, the
//same for one screen and for split screen (the game asks for <name>_d first there), where the game would load its slot's
static void FormatRaceTrackPath(char* path, u32 length, const char* format, const char* fileName) {
    const BattleArenas::Arena* arena = BattleArenas::GetCurrent();
    if (arena != nullptr) snprintf(path, 0x80, "Race/Course/%s", arena->name);
    else FormatTrackPath(path, length, format, fileName);
}
kmCall(0x80540820, FormatRaceTrackPath);
kmCall(0x80540870, FormatRaceTrackPath);
kmWrite32(0x80531fbc, 0x38800000); //fix incorrect courseId array read
kmWrite32(0x805407d4, 0x48000020); //prevent reuse of szs if same courseId

//A Grand Prix always has 4 races: a cup with fewer tracks gets random ones of the layout for the others. Picked when the first race is set
//up, as the game can set the same race up again (its intro, then itself)
static PulsarId gpTracks[4];

static void PickGPTracks(const CupsConfig& cupsConfig) {
    for (int i = 0; i < 4; ++i) {
        gpTracks[i] = cupsConfig.ConvertTrack_PulsarCupToTrack(cupsConfig.lastSelectedCup, i);
        if (gpTracks[i] != PULSARID_NONE) continue;
        bool isRepeat = true;
        for (int tries = 0; isRepeat && tries < 50; ++tries) { //not forever: a small pack can be out of other tracks
            gpTracks[i] = cupsConfig.RandomizeShownTrack();
            isRepeat = false;
            for (int j = 0; j < i; ++j) if (gpTracks[j] == gpTracks[i]) isRepeat = true;
        }
    }
}

//Fixes GP since it usually uses racedata's courseId which only holds the slot
RacedataScenario* UseCorrectCourse(RacedataScenario* scenario) {
    CupsConfig* cupsConfig = CupsConfig::sInstance;

    const u32 race = scenario->settings.raceNumber;
    if (race == 0) PickGPTracks(*cupsConfig);
    PulsarId id = cupsConfig->ConvertTrack_PulsarCupToTrack(cupsConfig->lastSelectedCup, race);
    if (id == PULSARID_NONE) id = gpTracks[race % 4];
    cupsConfig->SetWinning(id);
    scenario->settings.courseId = cupsConfig->GetCorrectTrackSlot();
    return scenario;
};
kmWrite32(0x8052f220, 0x60000000);

//Wrapper around function above
asmFunc UseCorrectCourseWrapper() {
    ASM(
        nofralloc;
    mflr r0;
    stw r0, 0x8(sp);
    bl UseCorrectCourse;
    lwz r0, 0x8(sp);
    mtlr r0;
    blr;
        )
}
kmBranch(0x8052f224, UseCorrectCourseWrapper);
kmPatchExitPoint(UseCorrectCourseWrapper, 0x8052f228);

//Badly written, but does the job even though it can in theory hang forever, as unlikely as it is
static void VSRaceRandomFix(SectionParams* params) { //properly randomizes tracks and sets the first one
    params->vsRaceLimit = 32;
    CupsConfig* cupsConfig = CupsConfig::sInstance;
    Random random;
    PulsarId id;
    bool isRepeat;
    //the tracks the layout shows (Retros Only, CTs Only, Custom: theirs). No repeat among the last picks, as many as there are other tracks: with
    //fewer than 32 tracks, checking all 32 would never end
    const s32 noRepeatCount = static_cast<s32>(cupsConfig->GetShownDifferentTrackCount()) - 1;
    for (int i = 0; i < 32; ++i) {
        do {
            id = cupsConfig->RandomizeShownTrack();
            isRepeat = false;
            for (int j = i - noRepeatCount < 0 ? 0 : i - noRepeatCount; j < i; ++j) {
                if (params->vsTracks[j] == id) {
                    isRepeat = true;
                    break;
                }
            }
        } while (isRepeat);
        params->vsTracks[i] = static_cast<CourseId>(id);
    }

    cupsConfig->SetWinning(static_cast<PulsarId>(params->vsTracks[0]));
    Racedata::sInstance->menusScenario.settings.courseId = cupsConfig->GetCorrectTrackSlot();
};
kmBranch(0x805e32ec, VSRaceRandomFix);
kmWrite32(0x8084e5e4, 0x60000000); //nop racedata courseId store since it's done in the function

//Same as GP, racedata only ever has courseId
static void VSRaceOrderedFix(SectionParams* params) {
    register const Pages::CourseSelect* course;
    asm(mr course, r29;);
    u32 rowIdx = 0;
    for (int i = 0; i < 4; ++i) {
        const CourseButton& cur = course->CtrlMenuCourseSelectCourse.courseButtons[i];
        if (cur.IsSelected()) {
            rowIdx = i;
            break;
        }
    }
    params->vsRaceLimit = 32;
    const CupsConfig* cupsConfig = CupsConfig::sInstance;
    //const PulsarId initial = cupsConfig->winningCourse;
    PulsarCupId cupId = cupsConfig->lastSelectedCup;
    u32 idx = 0;
    while (idx < 32) {
        const PulsarId id = cupsConfig->ConvertTrack_PulsarCupToTrack(cupId, rowIdx);
        if (id != PULSARID_NONE) { //a cup's empty places are skipped
            params->vsTracks[idx] = static_cast<CourseId>(id);
            ++idx;
        }
        ++rowIdx;
        if (rowIdx == 4) {
            cupId = cupsConfig->GetNextCupId(cupId, 1);
            rowIdx = 0;
        }
    }
};
kmCall(0x80840a24, VSRaceOrderedFix);

CourseId VSNextTrackFix(PulsarId pulsarId) {//properly sets the next track
    CupsConfig* cupsConfig = CupsConfig::sInstance;
    cupsConfig->SetWinning(pulsarId);
    return cupsConfig->GetCorrectTrackSlot();
}
kmBranch(0x808606cc, VSNextTrackFix);

//The title screen's demo race (Pages::Title::PrepareDemo): the game picks one of its 32 courses for it, but the file loaded is the last chosen
//track's (FormatTrackPath), so the track raced on any slot. It gets its own: objects that only work on theirs crashed the game (the ships of SNES
//Koopa Beach 2). Without a track of the pack as the last one, the file is the picked course's and nothing changes
static void LoadDemoCourse(ArchiveMgr* root, CourseId course) {
    const CupsConfig* cupsConfig = CupsConfig::sInstance;
    if (!CupsConfig::IsReg(cupsConfig->GetWinning())) {
        course = cupsConfig->GetCorrectTrackSlot();
        Racedata::sInstance->menusScenario.settings.courseId = course;
    }
    root->RequestLoadCourseAsync(course);
}
kmCall(0x8063b2b8, LoadDemoCourse);

//The award ceremony's course
kmWrite32(0x8085a944, 0x48000018);
static void DemoFix(register Racedata* raceData) {
    register CourseId id;
    asm(mr id, r0;);
    asm(stw r0, 0x1758 (raceData););
    CupsConfig::sInstance->SetWinning(static_cast<PulsarId>(id));
}
kmCall(0x8085a95c, DemoFix);

}//namespace Pulsar