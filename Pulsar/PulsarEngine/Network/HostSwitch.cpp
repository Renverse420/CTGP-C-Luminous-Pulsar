#include <kamek.hpp>
#include <Network/HostSwitch.hpp>
#include <Network/RaceLink.hpp>
#include <Network/RoomTrailer.hpp>
#include <DirectJoin/DirectJoin.hpp>
#include <DirectJoin/LastRoom.hpp>
#include <DirectJoin/LateJoin.hpp>
#include <UI/RoomMessages.hpp>
#include <MarioKartWii/RKNet/RKNetController.hpp>
#include <MarioKartWii/RKNet/ROOM.hpp>
#include <MarioKartWii/UI/Page/Other/YesNo.hpp>
#include <MarioKartWii/UI/Section/SectionMgr.hpp>
#include <core/rvl/DWC/DWCMatch.hpp>
#include <core/rvl/OS/OS.hpp>
#include <include/c_string.h>

// See HostSwitch.hpp

extern "C" u8 DWC_GetServerAid();  // 800d26e8: 0xFF while a lost host is being replaced
extern "C" int DWC_GetNumConnectionHost();  // 800d2158: this console included
extern "C" void DWCi_NodeInfoList_RemoveAid(u32 aid);  // 800e7c34
extern "C" const void* DWCi_GetGT2Connection(u8 aid);  // 800d2900: nullptr: none of its own. It begins with the other one's address

