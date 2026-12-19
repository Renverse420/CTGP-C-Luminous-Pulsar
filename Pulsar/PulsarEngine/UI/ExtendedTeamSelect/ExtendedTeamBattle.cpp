#include <kamek.hpp>
#include <MarioKartWii/RKNet/RKNetController.hpp>
#include <MarioKartWii/RKNet/SELECT.hpp>
#include <MarioKartWii/UI/Section/SectionMgr.hpp>
#include <MarioKartWii/UI/Ctrl/CtrlRace/CtrlRaceBattlePoint.hpp>
#include <core/egg/mem/Heap.hpp>
#include <MarioKartWii/3D/Model/ModelDirector.hpp>
#include <MarioKartWii/UI/Page/Other/SELECTStageMgr.hpp>
#include <MarioKartWii/UI/Text/Text.hpp>
#include <MarioKartWii/UI/Text/FontMgr.hpp>
#include <MarioKartWii/Scene/GameScene.hpp>
#include <core/nw4r/lyt/ArcResourceAccessor.hpp>
#include <core/rvl/gx/GXStruct.hpp>
#include <core/rvl/OS/OSCache.hpp>
#include <UI/ExtendedTeamSelect/ExtendedTeamManager.hpp>
#include <UI/ExtendedTeamSelect/ExtendedTeamSelect.hpp>

class ObjBalloon { //a battle balloon (no header of its own)
public:
    ObjBalloon(u8 index, u8 team); //8086e224: its index among all of the race's balloons, its pool (0 red, 1 blue); 0x1e4 bytes
};

extern "C" void GXInitTexObj(GX::TexObj* obj, void* image, u16 width, u16 height, u32 format, u32 wrapS, u32 wrapT, bool mipmap); //801707f8

