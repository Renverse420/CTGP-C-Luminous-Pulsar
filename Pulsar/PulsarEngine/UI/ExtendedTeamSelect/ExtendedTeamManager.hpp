#ifndef __EXTENDED_TEAMSELECT_HPP__
#define __EXTENDED_TEAMSELECT_HPP__

#include <UI/UI.hpp>
#include <PulsarSystem.hpp>
#include <MarioKartWii/UI/Ctrl/CountDown.hpp>
#include <MarioKartWii/RKNet/RKNetController.hpp>
#include <MarioKartWii/RKNet/ROOM.hpp>

namespace Pulsar {
namespace UI {

/*
    A team is its color. 2026-12-14 (asked: more team colors, in the team select as it was, not on a settings page): 15 teams, the
    team select's arrow goes through all of them. The six first ones are the old teams, in their old order, so a room's older builds
    (4 bits a player in PulROOM::extendedTeams, team < 6 or none) still read those; a newer team is no team for them. 15 is also
    "nobody" in those 4 bits (0xF), as TEAM_COUNT. The colors: TEAM_COLORS (ExtendedTeamSelect.cpp); the names: BMG_EXTENDEDTEAMS_TEAM_NAME
    + team; the balloons: balloonNames (ExtendedTeamBattle.cpp)
*/
enum ExtendedTeamID {
    TEAM_RED,
    TEAM_BLACK,   //was orange (2026-12-14)
    TEAM_YELLOW,
    TEAM_GREEN,
    TEAM_BLUE,
    TEAM_DIAMOND, //was purple (2026-12-14)
    TEAM_WHITE,
    TEAM_ORANGE,
    TEAM_PURPLE,
    TEAM_PINK,
    TEAM_OLIVE, //magenta until Beta 57
    TEAM_CYAN,
    TEAM_LAVENDER,
    TEAM_GOLD,
    TEAM_EMERALD,
    TEAM_COUNT
};
static const u32 USUAL_TEAM_COUNT = 6; //the old six: a player's team before the host picks one (the player's index modulo 6)
struct ExtendedTeamPlayer {
    u32 playerIdx;
    u32 miiIdx;
    u32 aid;
    u32 playerIdOnConsole;
    u32 active;
    u32 done;
    ExtendedTeamID team;
};

class ExtendedTeamManager {
public:
    static const u32 TEAM_MODE_FLAG = 0x2;

    enum ExtendedROOMMessageType {
        MSG_TYPE_START_RACE = 0x81,
        MSG_TYPE_UPDATE_TEAMS = 0x82,
        MSG_TYPE_PING = 0x83,
        MSG_TYPE_ACK_START_RACE = 0x84
    };

    enum Status {
        STATUS_NONE,
        STATUS_WAITING_PRE,
        STATUS_SELECTING,
        STATUS_WAITING_POST,
        STATUS_DONE
    };

    static ExtendedTeamManager *sInstance;
    static void CreateInstance(ExtendedTeamManager *obj);
    static void DestroyInstance();

    ExtendedTeamManager();

    void SetPlayerTeam(u32 idx, ExtendedTeamID team) {
        this->players[idx].team = team;
    }

    void SetPlayerIndexes(u32 idx, u32 miiIdx, u32 aid, u32 playerIdOnConsole) {
        this->players[idx].playerIdx = idx;
        this->players[idx].miiIdx = miiIdx;
        this->players[idx].aid = aid;
        this->players[idx].playerIdOnConsole = playerIdOnConsole;
    }

    ExtendedTeamID GetPlayerTeamDeprecated(u32 idx) {
        return this->players[idx].team;
    }

    ExtendedTeamID GetPlayerTeam(u32 idx) {
        for (int i = 0; i < 12; i++) {
            if (this->players[i].playerIdx == idx) {
                return this->players[i].team;
            }
        }
        return TEAM_COUNT;
    }

    ExtendedTeamID GetPlayerTeamByAID(u8 aid, u8 playerIdOnConsole) {
        for (int i = 0; i < 12; i++) {
            if (this->players[i].aid == aid && this->players[i].playerIdOnConsole == playerIdOnConsole) {
                return this->players[i].team;
            }
        }
        return TEAM_COUNT;
    }

    //The late join (DirectJoin/LateJoin.cpp): the team of a player by console and player there, for one who came into the room's
    //races. Such a player is none of the race's (no index among them) until the next vote puts them in (VotePageSync)
    void SetTeamByAID(u8 aid, u8 playerIdOnConsole, ExtendedTeamID team) {
        ExtendedTeamPlayer *unused = nullptr;
        for (int i = 0; i < 12; i++) {
            if (this->players[i].aid == aid && this->players[i].playerIdOnConsole == playerIdOnConsole) {
                this->players[i].team = team;
                return;
            }
            if (unused == nullptr && this->players[i].playerIdx == 0xFF) unused = &this->players[i];
        }
        if (unused == nullptr) return;
        unused->playerIdx = 0xFE;
        unused->miiIdx = 0xFF;
        unused->aid = aid;
        unused->playerIdOnConsole = playerIdOnConsole;
        unused->active = 1; //the lobby's team select doesn't wait for it
        unused->done = 1;
        unused->team = team;
    }

    u8 GetPlayerAID(u32 idx, u8 playerIdOnConsole) {
        return this->players[idx].aid;
    }

