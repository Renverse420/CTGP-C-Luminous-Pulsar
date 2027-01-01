#ifndef _PUL_NETWORK_EXPANSION_
#define _PUL_NETWORK_EXPANSION_

#include <MarioKartWii/RKNet/RKNetController.hpp>
#include <MarioKartWii/RKNet/SELECT.hpp>
#include <MarioKartWii/RKNet/EVENT.hpp>
#include <MarioKartWii/RKNet/ROOM.hpp>
#include <MarioKartWii/RKNet/ITEM.hpp>
#include <MarioKartWii/RKNet/RACEDATA.hpp>
#include <MarioKartWii/RKNet/RH1.hpp>
#include <MarioKartWii/RKNet/RH2.hpp>
#include <MarioKartWii/RKNet/USER.hpp>

/*
Each section has its own way of transmitting the extra data for now:
-SELECT and ROOM use BeforeSend/AfterReception hooks, located at the Export/Import functions of the respective Handlers
-RH1 is done on the fly
*/

namespace Pulsar {
namespace Network {

#pragma pack(push, 1)
struct PulPlayerData { //SELECT struct
    u16 pulCourseVote; //0x0 swapped with rank
    u16 sumPoints; //0x2
    u8 character; //0x4
    u8 kart; //0x5
    u8 prevRaceRank; //0x6 swapped with coursevote
    u8 starRank; //0x8 1st bit of 2nd p is also used to specify customPacket
}; //total size 0x8
size_assert(PulPlayerData, 0x8);


struct PulRH1 : public RKNet::RACEHEADER1Packet {

    //Pulsar data
    u16 pulsarTrackId; //current
    u8 variantIdx;

    //HAW Vote
    u8 chooseNextStatus;
    bool hasTrack;
    u16 nextTrack; //PulsarId

    //KOStats
    u16 timeInDanger;
    u8 almostKOdCounter;
    u8 finalPercentageSum; //to be divided by racecount at the end of the GP

};
struct PulRH2 : public      RKNet::RACEHEADER2Packet {};
struct PulROOM : public     RKNet::ROOMPacket {

    //Generic ROOM settings
    u32 hostSystemContext; //System's context but with just gamemodes taken from the settings
    u8 raceCount;

    // Track blocking
    u8 blockedTrackCount;  // Number of valid entries in blockedTracks (up to MAX_TRACK_BLOCKING)
    u8 curBlockingArrayIdx;  // Current write index in circular buffer
    //liveGameModeMark | the host's Game Mode (HostGameMode) as it is now, in every ROOM packet the host sends, for the friend room's mode
    //bubble (UI::ExpFroom); was padding: older builds leave whatever was in the buffer here, hence the mark
    u8 liveGameMode;
    u16 blockedTracks[12];  // PulsarId array (up to MAX_TRACK_BLOCKING tracks)

    // Squadre estese: 4 bit per playerIdx, 12 giocatori = 48 bit = 6 byte
    u8 extendedTeams[6];
};

//The same packet with one player of the friend room's table of GPs as the host changed them (UI::RoomTable::WriteChange), in the places of
//a PulROOM that only its start and team packets use, so never on those. Older betas only look at liveGameMode here. It has to stay shorter
//than the vote's SELECTPacket: the vote takes everything from that length on as a vote (ROOM and SELECT share their buffers, and the last
//packet of the room is still there when the vote starts), and a player joining the room tells by it where the host is (LateJoin's FindHost)
struct PulROOMTable : public RKNet::ROOMPacket {
    u16 checksum; //of everything after it
    u16 revision; //the change's number
    u8 place; //the player's aid << 4 | their slot on that console
    u8 changes; //UI::RoomTable::Player::changes: which of the points and the name below count
    u8 gpCount; //the host's table's
    u8 liveGameMode; //0xb, PulROOM's
    u16 miiHash; //of the Mii's create id, 0 without a Mii
    s16 points[3];
    u16 name[16]; //without an end if it has 16 letters
}; //0x34

enum SELECTComboStatus {
    SELECT_COMBO_DISABLED,
    SELECT_COMBO_ENABLED,
    SELECT_COMBO_SELECTING,
    SELECT_COMBO_SELECTED,
    SELECT_COMBO_WAITING_FOR_START,

