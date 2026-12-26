#include <MarioKartWii/UI/Section/SectionMgr.hpp>
#include <MarioKartWii/UI/Page/Menu/CupSelect.hpp>
#include <MarioKartWii/UI/Page/Menu/CourseSelect.hpp>
#include <MarioKartWii/UI/Page/Other/GhostSelect.hpp>
#include <MarioKartWii/UI/Page/Other/Votes.hpp>
#include <MarioKartWii/UI/Page/Other/SELECTStageMgr.hpp>
#include <MarioKartWii/RKNet/RKNetController.hpp>
#include <MarioKartWii/GlobalFunctions.hpp>
#include <MarioKartWii/Race/RaceInfo/RaceInfo.hpp>
#include <SlotExpansion/CupsConfig.hpp>
#include <SlotExpansion/BattleArenas.hpp>
#include <SlotExpansion/UI/ExpCupSelect.hpp>
#include <SlotExpansion/UI/ExpCourseSelect.hpp>
#include <SlotExpansion/UI/ExpansionUIMisc.hpp>
#include <Network/PacketExpansion.hpp>
#include <core/nw4r/lyt/TextBox.hpp>
#include <core/RK/RKSystem.hpp>

namespace Pulsar {
namespace UI {

static void BuildBlockedTrackName(wchar_t* dest, const wchar_t* src, u32 maxLen);

bool IsTrackBlocked(PulsarId id) {
    System* system = System::sInstance;
    if (!system || !system->IsContext(PULSAR_CT)) return false;

    const u32 blockingCount = system->GetInfo().GetTrackBlocking();
    PulsarId* arr = system->netMgr.lastTracks;
    if (blockingCount == 0 || arr == nullptr) return false;

    for (u32 i = 0; i < blockingCount; i++) {
        PulsarId cur = arr[i];

        if (cur == PULSARID_NONE || cur == 0xFFFF)
            continue;

        if (cur == id)
            return true;
    }
    return false;
}

// Change brctr names
kmWrite24(0x808a85ef, 'PUL'); //used by 807e5754

//The course select's cup strip shows the cup select's 10 cups (ExpCourseSelect): its Load makes 8 icons, room for 2 more...
static void InitCourseCupChildren(UIControl* strip, u32 count) {
    strip->InitControlGroup(count + CupsConfig::cupButtonCount - 8);
}
kmCall(0x807e44b0, InitCourseCupChildren);

static void LoadCtrlMenuCourseSelectCupBRCTR(ControlLoader& loader, const char* folderName, const char* ctrName,
                                             const char* variant, const char** animNames) {
    loader.Load(UI::buttonFolder, "PULrseSelectCup", variant, animNames);  // Move to button to avoid duplication of cup icon tpls
    //...which come right after its last icon, with the same animations, and all 10 are placed in the cup select's 5 columns
    UIControl* icon = loader.layoutUIControl;
    CtrlMenuCourseSelectCup* strip = static_cast<CtrlMenuCourseSelectCup*>(icon->parentGroup->parentControl);
    if (icon == &strip->cupIcons[7]) {
        static_cast<ExpCourseSelect*>(strip->parentGroup->GetParentPage<Pages::CourseSelect>())->AddExtraCupIcons(animNames);
    }
}
kmCall(0x807e4538, LoadCtrlMenuCourseSelectCupBRCTR);

static void LoadCorrectTrackListBox(ControlLoader& loader, const char* folder, const char* normalBrctr, const char* variant, const char** anims) {
    loader.Load(folder, "PULSelectNULL", variant, anims);
}
kmCall(0x807e5f24, LoadCorrectTrackListBox);

/*
    Variant names do not live next to the main track names. The pack creator writes them
    at BMG_TRACKS + VARIANT_TRACKS_BASE + (trackIdx << 4) + variantIdx, so a track can carry
    up to 15 variants without colliding with the next one.

    The BMG_TRACKS term matters: the creator emits these ids already offset by the track
    base (0x420000 for the first variant of track 0), exactly like it offsets plain track
    names by 0x20000. Leaving it out looks up an id the pack never wrote.

    A track that declares variants also gets a name for variant 0 in this block, which is
    the one to use; BMG_TRACKS + realId stays the "common" name shared by every variant and
    is what the cup listings ask for through useCommonName.
*/
int GetTrackVariantBMGId(PulsarId pulsarId, u8 variantIdx) {
    const u32 realId = CupsConfig::ConvertTrack_PulsarIdToRealId(pulsarId);
    if (CupsConfig::IsReg(pulsarId)) return realId >= 32 ? BattleArenas::GetNameBmgId(realId) : BMG_REGS + realId; //32: the first arena's place
    if (variantIdx == 8) variantIdx = 0;
    const CupsConfig* cupsConfig = CupsConfig::sInstance;
    if (cupsConfig == nullptr) return BMG_TRACKS + realId;
    if (variantIdx == 0 && cupsConfig->GetTrack(pulsarId).variantCount == 0) {
        return BMG_TRACKS + realId;
    }
    return BMG_TRACKS + VARIANT_TRACKS_BASE + (realId << 4) + static_cast<u32>(variantIdx);
}

int GetTrackAuthorBMGId(u32 trackBmgId) {
    if (trackBmgId < BMG_TRACKS) return BMG_NINTENDO;
    if (trackBmgId < BMG_TRACKS + VARIANT_TRACKS_BASE) return trackBmgId + BMG_AUTHORS - BMG_TRACKS;
    const u32 key = trackBmgId - (BMG_TRACKS + VARIANT_TRACKS_BASE); //(trackIdx << 4) + variantIdx
    if ((key & 0xF) == 0) return BMG_AUTHORS + (key >> 4); //the main version: the track's own author
    return VARIANT_AUTHORS + key;
}

/*
    Same as GetTrackBMGId(id, false), except the variant comes from the caller instead of
    from GetCurVariantIdx(). Online that matters: GetCurVariantIdx() is what *this* console
    picked, so using it for someone else's vote names the wrong variant.
*/
int GetTrackBMGIdForVariant(PulsarId pulsarId, u8 variantIdx) {
    const CupsConfig* cupsConfig = CupsConfig::sInstance;
    if (cupsConfig == nullptr) return BMG_TRACKS;
    if (CupsConfig::IsReg(pulsarId)) return GetTrackVariantBMGId(pulsarId, 0);

    const u8 variantCount = cupsConfig->GetTrack(pulsarId).variantCount;
    if (variantCount == 0) return GetTrackVariantBMGId(pulsarId, 0);

    // Out of range means the sender never told us; fall back to the common name rather
    // than naming a variant at random.
    if (variantIdx > variantCount) return BMG_TRACKS + CupsConfig::ConvertTrack_PulsarIdToRealId(pulsarId);
    return GetTrackVariantBMGId(pulsarId, variantIdx);
}

int GetTrackBMGId(PulsarId pulsarId, bool useCommonName) {
    const u32 realId = CupsConfig::ConvertTrack_PulsarIdToRealId(pulsarId);
    if (CupsConfig::IsReg(pulsarId)) return realId >= 32 ? BattleArenas::GetNameBmgId(realId) : BMG_REGS + realId;

    u8 variantIdx = 0;
    const CupsConfig* cupsConfig = CupsConfig::sInstance;
    if (cupsConfig != nullptr && cupsConfig->GetTrack(pulsarId).variantCount > 0) {
        // The cup strip and the course rows name the group, not whichever variant is loaded.
        if (useCommonName) return BMG_TRACKS + realId;
        /*
            GetCurVariantIdx() is what *this* console picked for the track it is about to
            play, so it only describes pulsarId when that is the winning track.
        */
        if (pulsarId == cupsConfig->GetWinning()) variantIdx = cupsConfig->GetCurVariantIdx();
    }
    return GetTrackVariantBMGId(pulsarId, variantIdx);
}

int GetTrackBMGByRowIdx(u32 cupTrackIdx) {
    const Pages::CupSelect* cup = SectionMgr::sInstance->curSection->Get<Pages::CupSelect>();
    PulsarCupId curCupId = cup ? 
        static_cast<PulsarCupId>(cup->ctrlMenuCupSelectCup.curCupID) :
        PULSARCUPID_FIRSTREG;

    PulsarId trackId = CupsConfig::sInstance->ConvertTrack_PulsarCupToTrack(curCupId, cupTrackIdx);
    if (trackId == PULSARID_NONE) return BMG_TEXT; //an empty place of the cup: SetCupPreviewTrackMessageImpl blanks it
    return GetTrackBMGId(trackId, true);
}

static wchar_t s_emptyName[1] = { L'\0' };
kmWrite32(0x807e6184, 0x7FA3EB78);
kmCall(0x807e6188, &GetTrackBMGByRowIdx);
kmWrite32(0x807e6088, 0x7F63DB78);
kmCall(0x807e608c, GetTrackBMGByRowIdx);

//The red "blocked" names' texts: the cup select's 4 tracks, the course select's 4 buttons, the vote's 12 players. One block in the second memory
//(System::AllocPermanent), made by System::Init: as static buffers (10 KB) they counted against what the mod may take at startup (2026-12-15)
static wchar_t (*s_blockedCupPreviewBuffer)[0x100] = nullptr; //4
static wchar_t (*s_blockedTrackNameBuffer)[0x100] = nullptr; //4
static wchar_t (*s_blockedVoteNameBuffer)[0x100] = nullptr; //12

void CreateBlockedNameBuffers() {
    wchar_t (*block)[0x100] = reinterpret_cast<wchar_t (*)[0x100]>(System::AllocPermanent(sizeof(wchar_t) * 0x100 * (4 + 4 + 12)));
    if(block == nullptr) return;
    s_blockedCupPreviewBuffer = block;
    s_blockedTrackNameBuffer = block + 4;
    s_blockedVoteNameBuffer = block + 8;
}

static void SetCupPreviewTrackMessageImpl(LayoutUIControl* control, u32 bmgId, const Text::Info* info, u32 trackIdx){
    const Pages::CupSelect* cup = SectionMgr::sInstance->curSection->Get<Pages::CupSelect>();
    PulsarCupId curCupId = cup ?
        static_cast<PulsarCupId>(cup->ctrlMenuCupSelectCup.curCupID) :
        PULSARCUPID_FIRSTREG;

    PulsarId trackId =
        CupsConfig::sInstance->ConvertTrack_PulsarCupToTrack(curCupId, trackIdx);

    if (trackId == PULSARID_NONE) { //an empty place of the cup: no name
        Text::Info emptyInfo;
        emptyInfo.strings[0] = s_emptyName;
        control->SetMessage(BMG_TEXT, &emptyInfo);
        return;
    }

    if (IsTrackBlocked(trackId)) {

    const wchar_t* originalText =
    CupsConfig::IsReg(trackId) ? GetCommonMsg(bmgId, control) : GetCustomMsg(bmgId);


        if (originalText != nullptr && s_blockedCupPreviewBuffer != nullptr) {
            BuildBlockedTrackName(s_blockedCupPreviewBuffer[trackIdx], originalText, 0x100);

            Text::Info blockedInfo;
            blockedInfo.strings[0] = s_blockedCupPreviewBuffer[trackIdx];
            control->SetMessage(BMG_TEXT, &blockedInfo);
            return;
        }
    }

    control->SetMessage(bmgId, info);
}

static void SetCupPreviewTrackMessage_R27(LayoutUIControl* control, u32 bmgId, const Text::Info* info) {
    register u32 trackIdx;
    asm(mr trackIdx, r27;);
    SetCupPreviewTrackMessageImpl(control, bmgId, info, trackIdx);
}
kmCall(0x807e609c, SetCupPreviewTrackMessage_R27);

static void SetCupPreviewTrackMessage_R29(LayoutUIControl* control, u32 bmgId, const Text::Info* info) {
    register u32 trackIdx;
    asm(mr trackIdx, r29;);
    SetCupPreviewTrackMessageImpl(control, bmgId, info, trackIdx);
}
kmCall(0x807e6198, SetCupPreviewTrackMessage_R29);

int GetCurTrackBMG() {
    return GetTrackBMGId(CupsConfig::sInstance->GetWinning(), false);
}

static void SetVSIntroBmgId(LayoutUIControl* trackName) {
    u32 bmgId = GetCurTrackBMG();
    Text::Info info;
    info.bmgToPass[0] = bmgId;
    u32 authorId;
    const CourseId arenaPlace = BattleArenas::GetCurrentPlace(); //a custom battle arena isn't Nintendo's, though its id is a game's arena
    if (arenaPlace != COURSEID_NONE) authorId = BattleArenas::GetAuthorBmgId(arenaPlace);
    else authorId = GetTrackAuthorBMGId(bmgId); //a variant's author isn't BMG_AUTHORS away from its name
    info.bmgToPass[1] = authorId;
    trackName->SetMessage(BMG_INFO_DISPLAY, &info);
}
kmCall(0x808552cc, SetVSIntroBmgId);

//The Grand Prix's texts (award ceremony, race intro) name a CT cup as the cup select does, by its name in the pack: its number
static void SetAwardsResultCupInfo(LayoutUIControl& awardType, const char* textBoxName, u32 bmgId, Text::Info& info) {
    PulsarCupId id = CupsConfig::sInstance->lastSelectedCup;
    if (!CupsConfig::IsRegCup(id)) {
        awardType.layout.GetPaneByName("cup_icon")->flag &= ~1;
        info.bmgToPass[1] = BMG_CUPS + CupsConfig::sInstance->GetCupNumber(id);
    }
    awardType.SetTextBoxMessage(textBoxName, bmgId, &info);
}
kmCall(0x805bcb88, SetAwardsResultCupInfo);

static void SetGPIntroInfo(LayoutUIControl& titleText, u32 bmgId, Text::Info& info) {
    PulsarCupId id = CupsConfig::sInstance->lastSelectedCup;
    if (!CupsConfig::IsRegCup(id)) {
        titleText.layout.GetPaneByName("cup_icon")->flag &= ~1;
        info.bmgToPass[1] = BMG_CUPS + CupsConfig::sInstance->GetCupNumber(id);
    }
    titleText.SetMessage(bmgId, &info);
}
kmCall(0x808553b4, SetGPIntroInfo);

static void SetGPBottomText(CtrlMenuInstructionText& bottomText, u32 bmgId, Text::Info& info) {
    register ExpCupSelect* cupPage;
    asm(mr cupPage, r31;);
    PulsarCupId id = static_cast<PulsarCupId>(cupPage->ctrlMenuCupSelectCup.curCupID);

    if (!CupsConfig::IsRegCup(id)) {
        u32 realCupId = CupsConfig::sInstance->GetCupNumber(id);
        register u32 cc;
        asm(mr cc, r28;);
        u8 status = Settings::Mgr::GetGPStatus(realCupId, cc);
        u32 trophyBmg;
        u32 rankBmg;
        if (status == 0xFF) {
            trophyBmg = BMG_GP_BLANK;
            rankBmg = BMG_GP_BLANK;
        } else {
            trophyBmg = BMG_GP_GOLD_TROPHY + Settings::Mgr::ComputeTrophyFromStatus(status);
            rankBmg = BMG_GP_RANK_3STARS + Settings::Mgr::ComputeRankFromStatus(status);
        }
        info.bmgToPass[1] = trophyBmg;
        info.bmgToPass[2] = rankBmg;
    }
    bottomText.SetMessage(bmgId, &info);
}
kmCall(0x80841720, SetGPBottomText);

static void SetGhostInfoTrackBMG(GhostInfoControl* control, const char* textBoxName) {
    control->SetTextBoxMessage(textBoxName, GetCurTrackBMG());
}
kmCall(0x805e2a4c, SetGhostInfoTrackBMG);

kmWrite32(0x808406e8, 0x388000ff); //store 0xFF on timeout instead of -1
kmWrite32(0x808415ac, 0x388000ff);
kmWrite32(0x80643004, 0x3be000ff);
kmWrite32(0x808394e8, 0x388000ff);
kmWrite32(0x8083cfa4, 0x388000ff); //the battle stage select's two: with -1 the vote was 0xFFFF, which isn't random, and when it won the room waited for the end of the page's time
kmWrite32(0x8083d288, 0x388000ff);
kmWrite32(0x80840c34, 0x388000ff); //CourseSelect::OnTimeout, which only the version page calls (VariantSelect.cpp): there such a vote crashed the room when it won
kmWrite32(0x80644104, 0x3b5b0000);
/*
    Each row of the vote list belongs to a different console, so the variant has to come
    from that player's SELECT packet. GetCurVariantIdx() would name whatever this console
    picked for every row.
*/
static void CourseVoteBMG(VoteControl* vote, bool isCourseIdInvalid, PulsarId courseVote, MiiGroup& miiGroup, u32 playerId, bool isLocalPlayer, u32 team) {
    u32 bmgId = courseVote;
    if (bmgId != 0x1101 && bmgId < 0x2498) {
        u8 variantIdx = 0;
        const Pages::SELECTStageMgr* selectStageMgr = SectionMgr::sInstance->curSection->Get<Pages::SELECTStageMgr>();
        if (selectStageMgr != nullptr && playerId < 12 && RKNet::SELECTHandler::sInstance != nullptr) {
            const PlayerInfo& info = selectStageMgr->infos[playerId];
            const Network::ExpSELECTHandler& handler = Network::ExpSELECTHandler::Get();
            variantIdx = handler.GetVoteVariantIdx(info.aid, info.hudSlotid);
        }
        bmgId = GetTrackBMGIdForVariant(courseVote, variantIdx);
    }
    else if (bmgId >= BMG_BATTLE) bmgId = BattleArenas::GetNameBmgId(bmgId - BMG_BATTLE); //an arena's place, which the game adds to its own first arena's text
    vote->Fill(isCourseIdInvalid, bmgId, miiGroup, playerId, isLocalPlayer, team);
    SetVoteControlMessage(*vote, bmgId, courseVote, playerId);
}
kmCall(0x806441b8, CourseVoteBMG);

static bool BattleArenaBMGFix(SectionId sectionId) {
    register PulsarId id;
    asm(mr id, r28;);
    CupsConfig::sInstance->SetWinning(id, 0);
    return IsOnlineSection(sectionId);
}
kmCall(0x8083d02c, BattleArenaBMGFix);

//kmWrite32(0x80644340, 0x7F64DB78);
static void WinningTrackBMG(PulsarId winningCourse) {
    register Pages::Vote* vote;
    asm(mr vote, r27;);

    u8 variantIdx = 0;
    if (!CupsConfig::IsReg(winningCourse)) {
        const CupsConfig* cupsConfig = CupsConfig::sInstance;
        if (cupsConfig->GetTrack(winningCourse).variantCount > 0) {
            RKNet::Controller* controller = RKNet::Controller::sInstance;
            RKNet::ControllerSub& sub = controller->subs[controller->currentSub];
            const Network::ExpSELECTHandler& handler = Network::ExpSELECTHandler::Get();
            const u8 hostAid = sub.hostAid;

            if (hostAid == sub.localAid) {
                variantIdx = handler.toSendPacket.variantIdx;
            } else {
                variantIdx = handler.receivedPackets[hostAid].variantIdx;
            }
        }
    }
    vote->trackBmgId = GetTrackVariantBMGId(winningCourse, variantIdx);
}
kmCall(0x80644344, WinningTrackBMG);

//Rewrote InitSelf to start with correct TPLs
static void ExtCupSelectCupInitSelf(CtrlMenuCupSelectCup* cups) {
    const CupsConfig* cupsConfig = CupsConfig::sInstance;
    cups->curCupID = cupsConfig->lastSelectedCup;
    for (u32 i = 0; i < ExpCupSelect::cupButtonCount; ++i) { //the game's 8 and the 2 ExpCupSelect adds
        PushButton& button = ExpCupSelect::GetCupButton(*cups, i);
        button.SetOnClickHandler(cups->onCupButtonClickHandler, 0);
        button.SetOnSelectHandler(cups->onCupButtonSelectHandler);
    }
    ExpCupSelect::SetCupButtons(*cups, SectionMgr::sInstance->curSection->Get<Pages::CupSelect>()->GetPlayerBitfield());
    ExpCupSelect::GetCupButton(*cups, cupsConfig->lastSelectedCupButtonIdx).SelectInitial(0);
};
kmWritePointer(0x808d324c, ExtCupSelectCupInitSelf); //807e5894

//The strip shows the cup select's cups as it does: all its icons (10, ExpCourseSelect adds 2 to the game's 8) in the same 5 columns, the
//clicked cup at lastSelectedCupButtonIdx; past the cup count (a small pack or layout) they are hidden, as the cup select's buttons
static void ExtCourseSelectCupInitSelf(CtrlMenuCourseSelectCup* courseCups) {
    const CupsConfig* cupsConfig = CupsConfig::sInstance;
    const u32 selIdx = cupsConfig->lastSelectedCupButtonIdx;
    const u32 cupCount = static_cast<u32>(cupsConfig->GetTotalCupCount());
    for (u32 i = 0; i < courseCups->childrenGroup.controlCount; ++i) {
        CtrlMenuCourseSelectCupSub& cur = *static_cast<CtrlMenuCourseSelectCupSub*>(courseCups->childrenGroup.controlArray[i]);
        const PulsarCupId id = cupsConfig->GetNextCupId(cupsConfig->lastSelectedCup, static_cast<s32>(i) - static_cast<s32>(selIdx));
        ExpCupSelect::UpdateCupData(id, cur);
        cur.animator.GetAnimationGroupById(0).PlayAnimationAtFrame(0, 0.0f);
        const bool clicked = selIdx == i;
        cur.animator.GetAnimationGroupById(1).PlayAnimationAtFrame(!clicked, 0.0f);
        cur.animator.GetAnimationGroupById(2).PlayAnimationAtFrame(!clicked, 0.0f);
        cur.animator.GetAnimationGroupById(3).PlayAnimationAtFrame(clicked, 0.0f);
        cur.selected = clicked;
        cur.SetRelativePosition(courseCups->positionAndscale[1]);
        cur.isHidden = i >= cupCount;
    }
    const Section* curSection = SectionMgr::sInstance->curSection;
    Pages::CupSelect* cup = curSection->Get<Pages::CupSelect>();
    NoteModelControl* positionArray = cup->modelPosition;

    switch (cup->extraControlNumber) {
        case (2):
            positionArray[0].positionAndscale[1].position.x = -52.0f;
            positionArray[0].positionAndscale[1].position.y = -8.0f;
            positionArray[0].positionAndscale[1].scale.x = 0.875f;
            positionArray[0].positionAndscale[1].scale.z = 0.875f;
            positionArray[1].positionAndscale[1].position.x = -52.0f;
            positionArray[1].positionAndscale[1].position.y = -13.0f;
            positionArray[1].positionAndscale[1].scale.x = 0.875f;
            positionArray[1].positionAndscale[1].scale.z = 0.875f;
            break;
        case (1):
            positionArray[0].positionAndscale[1].position.x = -32.0f;
            positionArray[0].positionAndscale[1].position.y = -32.0f;
            positionArray = curSection->Get<Pages::CourseSelect>()->modelPosition;
            positionArray[0].positionAndscale[1].position.x = -32.0f;
            positionArray[0].positionAndscale[1].position.y = -32.0f;
            break;
        case (4):
            positionArray[3].positionAndscale[1].position.x = 64.0f;
            positionArray[3].positionAndscale[1].position.y = -55.25f;
            positionArray[3].positionAndscale[1].scale.x = 0.6875f;
            positionArray[3].positionAndscale[1].scale.z = 0.6875f;
        case (3):
            positionArray[0].positionAndscale[1].position.x = 64.0f;
            positionArray[0].positionAndscale[1].position.y = -64.0f;
            positionArray[0].positionAndscale[1].scale.x = 0.6875f;
            positionArray[0].positionAndscale[1].scale.z = 0.6875f;
            positionArray[1].positionAndscale[1].position.x = 64.0f;
            positionArray[1].positionAndscale[1].position.y = -64.0f;
            positionArray[1].positionAndscale[1].scale.x = 0.6875f;
            positionArray[1].positionAndscale[1].scale.z = 0.6875f;
            positionArray[2].positionAndscale[1].position.x = 64.0f;
            positionArray[2].positionAndscale[1].position.y = -55.25f;
            positionArray[2].positionAndscale[1].scale.x = 0.6875f;
            positionArray[2].positionAndscale[1].scale.z = 0.6875f;
            break;
    }
};
kmWritePointer(0x808d3190, ExtCourseSelectCupInitSelf); //807e45c0

//BMG escape that switches the text colour to red, as a raw wchar_t sequence.
static const wchar_t COLOR_ESCAPE_RED[] = {0x001A, 0x0800, 0x0001, 0x0017, 0x0000};
static const u32 COLOR_ESCAPE_RED_LEN = 4;

/*
    Strips every 0x1A escape out of a BMG string. A track name that already carries its own
    colour would otherwise cancel the red we put in front of it, so the name has to be flattened
    before it is recoloured.
*/
static void RemoveAllEscapeSequences(wchar_t* dest, const wchar_t* src, u32 maxLen) {
    u32 out = 0;
    while (*src != L'\0' && out + 1 < maxLen) {
        if (src[0] == 0x001A) {
            const u8* escapeBytes = reinterpret_cast<const u8*>(src);
            const u8 escapeLength = escapeBytes[2];
            src = reinterpret_cast<const wchar_t*>(escapeBytes + escapeLength);
        }
        else {
            dest[out++] = *src++;
        }
    }
    dest[out] = L'\0';
}

static void BuildBlockedTrackName(
    wchar_t* dest,
    const wchar_t* src,
    u32 maxLen
) {
    if (maxLen <= COLOR_ESCAPE_RED_LEN + 1) {
        dest[0] = L'\0';
        return;
    }

    for (u32 i = 0; i < COLOR_ESCAPE_RED_LEN; ++i) dest[i] = COLOR_ESCAPE_RED[i];
    RemoveAllEscapeSequences(dest + COLOR_ESCAPE_RED_LEN, src, maxLen - COLOR_ESCAPE_RED_LEN);
}

void SetCourseButtonMessage(PushButton& button, u32 bmgId, PulsarId trackId, u32 buttonIdx) {
    if (IsTrackBlocked(trackId)) {
    const wchar_t* originalText =
    CupsConfig::IsReg(trackId) ? GetCommonMsg(bmgId, &button) : GetCustomMsg(bmgId);

        if (originalText != nullptr && s_blockedTrackNameBuffer != nullptr) {
            BuildBlockedTrackName(s_blockedTrackNameBuffer[buttonIdx], originalText, 0x100);

            Text::Info info;
            info.strings[0] = s_blockedTrackNameBuffer[buttonIdx];
            button.SetMessage(BMG_TEXT, &info);
            return;
        }
    }

    button.SetMessage(bmgId);
}

void SetVoteControlMessage(VoteControl& vote, u32 bmgId, PulsarId courseVote, u32 playerId) {
    if (IsTrackBlocked(courseVote) && playerId < 12) {

const wchar_t* originalText =
    CupsConfig::IsReg(courseVote) ? GetCommonMsg(bmgId, &vote) : GetCustomMsg(bmgId);


        if (originalText != nullptr && s_blockedVoteNameBuffer != nullptr) {
            BuildBlockedTrackName(s_blockedVoteNameBuffer[playerId], originalText, 0x100);

            Text::Info info;
            info.strings[0] = s_blockedVoteNameBuffer[playerId];
            vote.SetMessage(BMG_TEXT, &info);
            return;
        }
    }
}

void ApplyBlockedColorToString(wchar_t* dest, const wchar_t* src, u32 maxLen) {
    BuildBlockedTrackName(dest, src, maxLen);
}

static void ExtCourseSelectCourseInitSelf(CtrlMenuCourseSelectCourse* course) {
    const CupsConfig* cupsConfig = CupsConfig::sInstance;
    const Section* curSection = SectionMgr::sInstance->curSection;
    const Pages::CupSelect* cupPage = curSection->Get<Pages::CupSelect>();
    Pages::CourseSelect* coursePage = curSection->Get<Pages::CourseSelect>();
    //channel ldb stuff ignored
    const u32 cupId = cupPage->clickedCupId;

    //VariantSelect's control uses this too, but sets up its own buttons every frame
    const bool isCourseSelect = coursePage != nullptr && course == &coursePage->CtrlMenuCourseSelectCourse;

    PushButton* toSelect = &course->courseButtons[0];
    for (int i = 0; i < 4; ++i) {
        PushButton& curButton = course->courseButtons[i];
        curButton.buttonId = i;
        PulsarId trackId = cupsConfig->ConvertTrack_PulsarCupToTrack(cupsConfig->lastSelectedCup, i);
        /*
            The empty places of a cup with fewer than 4 tracks are hidden, and no player may use them: the
            pointer check only skips those. The buttons' Init, right after this, applies their localPlayerBitfield, and a button
            that was hidden gets back the page's players, as ExtCupSelectCupInitSelf gives the cup buttons
        */
        const bool isEmpty = trackId == PULSARID_NONE;
        if (isCourseSelect) {
            curButton.isHidden = isEmpty;
            curButton.manipulator.inaccessible = isEmpty;
            if (isEmpty) curButton.SetPlayerBitfield(0);
            else if (curButton.localPlayerBitfield == 0) curButton.SetPlayerBitfield(coursePage->GetPlayerBitfield());
        }
        if (isEmpty) continue;
        const u32 bmgId = GetTrackBMGByRowIdx(i);
        SetCourseButtonMessage(curButton, bmgId, trackId, i);

        if (trackId == cupsConfig->GetSelected()) {
            toSelect = &curButton;
        }
    };
    coursePage->SelectButton(*toSelect);
};
kmWritePointer(0x808d30d8, ExtCourseSelectCourseInitSelf); //807e5118

//Multiplayer Fix
kmWrite32(0x807e56d4, 0x60000000);
kmWrite32(0x807e5f04, 0x60000000);

//TPL
//CupSelectCup patch, disable picture panes
kmWrite32(0x807e57a4, 0x60000000);
kmWrite32(0x807e57bc, 0x60000000);
kmWrite32(0x807e57d4, 0x60000000);

//CourseSelectCup patch, disable picture panes
kmWrite32(0x807e4550, 0x60000000);
kmWrite32(0x807e4568, 0x60000000);
kmWrite32(0x807e4580, 0x60000000);
}//namespace UI
}//namespace Pulsar