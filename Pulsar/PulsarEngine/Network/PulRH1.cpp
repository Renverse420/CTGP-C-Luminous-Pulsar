#include <kamek.hpp>
#include <MarioKartWii/RKNet/RKNetController.hpp>
#include <MarioKartWii/RKNet/RH1.hpp>
#include <MarioKartWii/GlobalFunctions.hpp>
#include <SlotExpansion/CupsConfig.hpp>
#include <SlotExpansion/BattleArenas.hpp>
#include <PulsarSystem.hpp>
#include <Network/Network.hpp>
#include <Network/PacketExpansion.hpp>
#include <Network/RemoteKarts.hpp>
#include <DirectJoin/LateJoin.hpp>

namespace Pulsar {
namespace Network {

//Fixes for spectating
void BeforeRH1Send(RKNet::PacketHolder<PulRH1>& packetHolder, PulRH1* packet, u32 len) {
    packetHolder.Copy(packet, len);

    if(System::sInstance->IsContext(PULSAR_CT)) { //CHECK if this only exists in races
        packetHolder.packetSize += sizeof(Network::PulRH1) - sizeof(RKNet::RACEHEADER1Packet); //this has been changed by copy so it's safe to do this
        packetHolder.packet->pulsarTrackId = static_cast<u16>(CupsConfig::sInstance->GetWinning());
        packetHolder.packet->variantIdx = CupsConfig::sInstance->GetCurVariantIdx();
    }
    //A custom battle arena runs on its slot's course id (SlotExpansion/BattleArenas.hpp), which is what the game put in the packet. A
    //console joining to watch has to know the place: ReturnCorrectId gives it to the live view, whose own race set-up finds the slot
    const CourseId place = BattleArenas::GetCurrentPlace();
    if(place != COURSEID_NONE) packetHolder.packet->trackId = static_cast<u8>(place);
}
kmCall(0x80655458, BeforeRH1Send);

//A racer's own send (RKNet::PacketMgr::CreateRH1AndExportRH1andUSERandRACEDATA), once per console of the room: r17 is that console's
//aid in its loop. The late join's state and the age of that console's packets go into the packet's spare bytes (DirectJoin/LateJoin.hpp,
//Network/RemoteKarts.hpp)
static void BeforeRH1SendRacer(RKNet::PacketHolder<PulRH1>& packetHolder, PulRH1* packet, u32 len) {
    register u32 aid;
    asm(mr aid, r17;);
    BeforeRH1Send(packetHolder, packet, len);
    DirectJoin::LateJoin::FillRaceHeader(*packetHolder.packet, static_cast<u8>(aid));
    AddPacketAge(*packetHolder.packet, static_cast<u8>(aid));
}
kmCall(0x806550e4, BeforeRH1SendRacer);

static void AfterRH1Reception(register u8* aidArrDest, const RKNet::PacketHolder<PulRH1>& holder, u32 len) {

    register RKNet::RH1Data* data;
    asm(subi data, aidArrDest, 0x20;); //offset of the array in data

    const PulRH1* packet = holder.packet;
    const u32 packetSize = holder.packetSize;
    CourseId track;
    u8 variantIdx = 0;
    if(packetSize == sizeof(PulRH1)) track = static_cast<CourseId>(packet->pulsarTrackId);
    else track = static_cast<CourseId>(packet->trackId);
    data->trackId = track;
    memcpy(aidArrDest, &packet->aidsBelongingToPlayerIds[0], len);
}
kmCall(0x806652d0, AfterRH1Reception);

//The game's own three functions that look through the racers' headers for one with a course take ids up to 66, its last. A console that joins to watch a battle on a place past
//that (0x44 to 0x7F) would get no battle type, team or select id, and its battle would be of a type that doesn't exist: a crash in its first frame. 127 in all of them (cmplwi)
kmWrite32(0x806646e4, 0x2804007f); //RH1Handler's battle type, 3 headers a round
kmWrite32(0x80664720, 0x2804007f);
kmWrite32(0x8066475c, 0x2804007f);
kmWrite32(0x80664798, 0x2804007f);
kmWrite32(0x80664504, 0x2800007f); //a player's team
kmWrite32(0x80664960, 0x2804007f); //the select id
kmWrite32(0x80664998, 0x2804007f);
kmWrite32(0x806649d0, 0x2804007f);
kmWrite32(0x80664a08, 0x2804007f);

//A course the race can be on: one of the game's tracks or the pack's, or an arena's place (SlotExpansion/BattleArenas.hpp)
static bool IsCourse(CourseId course) { return CupsConfig::sInstance->IsRaceTrack(course) || BattleArenas::IsArena(course); }

CourseId ReturnCorrectId(const RKNet::RH1Handler& rh1Handler) {
    CupsConfig* cupsConfig = CupsConfig::sInstance;
    const System* system = System::sInstance;
    for(int aid = 0; aid < 12; ++aid) {
        const RKNet::RH1Data& cur = rh1Handler.rh1Data[aid];
        const CourseId curTrack = cur.trackId;
        if(curTrack != 0xFFFFFFFF && IsCourse(curTrack) && cur.timer != 0) {
            PulsarId id;
            u8 variantIdx = 0;
            const RKNet::Controller* controller = RKNet::Controller::sInstance;
            const RKNet::RoomType roomType = controller->roomType; //only ever called when joining (this is used to correct liveview), therefore simply checkings roomtype is enough

            /*
                Every step here can legitimately be missing while joining: the buffer index
                is whatever the controller last used, the split pointer is null until a RACE
                packet arrives, and a vanilla sized RH1 has no variant byte at all.
            */
            bool isExpanded = false; //the racer sent Pulsar's RH1: its track is a PulsarId (AfterRH1Reception), with a variant
            u8 packetVariantIdx = 0;
            const u32 lastBufferUsed = controller->lastReceivedBufferUsed[aid][RKNet::PACKET_RACEHEADER1];
            if(lastBufferUsed < 2 && controller->splitReceivedRACEPackets[lastBufferUsed][aid] != nullptr) {
                const RKNet::PacketHolder<Network::PulRH1>* holder = controller->splitReceivedRACEPackets[lastBufferUsed][aid]->GetPacketHolder<Network::PulRH1>();
                if(holder != nullptr && holder->packet != nullptr && holder->packetSize == sizeof(Network::PulRH1)) {
                    isExpanded = true;
                    packetVariantIdx = holder->packet->variantIdx;
                }
            }
            const bool isRegional = roomType == RKNet::ROOMTYPE_VS_REGIONAL || roomType == RKNet::ROOMTYPE_JOINING_REGIONAL;
            //A friend room joined while it races (the late join, DirectJoin/LateJoin.hpp): its racers send Pulsar's RH1 in CT races,
            //a PulsarId, which converting as a game id would turn into another track for the game's own 32
            const bool isFroom = roomType == RKNet::ROOMTYPE_FROOM_HOST || roomType == RKNet::ROOMTYPE_FROOM_NONHOST;
            if(isRegional || (isFroom && isExpanded)) {
                id = static_cast<PulsarId>(curTrack);
                if(isExpanded) variantIdx = packetVariantIdx;
            }
            else id = CupsConfig::ConvertTrack_RealIdToPulsarId(curTrack);
            cupsConfig->SetWinning(id, variantIdx);
            return cupsConfig->GetCorrectTrackSlot();
        }
    }
    return COURSEID_NONE;
}
kmBranch(0x80664560, ReturnCorrectId);

//The engine class of the race under way, for a console that comes in to watch it (Pages::GlobeSearch::PrepareLiveView: a worldwide's, and a
//friend room's late join). The game takes it from the first race header whose track is one of its own (66 at most), so never in a race on a
//custom track, whose headers carry a PulsarId (AfterRH1Reception): the live view then kept the 100cc of Racedata::ResetScenarios, and a late
//join's races after it too (PulSELECT.cpp's SetModeTypes). The host's header first, then any other one with a track, as ReturnCorrectId finds it
static u8 GetEngineClass(const RKNet::RH1Handler& rh1Handler) {
    const RKNet::Controller* controller = RKNet::Controller::sInstance;
    const u8 hostAid = controller->subs[controller->currentSub].hostAid;
    for(int i = -1; i < 12; ++i) {
        const u32 aid = i < 0 ? hostAid : static_cast<u32>(i);
        if(aid >= 12) continue;
        const RKNet::RH1Data& cur = rh1Handler.rh1Data[aid];
        const CourseId curTrack = cur.trackId;
        if(curTrack != 0xFFFFFFFF && IsCourse(curTrack) && cur.timer != 0 && cur.engineClass != 0) return cur.engineClass;
    }
    return 0;
}
kmBranch(0x80664a3c, GetEngineClass);

const u8* GetRH1aidArray(const RKNet::RH1Handler& rh1) {
    for(int i = 0; i < 12; ++i) {
        const RKNet::RH1Data& cur = rh1.rh1Data[i];
        const CourseId curTrack = cur.trackId;
        if(curTrack != 0xFFFFFFFF && IsCourse(curTrack)) return &cur.aidsBelongingToPlayer[0];
    }
    return nullptr;
}
kmBranch(0x80664b34, GetRH1aidArray);


static bool IsThereAValidId() {
    const RKNet::RH1Handler* rh1 = RKNet::RH1Handler::sInstance;
    bool isValid = false;
    for(int i = 0; i < 12; ++i) {
        const RKNet::RH1Data& cur = rh1->rh1Data[i];
        const CourseId curTrack = cur.trackId;
        if(curTrack != 0xFFFFFFFF && IsCourse(curTrack)) {
            isValid = true;
            break;
        }
    }
    return isValid;
}
kmCall(0x806643a4, IsThereAValidId);
kmCall(0x80664080, IsThereAValidId);
kmWrite32(0x80664084, 0x2C030000); //change comparison from r0 to r3

kmWrite32(0x8066529c, 0x60000000); //preserve packetholder in r4
//kmWrite32(0x806652b4, 0x60000000); //nop track store




}//namespace Network
}//namespace Pulsar

