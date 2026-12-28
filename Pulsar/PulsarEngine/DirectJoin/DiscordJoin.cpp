#include <core/rvl/OS/OS.hpp>
#include <Dolphin/DolphinIOS.hpp>
#include <DirectJoin/DirectJoin.hpp>
#include <DirectJoin/DiscordJoin.hpp>
#include <DirectJoin/JoinCode.hpp>
#include <MarioKartWii/RKNet/RKNetController.hpp>
#include <MarioKartWii/System/random.hpp>

namespace Pulsar {
namespace DirectJoin {

static const char secretPrefix[] = "lum1:"; //then the 12 digits of the room code. Another pack's players can't come in: theirs is another one
static const u32 prefixLength = sizeof(secretPrefix) - 1;
static const u32 codeLength = 12;
static const u32 maxPlayers = 12;

static u64 offeredCode = 0; //0: nothing is offered
static u64 inviteCode = 0;
static u64 waitingCode = 0; //accepted, but the player isn't on the main menu yet
static s64 waitingSince = 0;
static const u32 inviteSeconds = 5 * 60; //after a race or two; later it would only surprise

static void WithdrawInvite() {
    if(offeredCode == 0) return;
    offeredCode = 0;
    Dolphin::SetDiscordJoin("", "");
}

static u64 ReadInvite() {
    char secret[128];
    if(!Dolphin::TakeDiscordJoin(secret, sizeof(secret), 0) || strncmp(secret, secretPrefix, prefixLength) != 0) return 0;
    u64 code = 0;
    u32 digits = 0;
    for(const char* c = secret + prefixLength; *c != '\0'; ++c, ++digits) {
        if(*c < '0' || *c > '9' || digits == codeLength) return 0;
        code = code * 10 + (*c - '0');
    }
    u32 ip, variant;
    return digits == codeLength && DecodeJoinCode(code, ip, variant) == CODE_OK ? code : 0;
}

static void CollectInvite() {
    const u64 code = ReadInvite();
    if(code == 0) return;
    waitingCode = code;
    waitingSince = OS::GetTime();
}

void UpdateDiscordInvite() {
    if(!Dolphin::IsWiiCompiled()) return;
    static u32 frames = 0;
    if(++frames % 60 == 0) CollectInvite();
    const Mgr& mgr = Mgr::sInstance;
    const RKNet::Controller* controller = RKNet::Controller::sInstance;
    const bool isOpen = Mgr::IsHost() && mgr.enteredRoom && mgr.joinCode != 0 && controller != nullptr
        && controller->subs[controller->currentSub].playerCount < maxPlayers;
    if(!isOpen) {
        WithdrawInvite();
        return;
    }
    if(offeredCode == mgr.joinCode) return;
    offeredCode = mgr.joinCode;
    //the party's number is only there to tell parties apart, and anybody who sees the host's Discord can read it: nothing of the code in it
    Random random;
    char party[24];
    snprintf(party, sizeof(party), "%08x%08x", random.Next(), static_cast<u32>(OS::GetTime()));
    char secret[32];
    snprintf(secret, sizeof(secret), "%s%06u%06u", secretPrefix, static_cast<u32>(offeredCode / 1000000), static_cast<u32>(offeredCode % 1000000));
    Dolphin::SetDiscordJoin(party, secret);
}

bool TakeDiscordInvite() {
    if(!Dolphin::IsWiiCompiled()) return false;
    CollectInvite();
    if(waitingCode == 0) return false;
    const u64 code = waitingCode;
    waitingCode = 0;
    if(OS::TicksToMilliseconds(OS::GetTime() - waitingSince) > inviteSeconds * 1000) return false;
    inviteCode = code;
    OS::Report("DJ: an invite was accepted on Discord\n");
    return true;
}

void DropInvite() { inviteCode = 0; }

bool TakeInviteCode(u64& code) {
    if(inviteCode == 0) return false;
    code = inviteCode;
    inviteCode = 0;
    return true;
}

}//namespace DirectJoin
}//namespace Pulsar