    SELECT_COMBO_HOST_START,

};

struct PulSELECT : public RKNet::SELECTPacket {

    u16 pulVote; //0x38 no need for 2, they're guaranteed to be the same
    u16 pulWinningTrack; //0x3a
    u8 variantIdx; //0x3c

    /*Sole reason these are here and not in ROOM is for easy additions of these gamemodes to public rooms (regionals) since ROOM does not exist there*/
    //OTT Settings
    u8 allowChangeComboStatus;

    //KOSettings
    u8 koPerRace;
    u8 racesPerKO;
    bool alwaysFinal;

    // Variant each local player picked for their vote. The host needs it to decide the
    // winning variant; without it every online race falls back to a random one.
    u8 voteVariantIdx[2];

    // Track blocking sync for regional rooms (late joiner support)
    u8 blockedTrackCount;  // Number of valid entries in blockedTracks
    u8 curBlockingArrayIdx;  // Current write index in circular buffer
    u8 comboMark; //comboAfterVoteMark: this console can pick its combo after the vote in every mode. Was padding: an older beta has whatever was there
    u16 blockedTracks[12];  // PulsarId array (up to MAX_TRACK_BLOCKING tracks)

    //the sender's license's VR and BR, up to 1,000,000 (Network/Rating/PlayerRating.hpp); 0 = it sent none
    u32 vr;
    u32 br;
};

const u8 liveGameModeMark = 0xA0; //PulROOM::liveGameMode's high 4 bits
const u8 comboAfterVoteMark = 0xC5; //PulSELECT::comboMark

//What the host's vote packets say for the whole Grand Prix. Another console can host the room from one vote to the next (HostSwitch.hpp): it says the same then, not its own settings'
void NoteGPRules(const PulSELECT& host, bool isKO); //at each vote, once everybody's packets are there
void ForgetGPRules(); //a new one starts

struct PulRACEDATA : public RKNet::RACEDATAPacket {};
struct PulUSER : public     RKNet::USERPacket {};
struct PulITEM : public     RKNet::ITEMPacket {};
struct PulEVENT : public    RKNet::EVENTPacket {}; //NOT RECOMMENDED as this has variable length
#pragma pack(pop)

static_assert(sizeof(PulROOM) < sizeof(PulSELECT), "ROOM SELECT");
static_assert(sizeof(PulROOMTable) > sizeof(PulROOM) && sizeof(PulROOMTable) < sizeof(RKNet::SELECTPacket), "ROOM SELECT: told apart by their lengths");

#pragma pack(push, 1) //the game's own code reads the fields behind the packets, at the places noted there; the packets' size is odd for a pointer
class ExpSELECTHandler {
public:

    static ExpSELECTHandler& Get() { return *reinterpret_cast<ExpSELECTHandler*>(RKNet::SELECTHandler::sInstance); };
    static void DecideTrack(ExpSELECTHandler& self);

    //Variant a given player attached to their vote, local slots included
    u8 GetVoteVariantIdx(u8 aid, u8 hudSlotId) const;

    RKNet::OnlineMode  mode; //from page 0x90 OnInit SectionId Switch
    u32 unknown_0x4;
    PulSELECT toSendPacket; //0x8
    PulSELECT* receivedPackets; //sizeof(PulSELECT) + 0x8

    u8 padding[0x2e0 - (sizeof(PulSELECT) + 0x8 + 4)];

    u8 lastSentToAid; //0x2e0
    u8 unknown_0x2e4[7];
    u64 lastSentTime; //0x2e8
    u64 lastReceivedTimes[12]; //0x2f0
    u64 unknown_0x350[12]; //0x350
    u32 unknown_0x3b0[12]; //0x3b0
    u32 hasNewSELECT; //0x3e0 bitflag
    u32 hasNewRACEHEADER_1; //0x3e4 bitflag
    u32 aidsWithAccurateRaceSettings; //0x3e8
    u32 aidsWithAccurateAidPidMap; //0x3ec
    u32 aidsThatHaveVoted; //0x3f0
    u8 unknown_0x3F4[4];
};
#pragma pack(pop)
static_assert(sizeof(ExpSELECTHandler) == 0x3f8, "the game's SELECTHandler");

u8 GetLastRecvSECTIONSize(u8 aid, u8 sectionIdx);

}//namespace Network
}//namespace Pulsar

#endif