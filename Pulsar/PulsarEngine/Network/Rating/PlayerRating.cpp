#include <kamek.hpp>
#include <MarioKartWii/Race/RaceData.hpp>
#include <MarioKartWii/Race/RaceInfo/RaceInfo.hpp>
#include <MarioKartWii/RKNet/RKNetController.hpp>
#include <MarioKartWii/RKNet/USER.hpp>
#include <MarioKartWii/RKSYS/RKSYSMgr.hpp>
#include <MarioKartWii/System/Rating.hpp>
#include <MarioKartWii/UI/Page/Other/SELECTStageMgr.hpp>
#include <MarioKartWii/UI/Section/SectionParams.hpp>
#include <PulsarSystem.hpp>
#include <Network/PacketExpansion.hpp>
#include <Network/Rating/PlayerRating.hpp>
#include <Network/Rating/VRating.hpp>

//Ported from Retro Rewind (github.com/Retro-Rewind-Team/rr-pulsar, GPLv3): see PlayerRating.hpp
namespace Pulsar {
namespace Network {

static const u32 regularRegion = 0x29A; //the regional rooms' own (ExpWFCModeSel); 0x29B is Online TT's

static RKSYS::LicenseMgr& GetLicense() {
    RKSYS::Mgr* save = RKSYS::Mgr::sInstance;
    return save->licenses[save->curLicenseId];
}

/*
32-bit points. The game keeps a Rating's points in a u16 at +4, with 2 bytes of padding after it: each of these instructions read or
wrote that halfword, and now the word it and the padding make (big endian, so a halfword access would only see the high half).
*/
//Rating::AddPoints clamps to 1-9999
static void AddRatingPoints(Rating& rating, s32 change) {
    const s64 total = static_cast<s64>(rating.points) + change;
    if(total < 1) rating.points = 1;
    else if(total > VRating::maxRating) rating.points = VRating::maxRating;
    else rating.points = static_cast<u32>(total);
}
kmBranch(0x8052d270, AddRatingPoints);

kmWrite32(0x805444e0, 0x90030004); //stw r0, 4(r3): Rating's constructor, 5000
//the license's VR (+0x9018) and BR (+0x9020)
kmWrite32(0x805441e8, 0x90039018); //stw r0, -0x6fe8(r3): LicenseMgr's constructor
kmWrite32(0x805441f4, 0x90039020); //stw r0, -0x6fe0(r3)
kmWrite32(0x80545c08, 0x80040004); //lwz r0, 4(r4): LicenseMgr::SetVR
kmWrite32(0x80545c0c, 0x90039018); //stw r0, -0x6fe8(r3)
kmWrite32(0x80545c34, 0x80040004); //lwz r0, 4(r4): LicenseMgr::SetBR
kmWrite32(0x80545c38, 0x90039020); //stw r0, -0x6fe0(r3)
//a race's players (RacedataPlayer::rating, its points at +0xe8)
kmWrite32(0x8052d9f0, 0x909e00e8); //stw r4, 0xe8(r30): the constructor, 5000
//the copies of a player: lwz then stw at +0xe8
kmWrite32(0x8052e344, 0x80c400e8); //r6, from r4 to r3
kmWrite32(0x8052e348, 0x90c300e8);
kmWrite32(0x805304c4, 0x80c300e8); //r6, from r3 to r4
kmWrite32(0x805304c8, 0x90c400e8);
kmWrite32(0x8053078c, 0x810600e8); //r8, from r6 to r5
kmWrite32(0x80530790, 0x910500e8);
kmWrite32(0x80531264, 0x80e400e8); //r7, from r4 to r5
kmWrite32(0x80531268, 0x90e500e8);
kmWrite32(0x80531524, 0x80c400e8); //r6, from r4 to r3
kmWrite32(0x80531528, 0x90c300e8);
kmWrite32(0x80531bfc, 0x80c400e8); //r6, from r4 to r3
kmWrite32(0x80531c00, 0x90c300e8);
//the menus' scenario players (+0xd00 from a player's row), filled for a race (PrepareRace) and for spectators; SELECT then has the
//full ones (ImportRaceRatings)
kmWrite32(0x806514e8, 0x90030d00); //stw r0, 0xd00(r3)
kmWrite32(0x80651504, 0x90030d00);
kmWrite32(0x80651514, 0x91c30d00); //stw r14, 0xd00(r3)
kmWrite32(0x8060a1f8, 0x90030d00); //live view
kmWrite32(0x8060a218, 0x90030d00);
kmWrite32(0x8060a228, 0x93430d00); //stw r26, 0xd00(r3)
kmWrite32(0x8060a318, 0x93430d00);

//After a race, its rating goes to the license (Pages::SELECTStageMgr, 8064f6b4 VR and 8064f744 BR): the clamps in between are skipped,
//the race's is clamped already. The game's own lis r4 at 8064f700 and 8064f790 is kept, the disc fills it in: it was written here as 0x809c until
//2026-12-19, which is right on every disc but the Korean one (0x809b), where every worldwide race ended in a crash on the results page
kmWrite32(0x8064f6d0, 0x80c50d00); //lwz r6, 0xd00(r5)
kmWrite32(0x8064f6d4, 0x4800002c); //b 0x8064f700
kmWrite32(0x8064f704, 0x60000000); //was lhz r6, the clamped one
kmWrite32(0x8064f73c, 0x90c49018); //stw r6, -0x6fe8(r4)
kmWrite32(0x8064f760, 0x80c50d00);
kmWrite32(0x8064f764, 0x4800002c); //b 0x8064f790
kmWrite32(0x8064f794, 0x60000000);
kmWrite32(0x8064f7cc, 0x90c49020); //stw r6, -0x6fe0(r4)
kmWrite32(0x8064f85c, 0x80840d00); //lwz r4, 0xd00(r4): the friends' records, still at most 9999 there
kmWrite32(0x8064f894, 0x80840d00);

//the WFC menu, the license records and the race results
kmWrite32(0x8064c35c, 0x80039018); //lwz r0, -0x6fe8(r3)
kmWrite32(0x8064c418, 0x80039020); //lwz r0, -0x6fe0(r3)
kmWrite32(0x8085fc90, 0x80039018);
kmWrite32(0x8085fcb8, 0x80039020);
kmWrite32(0x8085d3d4, 0x82460110); //lwz r18, 0x110(r6)
kmWrite32(0x8085d41c, 0x80040d00); //lwz r0, 0xd00(r4)

//what goes to the server, the friends and the room: the room search and the USER packet below cap it where the field is a u16
kmWrite32(0x806519e4, 0x80039018);
kmWrite32(0x80651a1c, 0x80039020);
kmWrite32(0x80659494, 0x80049018);
kmWrite32(0x806597c8, 0x80049018);
kmWrite32(0x806594d4, 0x80039020);
kmWrite32(0x80659808, 0x80039020);
kmWrite32(0x8065fc7c, 0x80a39018); //lwz r5, -0x6fe8(r3)
kmWrite32(0x8065fcb4, 0x80a39020);
kmWrite32(0x80661b1c, 0x80039018);
kmWrite32(0x80661b8c, 0x80039018);
kmWrite32(0x80673544, 0x80049018);
kmWrite32(0x8067354c, 0x80049020);

/*
The USER packet's VR and BR (USERHandler::SetSendVR, SetSendBR and CreateSendPacket): the server turns down more than 30000 there
*/
static const u32 maxUserRating = 30000;

static u16 GetUserRating(u32 points) {
    if(points < 1) return 1;
    return points > maxUserRating ? maxUserRating : points;
}

static void SetUserRatings(RKNet::USERHandler& handler) {
    const RKSYS::LicenseMgr& license = GetLicense();
    handler.toSendPacket.vr = GetUserRating(license.vr.points);
    handler.toSendPacket.br = GetUserRating(license.br.points);
}
kmBranch(0x80662d80, SetUserRatings);
kmBranch(0x80662dc4, SetUserRatings);
kmWrite32(0x80663154, 0x7fe3fb78); //mr r3, r31: the handler
kmCall(0x80663158, SetUserRatings);

/*
Public rooms: the game searches for VR within a range of the player's (RatingRangeMaker), at most 9999, and lists its room with the
USER packet's VR. The search now takes any VR, and the room has the full one.
*/
static void UpdateRoomRatings(RKNet::Controller* controller) {
    controller->UpdateSubsAndVR(); //the USER packet's
    if(!RKNet::USERHandler::sInstance->isInitialized) return;
    const RKSYS::LicenseMgr& license = GetLicense();
    controller->vr = license.vr.points;
    controller->br = license.br.points;
}
kmCall(0x80657990, UpdateRoomRatings);

static int FormatRatingSearch(char* dest, u32 size, const char* format, const char* key) { //format: "%s > %d and %s < %d"-like
    return snprintf(dest, size, format, key, 1, key, static_cast<int>(VRating::maxRating));
}
kmWrite32(0x8065929c, 0x480000b0); //b 0x8065934c: VR, past the range
kmCall(0x80659374, FormatRatingSearch);
kmWrite32(0x8065937c, 0x480000b0); //b 0x8065942c: BR
kmCall(0x80659454, FormatRatingSearch);

u32 GetLicenseRating(bool isBattle) {
    const RKSYS::LicenseMgr& license = GetLicense();
    return isBattle ? license.br.points : license.vr.points;
}

u32 GetPlayerRating(u8 aid, bool isBattle, u32 fallback) {
    if(aid >= 12) return fallback;
    const RKNet::Controller* controller = RKNet::Controller::sInstance;
    if(aid == controller->subs[controller->currentSub].localAid) {
        const RKSYS::LicenseMgr& license = GetLicense();
        return isBattle ? license.br.points : license.vr.points;
    }
    if(RKNet::SELECTHandler::sInstance == nullptr) return fallback; //not voting: no SELECT packets
    const PulSELECT& packet = ExpSELECTHandler::Get().receivedPackets[aid];
    const u32 points = isBattle ? packet.br : packet.vr;
    if(points == 0) return fallback;
    return points > VRating::maxRating ? VRating::maxRating : points;
}

//Pages::SELECTStageMgr::PrepareRace: the menus' players had the USER packet's
static void ImportRaceRatings(SectionParams& params) {
    params.CopyMiisToRacedata(); //the call replaced
    const ExpSELECTHandler& handler = ExpSELECTHandler::Get();
    const bool isBattle = handler.mode == RKNet::ONLINEMODE_PUBLIC_BATTLE;
    if(!isBattle && handler.mode != RKNet::ONLINEMODE_PUBLIC_VS) return;

    const RKNet::Controller* controller = RKNet::Controller::sInstance;
    RacedataPlayer* players = Racedata::sInstance->menusScenario.players;
    u8 lastAid = 0xFF;
    for(int playerId = 0; playerId < 12; ++playerId) {
        const u8 aid = controller->aidsBelongingToPlayerIds[playerId];
        if(aid >= 12 || aid == lastAid) continue; //a guest keeps its own
        lastAid = aid;
        Rating& rating = players[playerId].rating;
        rating.points = GetPlayerRating(aid, isBattle, rating.points);
    }
}
kmCall(0x806515a8, ImportRaceRatings);

//The room's player list (Pages::VR::FillVRControl), a player's number: the list has its USER packet's. r3 is the page + 12 * the player,
//so that its infos[0] is the player's; -1 shows "----"
static u32 GetShownVR(const Pages::SELECTStageMgr& stageMgrAtPlayer) {
    const PlayerInfo& info = stageMgrAtPlayer.infos[0];
    const u32 vr = info.vr == 0xFFFF ? 0xFFFFFFFF : info.vr;
    return info.hudSlotid == 0 ? GetPlayerRating(info.aid, false, vr) : vr;
}
kmCall(0x8064ac58, GetShownVR);
kmWrite32(0x8064ac64, 0x2c00ffff); //cmpwi r0, -1, where it was cmplwi r0, 0xffff
static u32 GetShownBR(const Pages::SELECTStageMgr& stageMgrAtPlayer) {
    const PlayerInfo& info = stageMgrAtPlayer.infos[0];
    const u32 br = info.br == 0xFFFF ? 0xFFFFFFFF : info.br;
    return info.hudSlotid == 0 ? GetPlayerRating(info.aid, true, br) : br;
}
kmCall(0x8064ac8c, GetShownBR);
kmWrite32(0x8064ac98, 0x2c00ffff);

/*
The race's results (RaceScene's end, 8052e9cc): for each player, the sum of the changes against each other player, as an s16, then
Rating::AddPoints. In public VS the changes are Retro Rewind's, in hundredths of a point: 11 opponents at 24 points still fit.
*/
static const s32 changePrecision = 100;
static const u32 maxRaceLoss = 210; //points a race costs at most

static float EvaluateChange(float difference) { //the game's curve, stretched from a difference of 9998 to one of 749900, times 10 / 3
    float sample = 749900.0f + difference;
    if(sample < 0.0f) sample = 0.0f;
    else if(sample > 1499800.0f) sample = 1499800.0f;
    return Rating::EvaluateCurve(sample * 0.0000020004f) * (10.0f / 3.0f);
}

static s16 GetGain(const Rating& player, const Rating& opponent) { //8052d118's, against a player this one beat
    const Racedata* racedata = Racedata::sInstance;
    const s32 difference = static_cast<s32>(opponent.points) - static_cast<s32>(player.points);
    if(racedata->racesScenario.settings.gamemode != MODE_PUBLIC_VS) return static_cast<s16>(Rating::CalcPoints(difference, true));

    float gain = EvaluateChange(static_cast<float>(difference));
    if(gain < 1.0f) gain = 1.0f;
    else if(gain > 24.0f) gain = 24.0f;
    //less and less from 150,000, a tenth from 850,000
    if(player.points >= 850000) gain *= 0.1f;
    else if(player.points > 150000) gain *= 1.0f - 0.9f * ((player.points - 150000) / 700000.0f);

    //in the regular region, 15% for a player above 75,000 whose opponents' average is below 30,000, and 75,000 below its own
    if(System::sInstance->netMgr.region == regularRegion && player.points > 75000) {
        const u32 playerCount = racedata->racesScenario.playerCount;
        u32 opponentsTotal = 0;
        for(u32 i = 0; i < playerCount; ++i) {
            const Rating& cur = racedata->menusScenario.players[i].rating;
            if(&cur != &player) opponentsTotal += cur.points;
        }
        const u32 opponentCount = playerCount - 1;
        if(opponentsTotal <= (player.points - 75000) * opponentCount && opponentsTotal <= 30000 * opponentCount) gain *= 0.15f;
    }
    return static_cast<s16>(gain * changePrecision + 0.5f);
}
kmCall(0x8052eb1c, GetGain);

static s16 GetLoss(const Rating& player, const Rating& opponent) { //8052d1c0's, against a player that beat this one
    const s32 difference = static_cast<s32>(opponent.points) - static_cast<s32>(player.points);
    if(Racedata::sInstance->racesScenario.settings.gamemode != MODE_PUBLIC_VS) {
        return static_cast<s16>(Rating::CalcPoints(difference, false));
    }
    float loss = EvaluateChange(-16.0f * static_cast<float>(difference));
    if(loss > 19.0f) loss = 19.0f;
    return -static_cast<s16>(loss * changePrecision + 0.5f);
}
kmCall(0x8052eb5c, GetLoss);

static float LimitChange(float change) { //Retro Rewind also multiplies it by its events' multiplier, from its server: none here
    const GameMode mode = Racedata::sInstance->racesScenario.settings.gamemode;
    if(mode != MODE_PUBLIC_VS && mode != MODE_PUBLIC_BATTLE) return change;
    if(mode == MODE_PUBLIC_VS && change < 0.0f && change >= -1.01f) return 0.0f;
    if(change < -static_cast<float>(maxRaceLoss)) return -static_cast<float>(maxRaceLoss);
    return change;
}

static void ApplyRaceChange(Rating& rating, s32 change) { //8052ec7c, change = the sum
    const RacedataScenario& scenario = Racedata::sInstance->racesScenario;
    if(scenario.settings.gamemode != MODE_PUBLIC_VS) {
        AddRatingPoints(rating, static_cast<s32>(LimitChange(static_cast<float>(change))));
        return;
    }

    //alone in the room, or first and the only one to finish: a point less with 4 players or more, nothing otherwise
    const RKNet::Controller* controller = RKNet::Controller::sInstance;
    const Raceinfo* raceInfo = Raceinfo::sInstance;
    bool hasWinner = false;
    bool hasOther = false;
    for(int i = 0; i < scenario.playerCount; ++i) {
        const RaceinfoPlayer* player = raceInfo->players[i];
        const Timer* finish = player->raceFinishTime;
        if(finish->minutes == 0 && finish->seconds == 0 && finish->milliseconds == 0) continue;
        if(player->position == 1) hasWinner = true;
        else {
            hasOther = true;
            break;
        }
    }
    if(controller->subs[controller->currentSub].connectionCount <= 1 || (hasWinner && !hasOther)) {
        AddRatingPoints(rating, scenario.playerCount >= 4 ? -1 : 0);
        return;
    }

    float delta = static_cast<float>(change) / changePrecision;
    const float points = static_cast<float>(rating.points);
    if(delta < 0.0f && rating.points < 15000) delta /= 7.5f - 6.5f * (points / 15000.0f); //down to a 7.5th of the loss at 0
    delta = LimitChange(delta);
    if(delta < 0.0f && rating.points < 50000) { //at most 209 points at 50,000, 50 at 15,000, less and less below
        float lossCap = -50.0f - 159.0f * ((points - 15000.0f) / 35000.0f);
        if(lossCap > 0.0f) lossCap = 0.0f;
        if(delta < lossCap) delta = lossCap;
    }
    const s32 next = static_cast<s32>(points + delta);
    AddRatingPoints(rating, next - static_cast<s32>(rating.points));
}
kmCall(0x8052ec7c, ApplyRaceChange);

/*
The game takes what a disconnection would cost at the start of a race (8085652c VR, 80856598 BR) and gives it back on the results page
(8085c21c, 8085c300). None of it here: the VR one at the start is already a nop (Race/WiiLinkCodes.cpp, by Bully), and without the
refund's, every race would end with that much more.
*/
kmWrite32(0x808565cc, 0x60000000); //BR, at the start
kmWrite32(0x8085c250, 0x60000000); //VR, back
kmWrite32(0x8085c334, 0x60000000); //BR, back

}//namespace Network
}//namespace Pulsar
