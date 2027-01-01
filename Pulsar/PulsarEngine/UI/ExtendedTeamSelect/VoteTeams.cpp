#include <kamek.hpp>
#include <UI/ExtendedTeamSelect/VoteTeams.hpp>
#include <UI/ExtendedTeamSelect/ExtendedTeamSelect.hpp>
#include <DirectJoin/DirectJoin.hpp>
#include <DirectJoin/LateJoin.hpp>
#include <Network/RoomTrailer.hpp>
#include <PulsarSystem.hpp>
#include <MarioKartWii/RKNet/RKNetController.hpp>
#include <MarioKartWii/UI/Section/SectionMgr.hpp>
#include <MarioKartWii/UI/Page/Other/SELECTStageMgr.hpp>
#include <MarioKartWii/UI/Page/Other/Votes.hpp>
#include <MarioKartWii/UI/Ctrl/CountDown.hpp>
#include <core/rvl/OS/OS.hpp>
#include <include/c_string.h>
#include <Network/PacketExpansion.hpp> //last: it leaves 1-byte packing on for the headers it brings

//See VoteTeams.hpp

namespace Pulsar {
namespace UI {
namespace VoteTeams {

static const float voteSeconds = 60.0f; //the game's own vote has 30
//Retro WFC: the host's console removes whoever hasn't voted 90 seconds after its own vote began (Network/RoomTrailer.hpp)
static const float hostSeconds = 80.0f;
static const float leastSeconds = 20.0f;

static bool s_areOpen = false;
static bool s_isHost = false;
static u16 s_newcomers = 0; //the host's: the consoles that came in during the race, a bit each
static u16 s_secondPlayersSent = 0; //FillPacket: the consoles whose last packet had the second players' teams, a bit each
static u8 s_voteRowTeams[12]; //Stage Votes: the team each player's row was last colored for (UpdateVoteRows)

//A friend room's vote that Extended Teams has a part in: a race's or a battle's (the game's own red and blue race never does), and not a
//knockout's
static bool IsTeamsVote() {
    const System* system = System::sInstance;
    const u32 id = SectionMgr::sInstance->curSection->sectionId;
    if(id < SECTION_P1_WIFI_FROOM_VS_VOTING || id > SECTION_P2_WIFI_FROOM_COIN_VOTING) return false;
    if((id - SECTION_P1_WIFI_FROOM_VS_VOTING) % 4 == 1) return false; //VS, team VS, balloon, coin; then the same for two players
    return system->IsContext(PULSAR_EXTENDEDTEAMS) && !system->IsContext(PULSAR_MODE_KO);
}

static void Open(bool isHost) {
    s_areOpen = true;
    s_isHost = isHost;
    ExtendedTeamManager::sInstance->ForgetGonePlayers(); //their places in the list may be needed for the newcomers
}

void OnVoteStart() {
    s_areOpen = false;
    s_isHost = false;
    s_newcomers = 0;
    s_secondPlayersSent = 0;
    memset(s_voteRowTeams, 0xFF, sizeof(s_voteRowTeams));
    if(!IsTeamsVote()) return;
    const u32 newcomers = DirectJoin::LateJoin::GetNewcomers(); //0 on any console but the host's
    if(newcomers == 0) return;
    s_newcomers = static_cast<u16>(newcomers);
    Open(true);
    DirectJoin::LateJoin::GiveNewcomersTeamsNow();
    OS::Report("Vote: someone came in during the race (consoles %04x), the teams can be changed\n", newcomers);
}

bool AreOpen() { return s_areOpen; }
bool CanChange() { return s_areOpen && s_isHost; }

static const PlayerInfo* GetPlayer(u32 playerId) {
    const Pages::SELECTStageMgr* stage = SectionMgr::sInstance->curSection->Get<Pages::SELECTStageMgr>();
    if(stage == nullptr || playerId >= 12) return nullptr;
    return &stage->infos[playerId];
}

bool IsNewcomer(u32 playerId) {
    const PlayerInfo* player = GetPlayer(playerId);
    return player != nullptr && (s_newcomers >> player->aid & 1) != 0;
}

ExtendedTeamID GetTeam(u32 playerId) {
    const PlayerInfo* player = GetPlayer(playerId);
    if(player == nullptr) return TEAM_COUNT;
    return ExtendedTeamManager::sInstance->GetPlayerTeamByAID(player->aid, player->hudSlotid);
}

void SetTeam(u32 playerId, ExtendedTeamID team) {
    const PlayerInfo* player = GetPlayer(playerId);
    if(player == nullptr || !CanChange()) return;
    ExtendedTeamManager::sInstance->SetTeamByAID(player->aid, player->hudSlotid, team);
}

/*
    The teams in the host's packets, 4 bits a player (15: no such player):
    - in battleTypeAndTeams, under its top bit, the battle's type: a mark, whose teams these are (each console's first player's, or its
      second one's: in turn if a console has two), and those of consoles 0 to 5. The game has its red and blue teams in the low 24 bits,
      which nobody reads in an Extended Teams room (a VS race has none, a battle's are left out: ExtendedTeamBattle.cpp's GetBattleTeam),
      and nothing in the rest;
    - in koPerRace, racesPerKO and alwaysFinal those of consoles 6 to 11: only a knockout reads these (Gamemodes/KO/KOMisc.cpp).
    Not while the packet's phase is 0: the other consoles copy battleTypeAndTeams from it then, and the host waits until each of them sends
    the same back (ProcessNewPacketVoting, PulSELECT.cpp). A guest leaves that phase with the host's first packet of a later one.
*/
static const u32 battleTypeBit = 0x80000000;
static const u32 markMask = 0x3F << 25;
static const u32 mark = 0x2D << 25;
static const u32 secondPlayersBit = 1 << 24;
static_assert(TEAM_COUNT == 15, "A team fits in 4 bits, and so does none");

bool FillPacket(Network::PulSELECT& copy, const Network::PulSELECT& packet, u8 destAid) {
    if(!CanChange() || packet.phase == 0) return false;
    const RKNet::Controller* controller = RKNet::Controller::sInstance;
    const RKNet::ControllerSub& sub = controller->subs[controller->currentSub];
    u32 playerCounts[12];
    bool hasSecondPlayers = false;
    for(u32 aid = 0; aid < 12; ++aid) {
        playerCounts[aid] = ExtendedTeamManager::GetPlayersAtConsole(sub, aid);
        if(playerCounts[aid] > 1) hasSecondPlayers = true;
    }
    u8 slot = 0;
    if(hasSecondPlayers) {
        s_secondPlayersSent ^= 1 << destAid;
        slot = s_secondPlayersSent >> destAid & 1;
    }
    u8 teams[12];
    for(u32 aid = 0; aid < 12; ++aid) {
        teams[aid] = TEAM_COUNT;
        if(slot < playerCounts[aid]) teams[aid] = static_cast<u8>(ExtendedTeamManager::sInstance->GetPlayerTeamByAID(static_cast<u8>(aid), slot));
    }
    memcpy(&copy, &packet, sizeof(Network::PulSELECT));
    u32 bits = (packet.battleTypeAndTeams & battleTypeBit) | mark;
    if(slot != 0) bits |= secondPlayersBit;
    for(u32 aid = 0; aid < 6; ++aid) bits |= teams[aid] << (aid * 4);
    copy.battleTypeAndTeams = bits;
    copy.koPerRace = static_cast<u8>(teams[6] | teams[7] << 4);
    copy.racesPerKO = static_cast<u8>(teams[8] | teams[9] << 4);
    reinterpret_cast<u8&>(copy.alwaysFinal) = static_cast<u8>(teams[10] | teams[11] << 4);
    return true;
}

void ReadPacket(Network::PulSELECT& packet, u8 aid, const Network::PulSELECT& own) {
    const u32 bits = packet.battleTypeAndTeams;
    if((bits & markMask) != mark || packet.phase == 0 || !IsTeamsVote()) return;
    const RKNet::Controller* controller = RKNet::Controller::sInstance;
    const RKNet::ControllerSub& sub = controller->subs[controller->currentSub];
    if(aid != sub.hostAid || aid == sub.localAid) return;
    if(!s_areOpen) {
        Open(false);
        OS::Report("Vote: someone came in during the race, the host can change the teams\n");
    }
    u8 teams[12];
    for(u32 i = 0; i < 6; ++i) teams[i] = bits >> (i * 4) & 0xF;
    const u8 rest[3] = { packet.koPerRace, packet.racesPerKO, reinterpret_cast<const u8&>(packet.alwaysFinal) };
    for(u32 i = 0; i < 6; ++i) teams[6 + i] = rest[i / 2] >> (i % 2 * 4) & 0xF;
    const u8 slot = (bits & secondPlayersBit) != 0 ? 1 : 0;
    for(u32 i = 0; i < 12; ++i) {
        if(teams[i] < TEAM_COUNT) ExtendedTeamManager::sInstance->SetTeamByAID(static_cast<u8>(i), slot, static_cast<ExtendedTeamID>(teams[i]));
    }
    //The rest of the code finds what the host's packets had before: this console has a copy of it since phase 0, and sends it itself
    packet.battleTypeAndTeams = own.battleTypeAndTeams != 0 ? own.battleTypeAndTeams : bits & battleTypeBit;
}

//The clock of every online vote, as the list of players comes up (Pages::SELECTStageMgr::OnResume). It's the whole vote's: the list, the cups and
//the tracks, and it starts once everybody's first packet of the vote is there. The game gives a room up when those, or the others' votes after the
//player's own, take three minutes: a minute's clock stays well below that. Retro WFC's own limit is nearer: there a vote for which the host had to
//wait long gets a shorter clock, on every console alike
static void StartClock(CountDown& countdown) {
    float seconds = voteSeconds;
    if(!DirectJoin::Mgr::IsActive()) {
        const float left = hostSeconds - 0.001f * static_cast<float>(Network::RoomTrailer::GetHostVoteMs());
        if(left < seconds) seconds = left > leastSeconds ? left : leastSeconds;
    }
    countdown.SetInitial(seconds);
}
kmCall(0x80650964, StartClock);

//Stage Votes (Pages::Vote::BeforeControlUpdate, each frame while the votes come in): a player who has voted may sit there while the host still
//changes the teams. A row gets its color as it fills (PageVote_FillVoteControl, ExtendedTeamSelectMisc.cpp), and here again when its team changes
static void UpdateVoteRows(Pages::Vote& page) {
    page.FillVotesCounter();
    if(!s_areOpen) return;
    for(u32 playerId = 0; playerId < 12; ++playerId) {
        const s32 row = static_cast<s32>(page.order[playerId]); //-1 until the player's vote is there
        if(row < 0 || row >= 12) continue;
        const ExtendedTeamID team = GetTeam(playerId);
        if(team == s_voteRowTeams[playerId]) continue;
        s_voteRowTeams[playerId] = static_cast<u8>(team);
        ExtendedTeamSelect::ChangeVRButtonColors(page.votes[row], team);
    }
}
kmCall(0x80643b60, UpdateVoteRows);

} //namespace VoteTeams
} //namespace UI
} //namespace Pulsar