namespace Pulsar {
namespace UI {

/*
    Extended Teams in a friend room's Balloon Battle or Coin Runners (2026-12-13)

    The game's battles only know its two teams, red and blue: the team select page already came up for a battle, but the battle
    itself was the game's red and blue one under the six teams' colors. Here an Extended Teams battle is played with no game teams
    at all and the six teams on top, as an Extended Teams VS race is:
    - nobody gets a red or blue team (GetBattleTeam), and the race's team switch is off (Racedata_InitRace, ExtendedTeamSelectMisc.cpp).
      The game then protects nobody: every item and bump hits everyone, teammates included. That is team attack, on. The vote's
      checks that red and blue both have a player would end the room then (TeamMissingCheck, VoteTeamMissingCheck), and the battle's own
      "everyone left is in one team" end would end it as it starts (OneTeamLeftCheck).
    - the battle runs in the friend VS race section instead of the battle one (RemapSectionId): its HUD, with the battle's
      controls (FriendHUDBases), and its result pages, which the Extended Teams VS results already extend with the team totals.
      A battle's points still go to the results: the game adds a battle's score where a race adds its position's points
      (RacedataScenario::UpdatePoints reads the mode, not the section).
    - the HUD's red and blue totals stay hidden: nobody is in those two teams (LoadBattleTotalPoint).
    - a hit on a teammate scores nothing for the attacker, and stealing a balloon or coins from a teammate doesn't work, so a
      team can't farm points on its own players: the game's own friendly rules, which it applies when two players have the same
      team, applied to the six teams (TeammatesFlag). Unlike the game's friendly hits, a teammate who takes your last balloon still
      costs you the usual point, or a teammate could refill your balloons for free.
    - the balloons have the teams' colors (MakeBalloon, at the end), and so does the HUD's point counter (BattlePointMessage, 2026-12-14).
    - the voting screen lists its players one row each, since nobody has a red or blue team for its team layout (VotePlayersByTeam).
    Offline (asked the same day, "make offline battles use extended teams too"): every Balloon Battle and Coin Runners with the Extended Teams
    setting on, since the game's offline battles are always team battles (ExtendedTeamManager::IsActivated). The red and blue teams
    screen is skipped and the six teams are dealt as in offline Team VS, by the Offline Team Size setting; nobody gets a red or blue team
    (Racedata_InitRace, ExtendedTeamSelectMisc.cpp). The battle stays in its own section, with its own HUD and end menus, but its red and
    blue results are replaced by each player's points and the teams' totals (ExpSection::CreatePulPages, UI.cpp). The rest is as online:
    team attack on, the teammate rules (the offline balloon battle's own functions), the balloons' colors.
    Battles without Extended Teams are the game's.
*/

static bool IsExtendedTeamsRoom() {
    const RKNet::Controller* controller = RKNet::Controller::sInstance;
    if(controller == nullptr || !System::sInstance->IsContext(PULSAR_EXTENDEDTEAMS)) return false;
    return controller->roomType == RKNet::ROOMTYPE_FROOM_HOST || controller->roomType == RKNet::ROOMTYPE_FROOM_NONHOST;
}

static bool IsFriendBattleVote(SectionId id) {
    return id == SECTION_P1_WIFI_FROOM_BALLOON_VOTING || id == SECTION_P1_WIFI_FROOM_COIN_VOTING
        || id == SECTION_P2_WIFI_FROOM_BALLOON_VOTING || id == SECTION_P2_WIFI_FROOM_COIN_VOTING;
}

//SELECTStageMgr::SetModeTypes, the vote's copy of each player's team from the host's choice (SELECTHandler::GetTeam) into the race
//to come: no team at all in an Extended Teams battle, on every console alike, as in a VS race
static u32 GetBattleTeam(const RKNet::SELECTHandler* handler, u8 aid, u8 hudSlotId) {
    if(IsExtendedTeamsRoom() && IsFriendBattleVote(SectionMgr::sInstance->curSection->sectionId)) return TEAM_NONE;
    return handler->GetTeam(aid, hudSlotId);
}
kmCall(0x80651aa4, GetBattleTeam);
kmCall(0x80651aec, GetBattleTeam);

//SELECTStageMgr::AfterControlUpdate, right after SetModeTypes: a team vote ends the room when the red or the blue team has nobody
//(8065053c, its "li r4, 1"). In an Extended Teams battle both have nobody, and it goes on
static u32 IsTeamMissing() {
    return IsExtendedTeamsRoom() && IsFriendBattleVote(SectionMgr::sInstance->curSection->sectionId) ? 0 : 1;
}
asmFunc TeamMissingCheck() {
    ASM(
        nofralloc;
    stwu r1, -0x10(r1);
    mflr r0;
    stw r0, 0x14(r1);
    bl IsTeamMissing;
    mr r4, r3;
    lwz r0, 0x14(r1);
    mtlr r0;
    addi r1, r1, 0x10;
    blr;
        )
}
kmCall(0x80650550, TeamMissingCheck);

//Pages::Vote::BeforeControlUpdate does the same check on every frame of the vote (80643a84, its "li r7, 1"); r0 holds a result the code
//after it reads, so it is kept
asmFunc VoteTeamMissingCheck() {
    ASM(
        nofralloc;
    stwu r1, -0x20(r1);
    stw r0, 0x10(r1);
    mflr r0;
    stw r0, 0x24(r1);
    bl IsTeamMissing;
    mr r7, r3;
    lwz r0, 0x24(r1);
    mtlr r0;
    lwz r0, 0x10(r1);
    addi r1, r1, 0x20;
    blr;
        )
}
kmCall(0x80643a98, VoteTeamMissingCheck);

//An online battle ends at once when every player still in it has the same team, the other team being gone (GMDataOnlineBalloonBattle at
//8053c690, its "li r0, 1" at 8053c710 then queues the end of the race for everyone; online Coin Runners the same at 8053d67c). With
//nobody in a team, every Extended Teams battle ended as its countdown began: it never does there (a team alone can still fight itself)
static u32 IsEveryoneOneTeam() {
    return ExtendedTeamManager::IsBattleActivated() ? 0 : 1;
}
//r0 gets the answer; r8 (Racedata, read right after the balloon one) is kept
asmFunc OneTeamLeftCheck() {
    ASM(
        nofralloc;
    stwu r1, -0x20(r1);
    mflr r0;
    stw r0, 0x24(r1);
    stw r8, 0x10(r1);
    bl IsEveryoneOneTeam;
    mr r12, r3;
    lwz r8, 0x10(r1);
    lwz r0, 0x24(r1);
    mtlr r0;
    mr r0, r12;
    addi r1, r1, 0x20;
    blr;
        )
}
kmCall(0x8053c710, OneTeamLeftCheck);
kmCall(0x8053d67c, OneTeamLeftCheck);

//The friend VS race section stands in for the battle one when the section is made (Section::Init), so its pages are the VS ones
static u32 GetExtendedTeamsSectionId(u32 id) {
    if(!IsExtendedTeamsRoom()) return id;
    switch(id) {
        case SECTION_P1_WIFI_FRIEND_BALLOON:
        case SECTION_P1_WIFI_FRIEND_COIN:
            return SECTION_P1_WIFI_FRIEND_VS;
        case SECTION_P2_WIFI_FRIEND_BALLOON:
        case SECTION_P2_WIFI_FRIEND_COIN:
            return SECTION_P2_WIFI_FRIEND_VS;
    }
    return id;
}

//Replaces Section::Init's "mr r31, r4" (r4 the section's id, which Init stores right after): r31 and r4 get the id to use. r0, r3,
//r5 and r7 hold values Init uses next, so they are kept
asmFunc RemapSectionId() {
    ASM(
        nofralloc;
    stwu r1, -0x30(r1);
    stw r0, 0x10(r1);
    mflr r0;
    stw r0, 0x34(r1);
    stw r3, 0x14(r1);
    stw r5, 0x18(r1);
    stw r7, 0x1c(r1);
    mr r3, r4;
    bl GetExtendedTeamsSectionId;
    mr r4, r3;
    mr r31, r3;
    lwz r3, 0x14(r1);
    lwz r5, 0x18(r1);
    lwz r7, 0x1c(r1);
    lwz r0, 0x34(r1);
    mtlr r0;
    lwz r0, 0x10(r1);
    addi r1, r1, 0x30;
    blr;
        )
}
kmCall(0x80621e1c, RemapSectionId);

//The vote after such a battle: the game picks the vote of the section it comes from, the friend VS race one, so it asks for the VS vote
//(SectionMgr::SetNextSection, through Network/FriendRoomRegional.cpp's hook); the battle's own vote, of the battle being played, instead
SectionId ExtendedTeamManager::GetBattleNextSection(SectionId next) {
    if(!IsExtendedTeamsRoom() || Racedata::sInstance->menusScenario.settings.gamemode != MODE_PRIVATE_BATTLE) return next;
    const bool isCoin = Racedata::sInstance->menusScenario.settings.battleType == BATTLE_COIN;
    if(next == SECTION_P1_WIFI_FROOM_VS_VOTING) return isCoin ? SECTION_P1_WIFI_FROOM_COIN_VOTING : SECTION_P1_WIFI_FROOM_BALLOON_VOTING;
    if(next == SECTION_P2_WIFI_FROOM_VS_VOTING) return isCoin ? SECTION_P2_WIFI_FROOM_COIN_VOTING : SECTION_P2_WIFI_FROOM_BALLOON_VOTING;
    return next;
}

//The friend VS race HUDs' controls (one player, then two on a console): in an Extended Teams battle, the battle HUD's (0x8ce), the
//player's points, the time left, the map and the items, without the race's lap and position
static int FriendHUDBases() {
    return ExtendedTeamManager::IsBattleActivated() ? 0x8ce : 0x87e;
}
kmBranch(0x806336d0, FriendHUDBases);

static int FriendMultiHUDBases() {
    return ExtendedTeamManager::IsBattleActivated() ? 0x8ce : 0x87c;
}
kmBranch(0x80633640, FriendMultiHUDBases);

//RaceHUD::InitCtrlRaceBase, the red and blue teams' totals at the top: hidden, nobody plays in those teams
static void LoadBattleTotalPoint(CtrlRaceBattleTotalPoint& control) {
    control.Load();
    if(ExtendedTeamManager::IsBattleActivated()) control.isHidden = true;
}
kmCall(0x80858440, LoadBattleTotalPoint);

/*
    The game's friendly checks in a battle, online and offline: a balloon popped by an item, a balloon stolen by a bump, coins stolen by a bump.
    Each works out "same team" from the two players' teams, 0 when either has none. With nobody in a team it's always 0, and this
    replaces that 0 with 2 for two teammates of the six teams (or a player who hit themselves):
    - a popped balloon: the attacker and the victim get the friendly hit's points (none). For the last balloon the game skips the
      usual -1 on a friendly hit (r31 != 0): it now skips it for the game's own friendly hits only (r31 = 1), so 2 still pays it
    - a stolen balloon, stolen coins: a friendly bump steals nothing (as the game's)
*/
static u32 TeammatesFlag(u32 playerId, u32 otherId) {
    if(playerId >= 12 || otherId >= 12 || !ExtendedTeamManager::IsBattleActivated()) return 0;
    if(playerId == otherId) return 2;
    ExtendedTeamManager* manager = ExtendedTeamManager::sInstance;
    if(manager == nullptr) return 0;
    const ExtendedTeamID team = manager->GetPlayerTeam(playerId);
    if(team >= TEAM_COUNT) return 0;
    return team == manager->GetPlayerTeam(otherId) ? 2 : 0;
}

//GMDataOnlineBalloonBattle's item hit (8053cbc8: r25 hit r27): its "li r31, 0" for a player without a team
asmFunc BalloonHitTeammates() {
    ASM(
        nofralloc;
    stwu r1, -0x10(r1);
    mflr r0;
    stw r0, 0x14(r1);
    mr r3, r25;
    mr r4, r27;
    bl TeammatesFlag;
    mr r31, r3;
    lwz r0, 0x14(r1);
    mtlr r0;
    addi r1, r1, 0x10;
    blr;
        )
}
kmCall(0x8053cc70, BalloonHitTeammates);
kmWrite32(0x8053cdac, 0x2c1f0001); //cmpwi r31, 1 (was 0): the last balloon's points skipped for the game's friendly hits only
kmWrite32(0x8053cdb0, 0x4182004c); //beq (was bne)
//the offline one (GMDataBalloonBattle::OnItemCollision, 80538770), the same registers. Not 805388f0 (checked by the anticheat)
kmCall(0x805387f4, BalloonHitTeammates);
kmWrite32(0x80538930, 0x2c1f0001); //cmpwi r31, 1 (was 0)
kmWrite32(0x80538934, 0x4182004c); //beq (was bne)

//GMDataOnlineBalloonBattle's balloon steal (8053ce10: r28 bumped r27): its "li r31, 0"
asmFunc BalloonStealTeammates() {
    ASM(
        nofralloc;
    stwu r1, -0x10(r1);
    mflr r0;
    stw r0, 0x14(r1);
    mr r3, r27;
    mr r4, r28;
    bl TeammatesFlag;
    mr r31, r3;
    lwz r0, 0x14(r1);
    mtlr r0;
    addi r1, r1, 0x10;
    blr;
        )
}
kmCall(0x8053ceb8, BalloonStealTeammates);
//the offline one (GMDataBalloonBattle::OnKartCollision, 80538994: r28 bumped r27), the same registers. Not 80538b40 (anticheat)
kmCall(0x80538a18, BalloonStealTeammates);

//GMDataCoinBattle::OnKartCollision (also the online Coin Runners'), r30 and r31 the two players: its "li r0, 0", the flag in r0
asmFunc CoinStealTeammates() {
    ASM(
        nofralloc;
    stwu r1, -0x10(r1);
    mflr r0;
    stw r0, 0x14(r1);
    mr r3, r30;
    mr r4, r31;
    bl TeammatesFlag;
    mr r12, r3;
    lwz r0, 0x14(r1);
    mtlr r0;
    mr r0, r12;
    addi r1, r1, 0x10;
    blr;
        )
}
kmCall(0x80539b80, CoinStealTeammates);

/*
    The balloons in the teams' colors. The game makes all of a balloon battle's balloons as the race starts (RaceBalloonManager, 10 per
    player): a red pool and a blue pool of 5 per player each, and a player gets those of their team's pool (with no team, the red one). A
    balloon's color is its model, picked as it is made: "ballon" (red) or "ballon_b" (blue) of balloon.brres in Race/Common.szs.
    In an Extended Teams battle each player has a pool of their own instead, their 10 balloons (as many in all as the game's), made in their
    team's color (a team is its color): the game's red or blue, or for each other color the red model of its balloon_<letter>.brres in
    CommonAssets.szs, copies of the game's file with the red texture recolored and the blue model left out. The pack's assets are
    searched after the game's files, hence names of their own. The popping effect stays the game's red or blue one, the closer of the two.
*/
static const u32 balloonsPerPlayer = 10;
static const u32 balloonIndexOffset = 176; //ObjBalloon: u8, its index among all of the race's balloons
static const u32 balloonModelOffset = 476; //ObjBalloon: const char*, its model's name in its file (its GetSubFileName)
static u8 teamBalloons; //this race's balloon pools are the players' own (an Extended Teams battle); also read by BalloonPoolOfPlayer

//the color of a player's balloons: their team's, as the team screens show it; red with no team
static ExtendedTeamID GetBalloonColor(u32 playerId) {
    ExtendedTeamManager* manager = ExtendedTeamManager::sInstance;
    if(manager == nullptr || playerId >= 12) return TEAM_RED;
    const ExtendedTeamID team = manager->GetPlayerTeam(playerId);
    return team >= TEAM_COUNT ? TEAM_RED : team;
}

//each team's balloon file in CommonAssets.szs (.claude/tools/balloons/make_team_balloons.ps1), by ExtendedTeamID; red and blue are the
//game's own models
static const char* const balloonNames[TEAM_COUNT] = {
    nullptr, "balloon_k", "balloon_y", "balloon_g", nullptr, "balloon_d", "balloon_w", "balloon_o",
    "balloon_p", "balloon_i", "balloon_v", "balloon_c", "balloon_l", "balloon_a", "balloon_e"
};
static const char* const balloonFiles[TEAM_COUNT] = {
    nullptr, "balloon_k.brres", "balloon_y.brres", "balloon_g.brres", nullptr, "balloon_d.brres", "balloon_w.brres", "balloon_o.brres",
    "balloon_p.brres", "balloon_i.brres", "balloon_v.brres", "balloon_c.brres", "balloon_l.brres", "balloon_a.brres", "balloon_e.brres"
};
//the popping effect: the game's blue one for these colors, its red one for the others
static bool IsBluerBalloon(ExtendedTeamID color) {
    return color == TEAM_GREEN || color == TEAM_BLUE || color == TEAM_PURPLE || color == TEAM_CYAN
        || color == TEAM_LAVENDER || color == TEAM_DIAMOND || color == TEAM_EMERALD;
}

//RaceBalloonManager's constructor, after its "stb r0, 2(r3)" (all the balloons, 10 per player): byte 1 is a pool's size, balloon i
//being in pool i / size. 5 per player makes the red and the blue pools; 10, one per player
static void SetBalloonPools(u8* manager) {
    teamBalloons = ExtendedTeamManager::IsBattleActivated();
    if(teamBalloons) manager[1] = balloonsPerPlayer;
}
//r3, r5 and r6 are used after it
asmFunc BalloonPools() {
    ASM(
        nofralloc;
    stb r0, 2(r3);
    stwu r1, -0x20(r1);
    mflr r0;
    stw r0, 0x24(r1);
    stw r3, 0x10(r1);
    stw r5, 0x14(r1);
    stw r6, 0x18(r1);
    bl SetBalloonPools;
    lwz r3, 0x10(r1);
    lwz r5, 0x14(r1);
    lwz r6, 0x18(r1);
    lwz r0, 0x24(r1);
    mtlr r0;
    addi r1, r1, 0x20;
    blr;
        )
}
kmCall(0x808698cc, BalloonPools);

//Each balloon as RaceBalloonManager makes it (8086993c), pool its pool's number: in an Extended Teams battle the player whose it is
static const char balloonRedModel[] = "ballon";
static void* MakeBalloon(void* balloon, u32 index, u32 pool) {
    if(!teamBalloons) return new(balloon) ObjBalloon(index, pool);
    const ExtendedTeamID color = GetBalloonColor(pool);
    new(balloon) ObjBalloon(index, IsBluerBalloon(color));
    if(color != TEAM_RED && color != TEAM_BLUE) {
        *reinterpret_cast<const char**>(static_cast<u8*>(balloon) + balloonModelOffset) = balloonRedModel; //in balloon_<color>.brres
    }
    return balloon;
}
kmCall(0x8086993c, MakeBalloon);

//ObjBalloon::GetBRRESName (its vtable's 0x34, nobody else's): the file of its model, balloon(.brres), or the one of its color. Without
//that file (an older CommonAssets.szs) the game's, whose red model has the same name: a red balloon, not a balloon without a model
static const char* GetBalloonBRRESName(const u8* balloon) {
    if(teamBalloons) {
        const ExtendedTeamID color = GetBalloonColor(balloon[balloonIndexOffset] / balloonsPerPlayer);
        const char* name = balloonNames[color];
        if(name != nullptr && ModelDirector::BRRESExists(ARCHIVE_HOLDER_COMMON, balloonFiles[color])) return name;
    }
    return "balloon";
}
kmBranch(0x80872bd4, GetBalloonBRRESName);

//RaceBalloonManager's giving balloons to a player (80869df4, r4 the player, r5 their team): with no team (r5 2 and more) the game's "li r5, 0",
//the red pool; their own pool in an Extended Teams battle. Only r5 and r12 change
asmFunc BalloonPoolOfPlayer() {
    ASM(
        nofralloc;
    lis r12, teamBalloons@ha;
    lbz r12, teamBalloons@l(r12);
    li r5, 0;
    cmpwi r12, 0;
    beqlr;
    mr r5, r4;
    blr;
        )
}
kmCall(0x80869e1c, BalloonPoolOfPlayer);

/*
    How long an offline Extended Teams battle goes on. The game's series ends when red or blue has won the rules' number of battles
    (SectionParams' vsRaceCount, against its redWins and blueWins, which BattleLeaderboardUpdate counts: RaceMenu::IsFinalRace); none of
    the six teams is red or blue, so it never did. Here it is that number of battles, the teams' points deciding, as an Extended Teams VS GP.
*/
bool ExtendedTeamManager::IsOfflineBattleSeriesOver() {
    const SectionParams* params = SectionMgr::sInstance->sectionParams;
    return static_cast<u32>(Racedata::sInstance->racesScenario.settings.raceNumber) + 1 >= params->vsRaceCount;
}

PageId ExtendedTeamManager::GetOfflineBattleEndMenu() {
    return IsOfflineBattleSeriesOver() ? PAGE_BATTLE_FINALRACE_ENDMENU : PAGE_BATTLEENDMENU;
}

/*
    The end of the series. The final end menu's one button (RaceMenu::OnButtonClick, button 7) checks red's and blue's wins again, inline,
    and only once one has the rules' number goes to the battle award (section 0x38), otherwise to the next battle. The award is red's and
    blue's: its results put each team's players in a column of 6 by their place in it (AwardResults::PrepareResultItems), which six teams
    can't fill (the test's crashed there). So the button quits here, as the end menus' Quit (button 1) does: back to the menus, after the
    teams' totals page, where the winning team was shown.
*/
static u32 FinalEndMenuButtonId(u32 id, const Page* menu) {
    if(id != 7 || menu->pageId != PAGE_BATTLE_FINALRACE_ENDMENU || !ExtendedTeamManager::IsOfflineBattleActivated()) return id;
    return 1;
}
//its "lwz r4, 576(r29)" at 8085a19c, r29 the button, r28 the menu: r4 the id the switch goes by. Everything else is kept
asmFunc FinalEndMenuButton() {
    ASM(
        nofralloc;
    stwu r1, -0x90(r1);
    stmw r3, 0x10(r1);
    mflr r12;
    stw r12, 0x94(r1);
    lwz r3, 576(r29);
    mr r4, r28;
    bl FinalEndMenuButtonId;
    stw r3, 0x14(r1);
    lwz r12, 0x94(r1);
    mtlr r12;
    lmw r3, 0x10(r1);
    addi r1, r1, 0x90;
    blr;
        )
}
kmCall(0x8085a19c, FinalEndMenuButton);

/*
    The CPUs in an offline battle. Their battle AI (AI::Manager's AIMgrSub94, offline battles only) keeps a list of karts per game team,
    red and blue (at +192 and +196: 6 karts at most, then their count), gives each CPU the other list's karts as its opponents, and every
    frame picks a kart from each list. With nobody in red or blue the lists were empty: the pick divided by their count of 0 and the
    battle crashed in its opening (80728cc8). So in an offline Extended Teams battle the AI sees two sides instead, the first half of
    the players and the second (whole teams, but with 4 a team, where one team is split). The race itself still has no red and blue: the
    CPUs' items and bumps hit everyone, their own "same team" check only counts with the race's team switch on (80726140).
    Every place the AI reads a player's team gets GetAITeam's: the small ones, which don't keep their return address, are rewritten whole.
*/
static u32 GetAITeam(u32 playerId) {
    const Racedata* racedata = Racedata::sInstance;
    if(playerId >= 12) return TEAM_NONE;
    const u32 team = racedata->racesScenario.players[playerId].team;
    if(team != TEAM_NONE || !ExtendedTeamManager::IsOfflineBattleActivated()) return team;
    return playerId * 2 >= racedata->racesScenario.playerCount ? 1 : 0;
}

struct AIKartList { //AIMgrSub94's per team list
    void* controllers[6];
    u32 count; //0x18
};
static AIKartList* GetAIList(const u8* sub94, u32 list) { return *reinterpret_cast<AIKartList* const*>(sub94 + 192 + list * 4); }

//80727cf8: how many opponents a player has, the other list's count
static u32 AIOpponentCount(const u8* sub94, u8 playerId) {
    const u32 team = GetAITeam(playerId);
    if(team == 0) return GetAIList(sub94, 1)->count;
    if(team == 1) return GetAIList(sub94, 0)->count;
    return 0;
}
kmBranch(0x80727cf8, AIOpponentCount);

//80727d50: a player's opponent number idx
static void* AIOpponent(const u8* sub94, u8 playerId, u32 idx) {
    const u32 team = GetAITeam(playerId);
    if(team == 0) return GetAIList(sub94, 1)->controllers[idx];
    if(team == 1) return GetAIList(sub94, 0)->controllers[idx];
    return nullptr;
}
kmBranch(0x80727d50, AIOpponent);

//80727ef4: each list's size before they are made (the counts start at what the caller set). The game's goes through the AI manager's
//players (809c2be8, not in versions.txt's USA map), all of the race's
static void AICountPerTeam(void*, u32* red, u32* blue) {
    const u32 count = Racedata::sInstance->racesScenario.playerCount;
    for(u32 i = 0; i < count; ++i) {
        const u32 team = GetAITeam(i);
        if(team == 0) ++*red;
        else if(team == 1) ++*blue;
    }
}
kmBranch(0x80727ef4, AICountPerTeam);

//80728a18 and 80728a58: one of two objects at +4 and +8, by the player's team: their own team's, the other's
static void* AIOwnTeamObject(const u8* holder, u8 playerId) {
    const u32 team = GetAITeam(playerId);
    if(team == 0) return *reinterpret_cast<void* const*>(holder + 4);
    if(team == 1) return *reinterpret_cast<void* const*>(holder + 8);
    return nullptr;
}
kmBranch(0x80728a18, AIOwnTeamObject);
static void* AIOtherTeamObject(const u8* holder, u8 playerId) {
    const u32 team = GetAITeam(playerId);
    if(team == 0) return *reinterpret_cast<void* const*>(holder + 8);
    if(team == 1) return *reinterpret_cast<void* const*>(holder + 4);
    return nullptr;
}
kmBranch(0x80728a58, AIOtherTeamObject);

//The two others' "lwz r0, 244(r3)", r3 being the player's racedata (Racedata + playerId * 240): the lists' filling (80727f60, at 80728018)
//and the real players' count per team (807398ac, at 807398f0). Everything but r0 is kept
static u32 GetAITeamAt(const u8* playerData) {
    const u32 playerId = (playerData - reinterpret_cast<const u8*>(Racedata::sInstance)) / 240;
    if(playerId >= 12) return *reinterpret_cast<const u32*>(playerData + 244);
    return GetAITeam(playerId);
}
asmFunc AITeamRead() {
    ASM(
        nofralloc;
    stwu r1, -0x90(r1);
    stmw r3, 0x10(r1);
    mflr r12;
    stw r12, 0x94(r1);
    bl GetAITeamAt;
    mr r0, r3;
    lwz r12, 0x94(r1);
    mtlr r12;
    lmw r3, 0x10(r1);
    addi r1, r1, 0x90;
    blr;
        )
}
kmCall(0x80728018, AITeamRead);
kmCall(0x807398f0, AITeamRead);

//80728cc8, the pick from a list: a list with nobody (no other case, now) is skipped as a missing object is (its "cmpwi r4, 0", r4 the
//object, r5 the list; the function's return address is already in r0)
asmFunc AIEmptyListGuard() {
    ASM(
        nofralloc;
    cmpwi r4, 0;
    beqlr;
    cmpwi r5, 0;
    beqlr;
    lwz r12, 0x18(r5);
    cmpwi r12, 0;
    blr;
        )
}
kmCall(0x80728cd0, AIEmptyListGuard);

/*
    The voting screen's players (Pages::VR, page 0x91). In a battle vote its OnActivate lays them out by team (8064a91c asks
    SELECTStageMgr 80650af4, which says so for the battle votes and is called nowhere else): red players in rows 0, 2, 4..., blue ones in
    1, 3, 5..., and a player of neither team kept the row of the one before. In an Extended Teams battle nobody has a red or blue team,
    so every player was drawn into the same row and only the last one showed (found 2026-12-14; since Beta 39). There it takes the
    plain list instead, the VS vote's: one row per player, in the player's team color (VotingVRPage_SetControlState, ExtendedTeamSelectMisc.cpp)
*/
static bool VotePlayersByTeam(Pages::SELECTStageMgr* mgr) {
    if(IsExtendedTeamsRoom() && IsFriendBattleVote(SectionMgr::sInstance->curSection->sectionId)) return false;
    return mgr->IsPublicBattle();
}
kmCall(0x8064a91c, VotePlayersByTeam);

/*
    The HUD's point counter (CtrlRaceBattlePoint, bottom left) writes a player's points with the game's red number font (message 1900)
    for the red team and its blue one (1901) for anyone else: blue for every team of an Extended Teams battle (asked 2026-12-14). There
    it takes the team's color: the red and blue teams get the game's two fonts, the other colors the blue font's picture sheets
    recolored the way the balloons are (each pixel keeps its brightness and its whiteness, the blue becomes the team's color; the
    same math as .claude/tools/balloons/numberfont_preview.ps1 -Style 0, which pictures them). A race has one copy of the sheets per
    team that needs it (96 KB from the race's own MEM2 heap, made as the first control asks while the race loads, GetTeamNumbers),
    recolored at its first message: the local players' counters, their +1/-1 (CtrlRaceBattleAddPoint) and the team totals share it.
    None for the red and blue teams. The font is the one the counter's layout links (each layout links the game's six fonts by name),
    so no address of the game's font manager is needed (its pointer isn't in versions.txt's USA map). Each glyph of a message keeps a
    pointer to its sheet's texture object: after each of these messages they point at the copy's instead.
*/
static const u32 redPointsBmg = BMG_RED_NUMBER; //1901 (BMG_BLUE_NUMBER) the blue
static const u32 redAddPointsBmg = 1902; //1903 the blue
static const char numberFontName[] = "mario_font_number_blue.brfnt";
static const u32 numberSheetsMax = 3;
static const u32 numberWhiteBase = 40; //the whiteness (red against the strongest channel, of 256) of the blue font's own body color

struct NumberSheets { //nw4r::ut::FontTextureGlyph, a font's picture sheets (its FontInformation's 0x8)
    u8 cellWidth;
    u8 cellHeight;
    s8 baselinePos;
    u8 maxCharWidth;
    u32 sheetSize; //0x4
    u16 sheetNum; //0x8
    u16 sheetFormat; //0xa
    u16 sheetRow; //0xc
    u16 sheetLine; //0xe
    u16 sheetWidth; //0x10
    u16 sheetHeight; //0x12
    u8* sheetImage; //0x14
};

//this race's copies by team while its pages load; each section load ends without them (its controls keep theirs, the race's heap the
//copies, until the race ends)
static TeamNumbers* teamNumbers[TEAM_COUNT];
static void ForgetTeamNumbers() {
    for(u32 t = 0; t < TEAM_COUNT; ++t) teamNumbers[t] = nullptr;
}
static SectionLoadHook forgetTeamNumbers(ForgetTeamNumbers);
static TeamNumbers* counterNumbers[4]; //by hudSlotId: a local player's point counter and its +1/-1 (the same font), their team's copy

//one RGB5A3 pixel (1 rrrrr ggggg bbbbb, opaque; or 0 aaa rrrr gggg bbbb) in the team's color
static u16 RecolorNumberPixel(u16 v, u32 tr, u32 tg, u32 tb) {
    u32 r, g, b, a;
    if(v & 0x8000) {
        r = (v >> 10) & 0x1F; g = (v >> 5) & 0x1F; b = v & 0x1F;
        r = r << 3 | r >> 2; g = g << 3 | g >> 2; b = b << 3 | b >> 2;
        a = 0xFF;
    }
    else {
        a = (v >> 12) & 7; a = a << 5 | a << 2 | a >> 1;
        r = ((v >> 8) & 0xF) * 17; g = ((v >> 4) & 0xF) * 17; b = (v & 0xF) * 17;
    }
    const u32 m = r > g ? (r > b ? r : b) : (g > b ? g : b);
    //(black had a white outline for a while on 2026-12-14, a thick one and then a blended one; the user asked for this original back)
    u32 w = m == 0 ? 0 : r * 256 / m; //the blue body has next to no red, the rim and highlights much
    w = w <= numberWhiteBase ? 0 : (w - numberWhiteBase) * 256 / (256 - numberWhiteBase);
    if(w > 256) w = 256;
    r = m * ((256 - w) * tr + w * 255) / 65536;
    g = m * ((256 - w) * tg + w * 255) / 65536;
    b = m * ((256 - w) * tb + w * 255) / 65536;
    if(a >= 0xE0) return static_cast<u16>(0x8000 | (r >> 3) << 10 | (g >> 3) << 5 | b >> 3);
    return static_cast<u16>((a >> 5) << 12 | (r >> 4) << 8 | (g >> 4) << 4 | b >> 4);
}

static Text::GameFont* GetNumberFont(const LayoutUIControl& control) {
    const LayoutResourceAccessor* resources = control.layout.resources;
    if(resources == nullptr) return nullptr;
    for(int i = 0; i < 6; ++i) {
        const nw4r::lyt::FontRefLink& link = reinterpret_cast<const nw4r::lyt::FontRefLink&>(resources->fonts[i]);
        if(strcmp(link.fontName, numberFontName) == 0) return static_cast<Text::GameFont*>(link.font);
    }
    return nullptr;
}

static const NumberSheets* GetNumberSheets(const Text::GameFont* font) {
    if(font == nullptr || font->fontTexObjs == nullptr || font->fontInfo == nullptr) return nullptr;
    const NumberSheets* sheets = *reinterpret_cast<NumberSheets* const*>(reinterpret_cast<const u8*>(font->fontInfo) + 0x8);
    if(sheets == nullptr || sheets->sheetFormat != GX::GX_TF_RGB5A3 || sheets->sheetNum == 0 || sheets->sheetNum > numberSheetsMax) return nullptr;
    return sheets;
}

//while a race loads (the race's heaps take no allocations later; the RootScene's MEM2 heap, tried first, had no room in a race)
static const u32 teamNumbersHead = 0x80; //sizeof(TeamNumbers) rounded up to 0x20, the copy's start in their block
static_assert(sizeof(TeamNumbers) <= teamNumbersHead, "TeamNumbers: the copy starts after it");
TeamNumbers* GetTeamNumbers(ExtendedTeamID team, const LayoutUIControl& control) {
    if(team >= TEAM_COUNT || team == TEAM_RED || team == TEAM_BLUE) return nullptr; //the game's own fonts
    if(teamNumbers[team] != nullptr) return teamNumbers[team];
    const NumberSheets* sheets = GetNumberSheets(GetNumberFont(control));
    const GameScene* scene = GameScene::GetCurrent();
    if(sheets == nullptr || scene == nullptr) { OS::Report("Extended Teams: no number font for the team colors\n"); return nullptr; }
    const u32 size = sheets->sheetSize * sheets->sheetNum;
    u8* block = EGG::Heap::alloc<u8>(teamNumbersHead + size, 0x20, scene->structsHeaps.heaps[1]);
    if(block == nullptr) { OS::Report("Extended Teams: no memory for the team colors' numbers\n"); return nullptr; }
    TeamNumbers* numbers = reinterpret_cast<TeamNumbers*>(block);
    numbers->image = block + teamNumbersHead;
    numbers->size = size;
    numbers->team = team;
    numbers->isRecolored = false;
    teamNumbers[team] = numbers;
    OS::Report("Extended Teams: team %d's numbers (%d bytes)\n", team, teamNumbersHead + size);
    return numbers;
}

bool ShowTeamNumbers(LayoutUIControl& control, TeamNumbers* numbers, ExtendedTeamID team) {
    if(numbers == nullptr || numbers->team != team) return false;
    Text::GameFont* font = GetNumberFont(control);
    const NumberSheets* sheets = GetNumberSheets(font);
    if(sheets == nullptr || sheets->sheetSize * sheets->sheetNum != numbers->size) return false;
    if(!numbers->isRecolored) { //once per race and team, whichever control shows it first
        u8 tr, tg, tb;
        ExtendedTeamSelect::GetTeamColor(team, tr, tg, tb);
        const u16* src = reinterpret_cast<const u16*>(sheets->sheetImage);
        u16* dest = reinterpret_cast<u16*>(numbers->image);
        for(u32 i = 0; i < numbers->size / 2; ++i) dest[i] = RecolorNumberPixel(src[i], tr, tg, tb);
        OS::DCFlushRange(numbers->image, numbers->size);
        for(u32 s = 0; s < sheets->sheetNum; ++s) {
            GXInitTexObj(&numbers->texObjs[s], numbers->image + s * sheets->sheetSize, sheets->sheetWidth, sheets->sheetHeight, sheets->sheetFormat,
                GX::GX_CLAMP, GX::GX_CLAMP, false);
            numbers->texObjs[s].mode0 = font->fontTexObjs[s].mode0; //the font's own wrap and filters
            numbers->texObjs[s].mode1 = font->fontTexObjs[s].mode1;
        }
        numbers->isRecolored = true;
    }
    const MainLayout& layout = control.layout;
    for(u32 h = 0; h < layout.textPaneCount; ++h) {
        Text::PaneHandler& handler = layout.textPaneHandlerArray[h];
        for(u32 g = 0; g < handler.curGlyphCount; ++g) {
            GX::TexObj*& texture = handler.glyphArray[g].texture.texture;
            const s32 sheet = texture - font->fontTexObjs;
            if(sheet >= 0 && sheet < static_cast<s32>(sheets->sheetNum)) texture = &numbers->texObjs[sheet];
        }
    }
    return true;
}

//CtrlRaceBattlePoint::Load, as the HUD page makes its controls (80857f48, while the race loads): the copy of a local player's team, if
//its color needs one (teams are set by then: Racedata::InitRace runs in RaceScene::OnEnter, before the race's section loads)
static void BattlePointLoad(CtrlRaceBattlePoint& counter, const char* ctrName, u8 hudSlotId) {
    counter.Load(ctrName, hudSlotId);
    if(hudSlotId >= 4) return;
    counterNumbers[hudSlotId] = nullptr; //the last race's is gone
    ExtendedTeamManager* manager = ExtendedTeamManager::sInstance;
    if(manager != nullptr && ExtendedTeamManager::IsBattleActivated()) {
        counterNumbers[hudSlotId] = GetTeamNumbers(manager->GetPlayerTeam(counter.GetPlayerId()), counter);
    }
}
kmCall(0x80857f48, BattlePointLoad);

//a message in the game's red number font (redBmg) for a red team, else in its blue one (redBmg + 1): in the team's color
static void NumbersInTeamColor(CtrlRaceBase& control, u32 bmgId, const Text::Info* info, u32 redBmg) {
    const ExtendedTeamManager* manager = ExtendedTeamManager::sInstance;
    if(manager == nullptr || (bmgId != redBmg && bmgId != redBmg + 1) || !ExtendedTeamManager::IsBattleActivated()) {
        control.SetMessage(bmgId, info);
        return;
    }
    const ExtendedTeamID team = const_cast<ExtendedTeamManager*>(manager)->GetPlayerTeam(control.GetPlayerId());
    if(team >= TEAM_COUNT) { control.SetMessage(bmgId, info); return; }
    control.SetMessage(team == TEAM_RED ? redBmg : redBmg + 1, info);
    if(team != TEAM_RED && team != TEAM_BLUE && control.hudSlotId < 4) ShowTeamNumbers(control, counterNumbers[control.hudSlotId], team);
}

//CtrlRaceBattlePoint::Init (807ed114) and OnUpdate (807ed1d0, when the points change): 1900 for the red team, else 1901
static void BattlePointMessage(CtrlRaceBattlePoint& counter, u32 bmgId, const Text::Info* info) { NumbersInTeamColor(counter, bmgId, info, redPointsBmg); }
kmCall(0x807ed114, BattlePointMessage);
kmCall(0x807ed1d0, BattlePointMessage);

//CtrlRaceBattleAddPoint::OnUpdate (807eccb4): the +1 or -1 next to the counter, 1902 for the red team, else 1903
static void BattleAddPointMessage(CtrlRaceBattleAddPoint& popup, u32 bmgId, const Text::Info* info) { NumbersInTeamColor(popup, bmgId, info, redAddPointsBmg); }
kmCall(0x807eccb4, BattleAddPointMessage);

}  // namespace UI
}  // namespace Pulsar