namespace Pulsar {
namespace Network {
namespace HostSwitch {

// ---------------------------------------------------------------------------------------------------------------------------------
// The game's pages. Seven gave the room up once console 0 was gone, or wasn't the host. "Is console 0 there?" (the bit of its number in the room's consoles)
// asks for this console now: it is out of the room after an error, or when the host kicked it, and then the pages do what they always did. "Is console 0 the
// host?" always says yes (li 0). Pages in between keep more registers than a function would: only r12 besides the answer's
extern "C" vu32 pulIsKickedFromRoom;
vu32 pulIsKickedFromRoom = 0;
static asmFunc LoadIsInRoomR4() {  // lwz r0, 72(r4): r4 the controller's sub - 56; the game takes the first bit next
    ASM(
        nofralloc;
        lbz r12, 89(r4);
        lwz r0, 72(r4);
        srw r0, r0, r12;
        lis r12, pulIsKickedFromRoom@ha;
        lwz r12, pulIsKickedFromRoom@l(r12);
        andc r0, r0, r12;
        blr;
    )
}
static asmFunc LoadIsInRoomR3() {  // lwz r0, 72(r3)
    ASM(
        nofralloc;
        lbz r12, 89(r3);
        lwz r0, 72(r3);
        srw r0, r0, r12;
        lis r12, pulIsKickedFromRoom@ha;
        lwz r12, pulIsKickedFromRoom@l(r12);
        andc r0, r0, r12;
        blr;
    )
}
static asmFunc LoadIsInRoomToR3() {  // lwz r3, 72(r4): r0 has something else there
    ASM(
        nofralloc;
        lbz r12, 89(r4);
        lwz r3, 72(r4);
        srw r3, r3, r12;
        lis r12, pulIsKickedFromRoom@ha;
        lwz r12, pulIsKickedFromRoom@l(r12);
        andc r3, r3, r12;
        blr;
    )
}
kmCall(0x805d854c, LoadIsInRoomR4);  // Pages::FriendRoom::AfterControlUpdate, a guest's
kmWrite32(0x805d8558, 0x38000000);
kmWrite32(0x805da728, 0x38000000);  // Pages::FriendRoomManager::AfterControlUpdate
kmCall(0x805da734, LoadIsInRoomR4);
kmWrite32(0x805da980, 0x38000000);  // the same, when a console was lost
kmCall(0x805da98c, LoadIsInRoomR3);
kmCall(0x805dd9c8, LoadIsInRoomR3);  // Pages::FriendRoomWaiting::AfterControlUpdate, back in the lobby after a Grand Prix
kmWrite32(0x805dd9f4, 0x38000000);
kmCall(0x8064393c, LoadIsInRoomToR3);  // Pages::Vote::BeforeControlUpdate
kmWrite32(0x80643958, 0x38600000);
kmCall(0x8064f478, LoadIsInRoomR4);  // Pages::WWRaceEndWait::AfterControlUpdate
kmWrite32(0x8064f484, 0x38000000);
kmCall(0x806503ec, LoadIsInRoomR3);  // Pages::SELECTStageMgr::AfterControlUpdate
kmWrite32(0x80650408, 0x38000000);
kmWrite32(0x805ddc78, 0x38000000);  // Pages::FriendRoomWaiting::AfterControlUpdate, a guest on its way in: the room's host had to be console 0

// "Is this console the host?" for the lobby after a Grand Prix (Pages::FriendRoomWaiting::OnInit): its number is the host's, where the game had 0. r4 is the
// controller's sub; the comparison with 0 follows
static asmFunc LocalAidFromHost() {
    ASM(
        nofralloc;
        lbz r0, 89(r4);
        lbz r12, 90(r4);
        subf r0, r12, r0;
        blr;
    )
}
kmCall(0x805dd4ac, LocalAidFromHost);

bool IsKicked() { return pulIsKickedFromRoom != 0; }

// The host's Back: "Close the room?" (4020). It goes on with another host: "Leave the room?" (4019), as a guest's
static void SetLeaveQuestion(Pages::YesNoPopUp* box, u32 bmgId, Text::Info* info) { box->SetMessageBoxMsg(bmgId == 4020 && HasNext() ? 4019 : bmgId, info); }
kmCall(0x805d921c, SetLeaveQuestion);

// ---------------------------------------------------------------------------------------------------------------------------------
// Network thread

static const u32 LOOK_MS = 500;  // how often a console looks at how it stands, and the host at who is next
static const u32 BETTER_MS = 5000;  // how long another one has to be the better choice
static const u32 KICK_NOTICES = 2;  // a kicked player hears of it in so many packets before its connection is closed
static const u32 KICK_NOTICE_MS = 100;  // the last of them gets there first
static const u32 KICK_LONGEST_MS = 2500;  // in a lobby of 12 one of them only gets two in this time: the lobby serves them one after the other
static const u32 NUMBER_MS = 16;
static const u32 NUMBER_UNKNOWN = 15;

static u8 s_bits[12];  // every console's last trailer's, 0: none came since it is in the room
static bool s_isInRoom = false;
static u32 s_nextLookMs = 0;
static u8 s_ownBits = 0;
static u32 s_nextPid = 0;  // who is next, 0: nobody named: the host's own choice, or what a guest heard from it
static u32 s_betterPid = 0;  // host: the one that would be the better choice, and since when
static u32 s_betterSinceMs = 0;
static vu32 s_kickMs[12];  // host: since when that console is told that it is kicked, 0: it isn't
static vu32 s_kickNotices[12];  // in how many packets it has been
static u32 s_kickNoticeMs[12];
static bool s_isKickSaid[12];  // to the room server
static u32 s_hostLostMs = 0;  // when the last host went
static u32 s_askedPid = 0;  // who has asked this console since whether it is with it as the new one
static u32 s_askedMs = 0;
static u8 s_shownHost = 0xFF;  // the new host as the bubble named it
static u32 s_waitingMs = 0;  // since when this console waits for the new host to ask, 0: it doesn't
static u32 s_waits = 0;  // how often it has waited in vain
static bool s_isGoodbye = false;  // the console that is lost right now closed the connection itself

static bool IsFriendRoom(const RKNet::Controller* controller) {
    return controller != nullptr && (controller->roomType == RKNet::ROOMTYPE_FROOM_HOST || controller->roomType == RKNet::ROOMTYPE_FROOM_NONHOST);
}

static u32 NowMs() {
    const u32 now = static_cast<u32>(OS::TicksToMilliseconds(OS::GetTime()));
    return now != 0 ? now : 1;
}

bool HasNext() { return s_nextPid != 0; }

// Where a console is in DWC's list, -1: nowhere. The list has the host first, then everybody in the order they came, and is the same on every console
static s32 FindPid(const DWC::MatchControl& mc, u32 pid) {
    for (s32 i = 0; i < mc.nodeCount && i < 32; ++i) {
        if (mc.nodes[i].pid == pid) return i;
    }
    return -1;
}

static s32 FindAid(const DWC::MatchControl& mc, u32 aid) {
    for (s32 i = 0; i < mc.nodeCount && i < 32; ++i) {
        if (mc.nodes[i].aid == aid) return i;
    }
    return -1;
}

static void PutFirst(DWC::MatchControl& mc, s32 index) {
    const DWC::NodeInfo node = mc.nodes[index];
    for (s32 i = index; i > 0; --i) mc.nodes[i] = mc.nodes[i - 1];
    mc.nodes[0] = node;
}

// Who is with the new host, a bit for each console: this one's own too, and DWC only clears it in its next pass. A new host that asked before that heard yes from a
// console that then waited for its question, a minute long, and was out (two hosts that left right after each other: the simulator, 2026-12-31)
static void ForgetAnswers(DWC::MatchControl& mc) { *reinterpret_cast<u32*>(reinterpret_cast<u8*>(&mc) + 0x888) = 0; }

static bool IsReplacingHost(const DWC::MatchControl& mc) {
    return mc.state == DWC::DWC_MATCH_STATE_CL_SVDOWN_1 || mc.state == DWC::DWC_MATCH_STATE_CL_SVDOWN_2 || mc.state == DWC::DWC_MATCH_STATE_CL_SVDOWN_3;
}

// Nobody was named, or that one is gone as well: the longest in the room of those with a line of their own to everybody (the others would lose whom they can't
// reach), else the longest. An older beta's console can't be it, and leaves the room now. -1: nobody
static s32 FindLongest(const DWC::MatchControl& mc, u32 exceptPid) {
    s32 longest = -1;
    for (s32 i = 0; i < mc.nodeCount && i < 32; ++i) {
        const DWC::NodeInfo& node = mc.nodes[i];
        if (node.pid == exceptPid) continue;
        const bool isOwn = node.pid == static_cast<u32>(mc.profileID);
        const u32 bits = isOwn ? s_ownBits | TRAILER_CAN_HOST : node.aid < 12 ? s_bits[node.aid] : 0;
        if ((bits & TRAILER_CAN_HOST) == 0) continue;
        if ((bits & TRAILER_ALL_LINES) != 0) return i;
        if (longest < 0) longest = i;
    }
    return longest;
}

// DWC takes a lost console out of its list (DWCi_GT2ClosedProcess). When that is the host, the first of the list takes its place: the one it named
static void RemoveLostConsole(u32 aid) {
    register u32 reason;
    asm(mr reason, r18;);  // GT2's: 0 closed here (after 8 silent seconds, or as the host says), 1 closed there, 2 and more: errors
    s_isGoodbye = reason == 1;
    DWC::MatchControl* mc = DWC::MatchControl::sInstance;
    const bool isHost = mc != nullptr && mc->nodeCount > 0 && mc->nodes[0].aid == static_cast<u8>(aid);
    DWCi_NodeInfoList_RemoveAid(aid);
    if (!isHost || !IsFriendRoom(RKNet::Controller::sInstance) || mc->nodeCount < 1) return;
    DirectJoin::Mgr::sInstance.hostPid = 0;  // Direct Connection: that one can come back as a guest like any other, from another address
    s32 index = s_nextPid != 0 ? FindPid(*mc, s_nextPid) : -1;
    const bool isNamed = index >= 0;
    if (!isNamed) index = FindLongest(*mc, 0);
    if (index > 0) PutFirst(*mc, index);
    ForgetAnswers(*mc);
    s_hostLostMs = NowMs();
    s_askedPid = 0;
    s_waitingMs = 0;
    s_waits = 0;
    s_shownHost = mc->nodes[0].aid;
    UI::RoomMessages::OnNextHost(s_shownHost);
    OS::Report("Host switch: the host (console %d) is gone (%d), console %d is next (%s), %d left\n", static_cast<u8>(aid), reason, mc->nodes[0].aid,
               isNamed ? "as it said" : "the longest in the room", mc->nodeCount);
}
kmCall(0x800d3920, RemoveLostConsole);

// A console is lost, in any online room (RKNet::Controller's callback for it, from DWCi_GT2ClosedProcess): the game forgets it now, and its players' Miis next
static void OnConsoleLost(RKNet::Controller* controller, u32 aid) {
    UI::RoomMessages::OnConsoleLost(static_cast<u8>(aid), s_isGoodbye);
    if (IsFriendRoom(controller)) DirectJoin::LastRoom::OnConsoleLost(DWC_GetNumConnectionHost(), s_isGoodbye);
    controller->ProcessPlayerDisconnect(aid);
}
kmCall(0x80658874, OnConsoleLost);

// A new host asks everyone whether they are with it, every 5 seconds, and leaves behind whoever hasn't said yes after five times.
// - A console that hasn't lost the old host yet says no. Everybody loses it within a few milliseconds of each other, but on a console that can't keep up,
//   the 8 seconds take longer: at a quarter of its speed it was left behind (a test console that saved pictures, 2026-12-31). It lets the old host go now
//   when it hasn't heard from it for a while either, and says yes the next time.
// - A console that expected another one says no to it as well: it only can if the host's word about who is next got lost on the way to it. Whoever asks is
//   right. Of two who both ask, the one with the smaller number stays, and everybody else goes by that too: they have the same answer without a word
static const u32 FOLLOW_MS = 4000;  // (a lobby's packets come every 2 seconds in a full room)
static const u32 RIVALS_MS = 12000;  // two can ask so long after each other (a question that got lost comes again after 5 seconds). Later it is one that was away itself
static const u32 TAKEOVER_MS = 40000;  // the new host has everybody's answer by then, or has left behind who didn't give one
static void NoteAsker(u32 pid) {
    if (pid == s_askedPid) return;
    s_askedPid = pid;
    s_askedMs = NowMs();
}
static DWC::MatchControl* OnServerDownQuery(u32 pid) {
    DWC::MatchControl* mc = DWC::MatchControl::sInstance;
    if (mc == nullptr || mc->nodeCount < 2 || !IsFriendRoom(RKNet::Controller::sInstance)) return mc;
    const s32 index = FindPid(*mc, pid);
    if (index < 0) return mc;
    if (index == 0) {
        NoteAsker(pid);
        return mc;
    }
    const u8 hostAid = mc->nodes[0].aid;
    const bool isOwn = mc->nodes[0].pid == static_cast<u32>(mc->profileID);
    const bool hasAsked = mc->nodes[0].pid == s_askedPid;
    if (!IsReplacingHost(*mc) && (isOwn || !hasAsked || NowMs() - s_askedMs > RIVALS_MS)) {
        if (isOwn || RaceLink::GetSilenceMs(hostAid) < FOLLOW_MS) return mc;
        OS::Report("Host switch: console %d says that the host (console %d) is gone, and it has been silent for %d ms\n", mc->nodes[index].aid, hostAid, RaceLink::GetSilenceMs(hostAid));
        DWC::CloseConnectionHard(hostAid);
        ForgetAnswers(*mc);
        return mc;
    }
    if ((isOwn || hasAsked) && hostAid < mc->nodes[index].aid) return mc;
    OS::Report("Host switch: console %d takes over, not %d\n", mc->nodes[index].aid, hostAid);
    PutFirst(*mc, index);
    NoteAsker(pid);
    return mc;
}
static asmFunc ServerDownQueryStub() {  // DWCi_ProcessRecvMatchCommand: r24 is the sender's profile id, and r5 has to be DWC's MatchControl afterwards
    ASM(
        nofralloc;
        stwu r1, -0x10(r1);
        mflr r0;
        stw r0, 0x14(r1);
        mr r3, r24;
        bl OnServerDownQuery;
        mr r5, r3;
        lwz r0, 0x14(r1);
        mtlr r0;
        addi r1, r1, 0x10;
        blr;
    )
}
kmCall(0x800ddd58, ServerDownQueryStub);

// The noes are counted, and more than five for each console of the room ended it for everybody. One console that says no five times, and is left behind,
// is enough for that in a small room: its last no came when it was already gone from the list (2026-12-31). Whoever says no is left behind, and that is all
static void OnTooManyNaks() {}
kmCall(0x800de294, OnTooManyNaks);  // DWC_CloseAllConnectionsHard

// Nobody asks: the one this console expects expects another one itself, because that one, or its word, was lost just before the host was. DWC would wait for a
// minute, and end the room for this console. First the longest in the room takes its place here (that may be this console), then this console itself, which asks then
static const u32 ASKS_MS = 12000;  // whoever takes over asks at once, and again every 5 seconds: twice more by then

// This console asks, as if it had been the first of the list when the host was lost (DWCi_GT2ClosedProcess, from 800d3a20 on): everybody it has a connection to has to say
// yes, a list DWC makes only then, and who it has none to is gone for it. In state 8 DWC asks at once and counts from the beginning
static void AskToHost(DWC::MatchControl& mc) {
    u32 aids = 0;
    s32 i = 0;
    for (u32 looks = 0; looks < 32 && i < mc.nodeCount; ++looks) {
        const DWC::NodeInfo& node = mc.nodes[i];
        const u8 aid = node.aid;
        if (node.pid != static_cast<u32>(mc.profileID) && DWCi_GetGT2Connection(aid) == nullptr) {
            s_isGoodbye = false;
            DWCi_NodeInfoList_RemoveAid(aid);
            OnConsoleLost(RKNet::Controller::sInstance, aid);
            continue;
        }
        if (aid < 32) aids |= 1 << aid;
        ++i;
    }
    *reinterpret_cast<u32*>(reinterpret_cast<u8*>(&mc) + 0x88C) = aids;
    mc.state = DWC::DWC_MATCH_STATE_CL_SVDOWN_1;
}

static void WaitForNewHost(DWC::MatchControl& mc, u32 now) {
    const u32 ownPid = static_cast<u32>(mc.profileID);
    if (mc.state != DWC::DWC_MATCH_STATE_CL_SVDOWN_2 || mc.nodeCount < 2 || mc.nodes[0].pid == ownPid) {
        s_waitingMs = 0;
        return;
    }
    if (s_waitingMs == 0) {
        s_waitingMs = now;
        return;
    }
    if (now - s_waitingMs < ASKS_MS) return;
    s_waitingMs = now;
    const s32 index = s_waits == 0 ? FindLongest(mc, mc.nodes[0].pid) : FindPid(mc, ownPid);
    ++s_waits;
    if (index <= 0) return;
    OS::Report("Host switch: console %d doesn't ask, console %d now\n", mc.nodes[0].aid, mc.nodes[index].aid);
    PutFirst(mc, index);
    if (mc.nodes[0].pid == ownPid) AskToHost(mc);
}

// The host's number, read once per pass (RKNet::Controller::UpdateSubsAndVR). While a lost host is being replaced, DWC has none (0xFF): usually for a
// moment, but for up to half a minute when a console doesn't answer the new one. Who it will be is known, and the vote and the race go by it at once
static u8 GetHostAid() {
    const u8 aid = DWC_GetServerAid();
    if (aid != 0xFF) return aid;
    const DWC::MatchControl* mc = DWC::MatchControl::sInstance;
    if (mc == nullptr || mc->nodeCount < 1 || !IsReplacingHost(*mc) || !IsFriendRoom(RKNet::Controller::sInstance)) return aid;
    return mc->nodes[0].aid;
}
kmCall(0x80658e8c, GetHostAid);

// How this console stands, for the host
static u8 GetReport(const RKNet::ControllerSub& sub) {
    const u32 others = sub.availableAids & 0xFFF & ~(1 << sub.localAid);
    float sum = 0.0f;
    u32 count = 0;
    for (u32 aid = 0; aid < 12; ++aid) {
        if ((others >> aid & 1) == 0) continue;
        const float live = GetLiveLatency(aid);
        if (live > 0.0f) RoomTrailer::SetOneWay(aid, live);
        const float oneWay = RoomTrailer::GetOneWay(aid);
        if (oneWay <= 0.0f) continue;
        sum += oneWay;
        ++count;
    }
    u32 number = NUMBER_UNKNOWN;
    if (count != 0) {
        number = static_cast<u32>(sum / static_cast<float>(count) + 0.5f * NUMBER_MS) / NUMBER_MS;
        if (number > NUMBER_UNKNOWN - 1) number = NUMBER_UNKNOWN - 1;
    }
    u32 missing = 0;
    for (u32 aids = others & ~sub.directConnectedAids; aids != 0; aids >>= 1) missing += aids & 1;
    if (missing != 0) number = missing < NUMBER_UNKNOWN ? missing : NUMBER_UNKNOWN;
    if (DirectJoin::LateJoin::IsWatching()) number = NUMBER_UNKNOWN;  // it came in during this race, and knows the others' points only from the next one on
    return static_cast<u8>(TRAILER_CAN_HOST | (missing == 0 ? TRAILER_ALL_LINES : 0) | number << TRAILER_NUMBER_SHIFT);
}

// The smaller, the better
static const u32 SCORE_NOT_ALL_LINES = 0x10000;
static u32 GetScore(u8 bits, s32 index) {
    return ((bits & TRAILER_ALL_LINES) != 0 ? 0 : SCORE_NOT_ALL_LINES) | (bits >> TRAILER_NUMBER_SHIFT & 0xF) << 8 | static_cast<u32>(index);
}

// Host: who is next. Another one only when the last one can't be it any more, or is clearly worse for some seconds: everybody has to have the same answer
static u8 ChooseNext(const RKNet::ControllerSub& sub, const DWC::MatchControl& mc, u32 now) {
    s32 best = -1;
    s32 current = -1;
    u32 bestScore = 0;
    u32 currentScore = 0;
    for (u32 aid = 0; aid < 12; ++aid) {
        if (aid == sub.localAid || (sub.availableAids >> aid & 1) == 0 || (s_bits[aid] & TRAILER_CAN_HOST) == 0) continue;
        const s32 index = FindAid(mc, aid);
        if (index < 0) continue;
        const u32 score = GetScore(s_bits[aid], index);
        if (best < 0 || score < bestScore) {
            best = index;
            bestScore = score;
        }
        if (mc.nodes[index].pid == s_nextPid) {
            current = index;
            currentScore = score;
        }
    }
    if (best >= 0 && best != current) {
        bool isChange = current < 0;
        if (!isChange && currentScore >> 8 >= (bestScore >> 8) + ((currentScore & SCORE_NOT_ALL_LINES) != 0 ? 1 : 2)) {  // it lacks a line more, or its way is longer by two numbers
            if (mc.nodes[best].pid != s_betterPid) {
                s_betterPid = mc.nodes[best].pid;
                s_betterSinceMs = now;
            }
            isChange = now - s_betterSinceMs >= BETTER_MS;
        } else {
            s_betterPid = 0;
        }
        if (isChange) {
            current = best;
            s_betterPid = 0;
            OS::Report("Host switch: console %d is next if this one goes (%x)\n", mc.nodes[best].aid, bestScore);
        }
    } else {
        s_betterPid = 0;
    }
    s_nextPid = current >= 0 ? mc.nodes[current].pid : 0;
    const u32 number = current >= 0 ? mc.nodes[current].aid + 1u : 0;
    return static_cast<u8>(TRAILER_CAN_HOST | TRAILER_NAMES_NEXT | number << TRAILER_NUMBER_SHIFT);
}

u8 GetTrailerBits() { return s_ownBits; }

void OnTrailerBits(u32 aid, u8 bits) {
    const RKNet::Controller* controller = RKNet::Controller::sInstance;
    if (aid >= 12 || !IsFriendRoom(controller)) return;
    s_bits[aid] = bits & TRAILER_CAN_HOST;
    if ((bits & TRAILER_CAN_HOST) == 0) return;
    if ((bits & TRAILER_NAMES_NEXT) == 0) {
        s_bits[aid] = bits;
        return;
    }
    const RKNet::ControllerSub& sub = controller->subs[controller->currentSub];
    const DWC::MatchControl* mc = DWC::MatchControl::sInstance;
    if (mc == nullptr || aid != sub.hostAid || aid == sub.localAid) return;
    const u32 number = bits >> TRAILER_NUMBER_SHIFT & 0xF;
    const s32 index = number != 0 ? FindAid(*mc, number - 1) : -1;
    const u32 pid = index >= 0 ? mc->nodes[index].pid : 0;
    if (pid != s_nextPid) OS::Report("Host switch: the host says that console %d is next\n", static_cast<s32>(number) - 1);
    s_nextPid = pid;
}

bool TakeKickNotice(u32 aid) {
    if (s_kickMs[aid] == 0) return false;
    ++s_kickNotices[aid];
    s_kickNoticeMs[aid] = NowMs();
    return true;
}

void OnKicked() {
    if (pulIsKickedFromRoom != 0 || !IsFriendRoom(RKNet::Controller::sInstance)) return;
    OS::Report("Host switch: the host kicked this console\n");
    pulIsKickedFromRoom = 1;
}

static void Forget() {
    memset(s_bits, 0, sizeof(s_bits));
    for (u32 aid = 0; aid < 12; ++aid) s_kickMs[aid] = 0;
    pulIsKickedFromRoom = 0;
    DirectJoin::LastRoom::OnOutOfRoom();
    s_isInRoom = false;
    s_ownBits = 0;
    s_nextPid = 0;
    s_betterPid = 0;
    s_askedPid = 0;
    s_waitingMs = 0;
    s_shownHost = 0xFF;
    UI::RoomMessages::OnOutOfRoom();
}

// Retro WFC. 3 seconds after a player's login is closed, its server tells everybody online, and its code in the game (the payload's wwfcQR2.cpp) closes
// that player's connection to this console. It leaves the room as well when that player is the one in DWC's newNodeInfo, which it takes for the room's
// host. DWC has the console there that it connects to at the moment, and clears it once a player is in the room; but after two guests have connected to
// each other it stays (seen in the test rooms, 2026-12-31): a guest who closed the game took another guest along. Nobody is joining now, so nobody is there.
// (A console on its own way in looks the same for a moment: its host has connected to it, and hasn't let it in yet. It is alone in its list then)
static void ForgetLastJoin(DWC::MatchControl& mc, u32 now) {
    static u32 sinceMs = 0;  // since nobody is joining, 0: somebody is
    const bool isQuiet = mc.inMeshMaking == 0 && mc.nodeCount > 1 && (mc.state == DWC::DWC_MATCH_STATE_CL_WAITING || mc.state == DWC::DWC_MATCH_STATE_SV_WAITING);
    if (!isQuiet || mc.newNodeInfo.pid == 0) {
        sinceMs = 0;
        return;
    }
    if (sinceMs == 0) {
        sinceMs = now;
    } else if (now - sinceMs >= 1000) {
        sinceMs = 0;
        mc.newNodeInfo.pid = 0;
    }
}

static void BecomeHost(RKNet::Controller& controller, const RKNet::ControllerSub& sub) {
    controller.roomType = RKNet::ROOMTYPE_FROOM_HOST;  // the network loop only reads it to start a search: the room is this console's for all else
    s_nextPid = 0;
    s_nextLookMs = 0;
    OS::Report("Host switch: this console (%d) is the room's host now, %d in the room (%03x)\n", sub.localAid, sub.connectionCount, sub.availableAids);
    DirectJoin::Mgr::sInstance.TakeOverRoom();
}

void NetworkTick() {
    RKNet::Controller* controller = RKNet::Controller::sInstance;
    DWC::MatchControl* mc = DWC::MatchControl::sInstance;
    if (mc != nullptr && controller != nullptr && controller->roomType != RKNet::ROOMTYPE_NONE && !DirectJoin::Mgr::IsActive()) ForgetLastJoin(*mc, NowMs());
    if (!IsFriendRoom(controller) || mc == nullptr) {
        if (s_isInRoom || pulIsKickedFromRoom != 0) Forget();
        DirectJoin::LastRoom::OnNoRoom();
        return;
    }
    const RKNet::ControllerSub& sub = controller->subs[controller->currentSub];
    if (sub.localAid >= 12 || (sub.availableAids >> sub.localAid & 1) == 0) {  // on its way in
        DirectJoin::LastRoom::OnJoining(*mc);
        return;
    }
    s_isInRoom = true;
    if (pulIsKickedFromRoom != 0) return;
    const u32 now = NowMs();
    for (u32 aid = 0; aid < 12; ++aid) {
        if ((sub.availableAids >> aid & 1) != 0) {
            if (s_kickMs[aid] == 0) continue;
            if (!s_isKickSaid[aid]) {  // at once: whoever goes now can't come back as the host of this room
                s_isKickSaid[aid] = true;
                const u32* connection = static_cast<const u32*>(DWCi_GetGT2Connection(static_cast<u8>(aid)));
                if (connection != nullptr && DirectJoin::Mgr::IsActive()) {
                    const s32 index = FindAid(*mc, aid);
                    const u32 pid = index >= 0 ? mc->nodes[index].pid : 0;
                    for (u32 i = 0; i < 2; ++i) DirectJoin::Mgr::sInstance.SendLive(DirectJoin::LivePacket::KICKED, connection[0], pid);  // (one can get lost)
                }
            }
            const bool isTold = s_kickNotices[aid] >= KICK_NOTICES && now - s_kickNoticeMs[aid] >= KICK_NOTICE_MS;
            if (!isTold && static_cast<s32>(now - s_kickMs[aid]) < static_cast<s32>(KICK_LONGEST_MS)) continue;  // (the menu's thread can have written a later time)
            s_kickMs[aid] = 0;
            DWC::CloseConnectionHard(aid);
            continue;
        }
        s_kickMs[aid] = 0;
        s_bits[aid] = 0;
        RoomTrailer::Forget(aid);
    }
    WaitForNewHost(*mc, now);
    const bool isReplacing = IsReplacingHost(*mc);
    if (!isReplacing && s_shownHost < 12 && sub.hostAid < 12 && now - s_hostLostMs < TAKEOVER_MS && sub.hostAid != s_shownHost) {  // another one than the bubble said
        s_shownHost = sub.hostAid;
        UI::RoomMessages::OnOtherHost(sub.hostAid);
    }
    const bool isHost = sub.hostAid == sub.localAid;
    if (isHost && controller->roomType == RKNet::ROOMTYPE_FROOM_NONHOST && mc->qr2MatchType == DWC::MATCH_TYPE_SC_SV) BecomeHost(*controller, sub);
    if (sub.connectionCount <= 1) DirectJoin::LastRoom::LookForOthers(DirectJoin::Mgr::sInstance.GetRoomNumber(), static_cast<u32>(mc->profileID));
    if (isReplacing || (static_cast<s32>(now - s_nextLookMs) < 0 && s_nextLookMs != 0)) return;  // (until the new host is there, everybody goes by the lost one's word)
    s_nextLookMs = now + LOOK_MS;
    if (sub.connectionCount > 1) DirectJoin::LastRoom::Note(DirectJoin::Mgr::sInstance.GetRoomNumber(), static_cast<u32>(mc->profileID));
    s_ownBits = isHost ? ChooseNext(sub, *mc, now) : GetReport(sub);
}

// ---------------------------------------------------------------------------------------------------------------------------------
// Menu thread

void Kick(u32 aid) {
    if (aid >= 12 || s_kickMs[aid] != 0) return;
    s_kickNotices[aid] = 0;
    s_isKickSaid[aid] = false;
    s_kickMs[aid] = NowMs();
}

// In the lobby. Pages::FriendRoom shows Start, and leaves the room to the host's page, by its status; the waiting page under it goes by its role
void UpdateLobby(Pages::FriendRoom& room) {
    RKNet::Controller* controller = RKNet::Controller::sInstance;
    if (pulIsKickedFromRoom != 0) {
        DirectJoin::LastRoom::Forget();
        return;
    }
    if (room.status != 1 || controller == nullptr || controller->roomType != RKNet::ROOMTYPE_FROOM_HOST) return;
    const RKNet::ControllerSub& sub = controller->subs[controller->currentSub];
    if (sub.localAid >= 12 || sub.hostAid != sub.localAid) return;
    room.status = 0;
    Pages::FriendRoomWaiting* waiting = SectionMgr::sInstance->curSection->Get<Pages::FriendRoomWaiting>();
    if (waiting != nullptr && (waiting->roleState == 1 || waiting->roleState == 3)) --waiting->roleState;  // a guest's -> a host's
    RKNet::ROOMHandler* handler = RKNet::ROOMHandler::sInstance;
    if (handler != nullptr) handler->role = RKNet::ROOM_HOST;
    OS::LockMutex(&controller->mutex);  // Retro WFC: its friends see a room they can join, as when a room is made (RKNet::ROOMHandler::Init)
    controller->localStatusData.regionId = 0xFF;
    controller->localStatusData.playerCount = static_cast<u8>(sub.playerCount);
    controller->localStatusData.curRace = 0;
    controller->localStatusData.status = RKNet::FRIEND_STATUS_FROOM_OPEN;
    OS::UnlockMutex(&controller->mutex);
    OS::Report("Host switch: the lobby is this console's now\n");
}

}  // namespace HostSwitch
}  // namespace Network
}  // namespace Pulsar
