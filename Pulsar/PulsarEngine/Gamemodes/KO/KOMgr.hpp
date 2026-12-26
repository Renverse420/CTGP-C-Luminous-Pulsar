#ifndef _PUL_KOMGR_
#define _PUL_KOMGR_
#include <kamek.hpp>
#include <MarioKartWii/RKNet/RKNetController.hpp>
#include <MarioKartWii/UI/Page/Leaderboard/GPVSLeaderboardTotal.hpp>
#include <MarioKartWii/Race/RaceData.hpp>
#include <PulsarSystem.hpp>

//spectating.hpp handles the spectating side of things
namespace Pulsar {
namespace KO {
enum Status {
    NORMAL,
    TIE,
    KOD,
};
class Mgr {
public:
    struct Stats {
        Stats() : percentageSum(0.0f) {}
        struct Final {
            Final() : timeInDanger(0), almostKOdCounter(0), finalPercentageSum(0.0f) {}
            //PERMANENT, FOR KO WINNER
            u16 timeInDanger;
            u8 almostKOdCounter;
            u8 finalPercentageSum; //to be divided by racecount at the end of the GP
        };

        //For precisions
        float percentageSum;
        //UPDATED EACH FRAME IN A RACE
        bool isInDangerFrames[300];
        u32 boolCountArray;
        Final final;
    };
    static const u16 spectatorVote = 0x45;
    static const u32 arbitraryAlmostDied = 60; //60 frames in danger the last 5s = almost out

    static void Create(Page* froom, u32 director, float length);

    Mgr();
    ~Mgr();

    void ResetRace() {
        for(int i = 0; i < 2; ++i) {
            Stats& stats = this->stats[i];
            memset(&stats.isInDangerFrames[0], 0, sizeof(u8) * 300);
            stats.boolCountArray = 0;
            this->posTrackerAnmFrames[i] = 0;
        }
        for(int i = 0; i < 12; ++i) {
            if(this->status[i][0] == TIE) this->status[i][0] = NORMAL;
            if(this->status[i][1] == TIE) this->status[i][1] = NORMAL;
        }

    }
    static void Update(); //static because RaceFrameHook
    static void ProcessKOs(Pages::GPVSLeaderboardUpdate::Player* playerArr, size_t nitems, size_t size, int (*compar)(const void*, const void*)); //calculates the new KOs and updates winnerPlayerAid if needed

    void AddRaceStats();

    SectionId GetSectionAfterKO(SectionId defaultId) const;
    u32 GetAidAndSlotFromPlayerId(u8 playerId) const;
    u8 GetBaseLocalPlayerCount() const { return this->baseLocPlayerCount; }

    Status GetAidStatus(u8 aid, u8 hudslotId) const {
        return static_cast<Status>(this->status[aid][hudslotId]);
    }
    Status GetPlayerStatus(u8 playerId) const {
        u32 aidSlot = this->GetAidAndSlotFromPlayerId(playerId);
        return this->GetAidStatus(aidSlot & 0xFFFF, aidSlot >> 16);
    }
    bool IsKOdAid(u8 aid, u8 hudslotId) const {
        return GetAidStatus(aid, hudslotId) == KOD;
    }
    bool IsKOdPlayerId(u8 playerId) const {
        return GetPlayerStatus(playerId) == KOD;
    }

    void SetKOd(u8 playerId) { this->SetStatus(playerId, KOD); }
    void SetTie(u8 playerId, u8 playerId2) {
        this->SetStatus(playerId, TIE);
        this->SetStatus(playerId2, TIE);
    }
    bool GetWouldBeKnockedOut(u8 playerId) const { return this->wouldBeOut[playerId]; }

    //The late join (DirectJoin/LateJoin.cpp): a console that comes into the room during a knockout is out, as one that left is; and
    //a newcomer's own manager gets everyone's status from the host
    void SetAidStatus(u8 aid, u8 hudslotId, Status status) { this->status[aid][hudslotId] = status; }

    bool GetIsSwapped() const { return this->hasSwapped; }
    //As long as one exists, the network's lists have only the consoles that are still in, each with its players that are: the draw of the track and the players' places go by them. Both lists, as the network's
    //thread swaps them at any time. After it they are as they were: the vote's page takes a host that isn't in them for one that has left, and ends the room. Only this console's own number of players stays,
    //for the race's packets
    class OnlyThoseIn {
    public:
        OnlyThoseIn(const Mgr& mgr);
        ~OnlyThoseIn();
    private:
        RKNet::ControllerSub before[2];
    };
    //How many are out after a race that knocks out, which the start message says, too (UI/MiscUI.cpp): never everybody, and with Force 1v1 Final two stay
    u32 GetKOCount(u32 playerCount) const {
        const u32 staying = this->alwaysFinal ? 2 : 1;
        if(playerCount > this->koPerRace + 1u) return this->koPerRace;
        return playerCount > staying ? playerCount - staying : 0;
    }
    PageId KickPlayersOut(PageId defaultId);
    void SwapControllersAndUI();
private:
    void PatchAids(RKNet::ControllerSub& sub) const;
    void SetStatus(u8 playerId, Status status) {
        u32 aidSlot = this->GetAidAndSlotFromPlayerId(playerId);
        this->status[aidSlot & 0xFFFF][aidSlot >> 16] = status;
    }
    void CalcWouldBeKnockedOut(); //to be used DURING A RACE, returns true if playerId would be out if the race ended NOW
    u8 status[12][2]; //TO BE USED WITH AIDS, use enum for meaning
    u8 baseLocPlayerCount; //playerCount when the GP started
    bool hasSwapped; //controllers
    //InRaceUpdate
    bool wouldBeOut[12];
public:
    //Settings:
    u8 racesPerKO;
    u8 koPerRace;
    bool alwaysFinal;

    u8 winnerPlayerId;
    bool isSpectating;

    Stats stats[2];

    //TEMP
    u8 posTrackerAnmFrames[2];


};
}//namespace KO
}//namespace Pulsar

#endif