#include <kamek.hpp>
#include <Network/RoomTrailer.hpp>
#include <Network/HostSwitch.hpp>
#include <MarioKartWii/RKNet/RKNetController.hpp>
#include <core/rvl/OS/OS.hpp>
#include <include/c_string.h>
#include <Network/RacePacer.hpp>

// See RoomTrailer.hpp

namespace Pulsar {
namespace Network {
namespace RoomTrailer {

size_assert(RoomTrailerData, sizeof(RaceTrailer));

static const u32 ECHO_MS = 10000;  // a stamp is answered for as long
static const u32 LONGEST_TRIP = 2000;

struct Console {
    bool hasStamp;
    u16 stamp;
    u32 stampMs;  // when it came
    float oneWay;
};
static Console s_consoles[12];
static vu32 s_voteBeganMs = 0;  // this console's vote, 0: it isn't at one
static vu32 s_hostVoteBeganMs = 0;  // the host's, by this console's clock

static u32 NowMs() { return static_cast<u32>(OS::TicksToMilliseconds(OS::GetTime())); }

void Add(RKNet::Controller& controller, u32 aid) {
    RKNet::PacketHolder<void>& holder = *controller.fullSendPackets[aid];
    if (controller.roomType == RKNet::ROOMTYPE_NONE || holder.packetSize == 0 || holder.packetSize + sizeof(RoomTrailerData) > holder.bufferSize) return;
    const u32 now = NowMs();
    const Console& console = s_consoles[aid];
    RoomTrailerData trailer;
    memset(&trailer, 0, sizeof(trailer));
    trailer.magic = ROOM_TRAILER_MAGIC;
    trailer.stamp = static_cast<u16>(now);
    trailer.flags = HostSwitch::GetTrailerBits();
    if (console.hasStamp && now - console.stampMs < ECHO_MS) {
        trailer.echo = static_cast<u16>(console.stamp + (now - console.stampMs));
        trailer.flags |= TRAILER_HAS_ECHO;
    }
    const u32 began = s_voteBeganMs;
    if (began != 0) {
        const u32 seconds = (now - began) / 1000 + 1;
        trailer.voteSeconds = static_cast<u8>(seconds < 255 ? seconds : 255);
    }
    if (HostSwitch::TakeKickNotice(aid)) trailer.notice = ROOM_NOTICE_KICKED;
    memcpy(static_cast<u8*>(holder.packet) + holder.packetSize, &trailer, sizeof(trailer));
    holder.packetSize += sizeof(trailer);
}

void Read(u32 aid, const RoomTrailerData& trailer) {
    if (aid >= 12) return;
    const u32 now = NowMs();
    Console& console = s_consoles[aid];
    if ((trailer.flags & TRAILER_HAS_ECHO) != 0) {
        const u16 roundTrip = static_cast<u16>(static_cast<u16>(now) - trailer.echo);
        if (roundTrip <= LONGEST_TRIP) {
            // packets wait for the network loop on both sides: the quickest ones are nearest to the truth, a way that got longer shows after some
            const float oneWay = roundTrip < 2 ? 1.0f : 0.5f * static_cast<float>(roundTrip);
            if (console.oneWay <= 0.0f || oneWay < console.oneWay) console.oneWay = oneWay;
            else console.oneWay += (oneWay - console.oneWay) * 0.1f;
        }
    }
    console.hasStamp = true;
    console.stamp = trailer.stamp;
    console.stampMs = now;
    const RKNet::Controller* controller = RKNet::Controller::sInstance;
    if (aid == controller->subs[controller->currentSub].hostAid) {
        s_hostVoteBeganMs = trailer.voteSeconds != 0 ? now - (trailer.voteSeconds - 1) * 1000 : 0;
        if (trailer.notice == ROOM_NOTICE_KICKED) HostSwitch::OnKicked();
    }
    HostSwitch::OnTrailerBits(aid, trailer.flags & ~TRAILER_HAS_ECHO);
}

void Forget(u32 aid) { memset(&s_consoles[aid], 0, sizeof(Console)); }
float GetOneWay(u32 aid) { return s_consoles[aid].oneWay; }
void SetOneWay(u32 aid, float ms) { s_consoles[aid].oneWay = ms; }

void OnVoteBegin() {
    s_hostVoteBeganMs = 0;
    const u32 now = NowMs();
    s_voteBeganMs = now != 0 ? now : 1;
}
void OnVoteEnd() { s_voteBeganMs = 0; }

u32 GetHostVoteMs() {
    const RKNet::Controller* controller = RKNet::Controller::sInstance;
    const RKNet::ControllerSub& sub = controller->subs[controller->currentSub];
    const u32 own = s_voteBeganMs;
    const u32 heard = s_hostVoteBeganMs;
    const u32 began = sub.hostAid == sub.localAid || heard == 0 ? own : heard;
    return began != 0 ? NowMs() - began : 0;
}

}  // namespace RoomTrailer
}  // namespace Network
}  // namespace Pulsar