    const ExtendedTeamPlayer *GetPlayerInfo() const {
        return this->players;
    }

    void SendStartRacePacket();  // Host
    void SendUpdateTeamsPacket();  // Host
    void SendPingPacket();  // Non-Host
    void SendAckStartRacePacket();  // Non-Host

    void Update();
    void Reset();
    void ResetPlayers();

    void VotePageSync();
    void ForgetGonePlayers(); //the places of players whose console left the room, for a newcomer (SetTeamByAID)
    static u32 GetPlayersAtConsole(const RKNet::ControllerSub &sub, u32 aid); //0 if it isn't in the room
    void ConfigureOfflineTeams();
    //the race's teams fit the regular team totals page (ExtendedTeamResultTotal: 2 to 6 teams, not too many players in one); else the
    //irregular one (a row a team) shows them. Asked by the page's choice (ExpGPVSLeaderboardUpdate::GetNextPage) and by the regular
    //page as the race loads (it makes nothing it won't show)
    static bool AreTeamsRegular();

    Status GetStatus() {
        return this->status;
    }

    bool IsInactiveStatus() {
        return this->status == STATUS_NONE;
    }

    bool IsWaitingStatus() {
        return this->status == STATUS_WAITING_PRE || this->status == STATUS_WAITING_POST;
    }

    bool IsSelectingStatus() {
        return this->status == STATUS_SELECTING;
    }

    bool IsDoneStatus() {
        return this->status == STATUS_DONE;
    }

    void SetActiveStatusForAID(u8 aid) {
        for (int i = 0; i < 12; i++) {
            if (this->players[i].aid == aid) {
                this->players[i].active = 1;
            }
        }
    }

    void SetDoneStatusForAID(u8 aid) {
        for (int i = 0; i < 12; i++) {
            if (this->players[i].aid == aid) {
                this->players[i].done = 1;
            }
        }
    }

    void SetStatusExternal(Status status) {
        this->status = status;
    }

    //Offline Team VS only becomes extended teams when the player turned Extended Teams on (the host settings page), so the usual red
    //and blue teams stay the default; upstream turned every offline Team VS into it
    static bool IsOfflineEnabled();

    static bool IsActivated() {
        const RacedataSettings &settings = Racedata::sInstance->menusScenario.settings;
        if (settings.gamemode == MODE_VS_RACE) {
            return (settings.modeFlags & TEAM_MODE_FLAG) && IsOfflineEnabled();
        }
        //offline Balloon Battle and Coin Runners: the game's are always team battles, so the setting alone (ExtendedTeamBattle.cpp)
        if (settings.gamemode == MODE_BATTLE) return IsOfflineEnabled();

        if (!System::sInstance->IsContext(PULSAR_EXTENDEDTEAMS)) return false;

        if (settings.gamemode != MODE_PRIVATE_VS && settings.gamemode != MODE_PRIVATE_BATTLE) return false;

        RKNet::Controller *controller = RKNet::Controller::sInstance;
        return controller != nullptr && (controller->roomType == RKNet::ROOMTYPE_FROOM_HOST || controller->roomType == RKNet::ROOMTYPE_FROOM_NONHOST);
    }

    //a Balloon Battle or Coin Runners with Extended Teams, in a friend room or offline: played without the game's red and blue teams,
    //with team attack off since 2026-12-21, the six teams being teams to the game's teammate checks (ExtendedTeamBattle.cpp)
    static bool IsBattleActivated() {
        const GameMode mode = Racedata::sInstance->menusScenario.settings.gamemode;
        //such a friend room's battle as a console that came in late watches it: the public rooms' live view, in a friend room
        //(DirectJoin/LateJoin.cpp). Without this its battle ended as it began (everyone in one team, none: OneTeamLeftCheck)
        if (mode == MODE_PUBLIC_BATTLE) {
            const RKNet::Controller *controller = RKNet::Controller::sInstance;
            return System::sInstance->IsContext(PULSAR_EXTENDEDTEAMS) && controller != nullptr
                && (controller->roomType == RKNet::ROOMTYPE_FROOM_HOST || controller->roomType == RKNet::ROOMTYPE_FROOM_NONHOST);
        }
        return (mode == MODE_PRIVATE_BATTLE || mode == MODE_BATTLE) && IsActivated();
    }
    //offline only
    static bool IsOfflineBattleActivated() {
        return Racedata::sInstance->menusScenario.settings.gamemode == MODE_BATTLE && IsActivated();
    }
    //an offline Extended Teams battle's last battle has been played: the series' number of battles (the game's is a number of wins
    //for red or blue, which none of the six teams ever gets), as in an Extended Teams VS GP (ExtendedTeamBattle.cpp)
    static bool IsOfflineBattleSeriesOver();
    //the page after the teams' totals in an offline battle: the battle's end menu, its final one after the last battle
    static PageId GetOfflineBattleEndMenu();
    //after such a battle, played in the friend VS race section, the game asks for the VS vote: the battle's vote instead
    static SectionId GetBattleNextSection(SectionId next);

private:
    bool AreAllOtherPlayersActive(u8 localAid);
    bool AreAllOtherPlayersDone(u8 localAid);

    ExtendedTeamPlayer players[12];

    bool isHost;

    Status status;

public:
    CountDown waitingTimer;
    CountDown lastUpdateTimer;

    u32 hasFriendRoomStarted;
};

}  // namespace UI
}  // namespace Pulsar

#endif
