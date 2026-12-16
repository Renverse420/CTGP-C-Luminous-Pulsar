#ifndef _CUPSDEF_
#define _CUPSDEF_
#include <kamek.hpp>
#include <MarioKartWii/Race/Racedata.hpp>
#include <MarioKartWii/System/Identifiers.hpp>
#include <MarioKartWii/System/Random.hpp>
#include <Config.hpp>

class PushButton;
namespace Pulsar {

class CupsHolder;
class CupsConfig;




class CupsConfig {
public:
    static CupsConfig* sInstance;
    static const u32 RegsCRC32[];

    CupsConfig(const CupsHolder& rawCups);

    static const u16 emptyPlace = 0xFFFF; //in a filtered layout's last cup, past its tracks when they don't fill it

    //PULSARID_NONE for an empty place (emptyPlace), which the menus hide
    PulsarId ConvertTrack_PulsarCupToTrack(PulsarCupId pulsarCupId, u32 rowIdx) const {
        if (IsRegCup(pulsarCupId) || this->layoutTracks == nullptr) return static_cast<PulsarId>(pulsarCupId * 4 + rowIdx);
        //the layout's track at that place; a cup it doesn't have (Retros Only and CTs Only have fewer) wraps around, not past its list
        const u32 place = ((pulsarCupId - PULSARCUPID_FIRSTCT) * 4 + rowIdx) % (this->layoutCupCount * 4);
        const u16 track = this->layoutTracks[place];
        if (track == emptyPlace) return PULSARID_NONE;
        return static_cast<PulsarId>(track + PULSARID_FIRSTCT);
    }

    //the cup select's cup buttons: 5 columns of 2, numbered column after column, top then bottom (ExpCupSelect adds 2 to the game's 8).
    //lastSelectedCupButtonIdx is one of them; the course select's cup strip shows 8 of them (ExtCourseSelectCupInitSelf)
    static const u32 cupButtonCount = 10;

    //Cup Functions
    u32 GetShownCtsCupCount() const { return this->ctsCupCount == 0 ? 0 : this->layoutCupCount; } //the layout's CT cups, none while CTs are off
    int GetTotalCupCount() const { return GetShownCtsCupCount() + HasRegs() * 8; } //the cups the cup select goes through
    int GetCtsTrackCount() const { return ctsCupCount * 4; } //used by random, good, but also by settings and path
    int GetEffectiveTrackCount() const { return (definedCTsCupCount + HasRegs() * 8) * 4; } //settings and froom msgs
    void ToggleCTs(bool enabled);
    void FindRetros(); //the tracks Retros Only and CTs Only show; needs the track names, so after the BMGs are loaded
    static void SetLayout();
    void GetExpertPath(char* dest, PulsarId id, TTMode mode, u8 variantIdx = 0) const;

    // Ghosts
    int GetCRC32(PulsarId id) const;
    void GetTrackGhostFolder(char* dest, PulsarId pulsarId, u8 variantIdx = 0) const;

    //Slot Getters
    CourseId GetCorrectTrackSlot() const;
    inline int GetCorrectMusicSlot() const;

    bool HasRegs() const { return hasRegs; }
    bool HasOddCups() const { return hasOddCups; }
    bool IsAlphabetical() const { return isAlphabeticalLayout; }
    const u16* GetAlphabeticalArray() const { return alphabeticalArray; }
    const u16* GetInvertedArray() const { return invertedAlphabeticalArray; }
    //Validity
    bool IsValidCup(PulsarCupId id) {
        if (this->hasRegs && IsRegCup(id)) return true;
        else {
            s32 idx = id - PULSARCUPID_FIRSTCT;
            return idx >= 0 && idx < static_cast<s32>(this->GetShownCtsCupCount()) - 8 * hasRegs;
        }
    }
    bool IsValidTrack(PulsarId id) {
        return id < 0x2000 && IsValidCup(static_cast<PulsarCupId>(id / 4));
    }

    //Slot Expansion
    void SaveSelectedCourse(const PushButton& courseButton);
    PulsarCupId GetNextCupId(PulsarCupId cupId, s32 direction) const;
    PulsarId RandomizeTrack() const; //any track: online, where the host picks for everyone
    PulsarId RandomizeShownTrack() const; //a track the layout shows: with Retros Only a retro, with CTs Only any other track
    PulsarId RandomizeShownPosition() const; //the same as a place in the cups, cup * 4 + row, which the cup select's random goes to
    u32 GetShownTrackCount() const; //the tracks RandomizeShownTrack picks from

    //Reg Check
    static inline bool IsReg(PulsarId pulsarId) { return pulsarId < 0x100 || pulsarId == 0xFFFFU; }
    static inline bool IsRegCup(PulsarCupId cupId) { return cupId < 8; }

    //Conversions
    static u32 ConvertCup_PulsarIdToRealId(PulsarCupId pulsarCupId);
    static u32 ConvertCup_PulsarIdToIdx(PulsarCupId pulsarCupId);
    static PulsarCupId ConvertCup_IdxToPulsarId(u32 cupIdx);
    static inline PulsarCupId ConvertCup_PulsarTrackToCup(PulsarId pulsarId) { return static_cast<PulsarCupId>(pulsarId / 4); }

    static CourseId ConvertTrack_PulsarIdToRealId(PulsarId pulsarId);
    static PulsarId ConvertTrack_RealIdToPulsarId(CourseId id); //ONLY FOR REGS 
    PulsarId ConvertTrack_IdxToPulsarId(u32 idx) const; //Bad Function

    static const u8 idToCourseId[32];

    const Track& GetTrack(PulsarId id) const { //only for CTs
        return this->mainTracks[id - PULSARID_FIRSTCT];
    }
public:


    u32 RandomizeVariant(PulsarId id) const;
    void SetWinning(PulsarId id, u32 variantIdx = 0xFF);
    void SetPendingVariant(u8 variantIdx);
    void ClearPendingVariant();
    bool HasPendingVariant() const { return this->hasPendingVariant; }
    u8 GetLastSelectedVariant(PulsarId id) const;
    void SetLastSelectedVariant(PulsarId id, u8 variantIdx);
    PulsarId GetWinning() const { return this->winningCourse; }
    u8 GetCurVariantIdx() const { return this->curVariantIdx; }
    PulsarId GetSelected() const { return this->selectedCourse; };
    void SetSelected(PulsarId id) { this->selectedCourse = id; }


    //Cup variables can be public because they're seldom used and do not lead to faulty file loads
    PulsarCupId     lastSelectedCup; //0
    u32             lastSelectedCupButtonIdx; //4

private:
    Track cur;  //0x8 contains information about the current track, including the correct slots if it is a variant

    PulsarId        winningCourse; //0x10
    PulsarId        selectedCourse; //0x14

    u8 curVariantIdx; //0x18
    bool hasRegs;      //0x10
    bool hasOddCups;   //0x11
    bool isAlphabeticalLayout; //0x12
    const u8 regsMode;  //0x13
    u32 definedCTsCupCount; //0x14
    u32  ctsCupCount; //0x18
    u16  trophyCount[4]; //0x1c


    Track* mainTracks; //0x28
    Variant* variants;
    u16* variantsOffs;

    u16* alphabeticalArray; //0x30
    u16* invertedAlphabeticalArray;

    u8* lastVariantIdxByTrack;
    u8 pendingVariantIdx;
    bool hasPendingVariant;

    //the CT order the cups show (SetLayout): nullptr for the pack's order, else the track index at each place, cup * 4 + row
    const u16* layoutTracks;
    u32 layoutCupCount; //the layout's CT cups
    u32 layoutTrackCount; //its tracks, without the empty places at the end of a filtered layout's last cup
    bool isFilteredLayout; //Retros Only or CTs Only, which leave tracks out
    //Retros Only: the tracks whose name starts with a console (FindRetros), alphabetically, then emptyPlace up to the end of the last cup;
    //CTs Only: all the others, the same way
    u16* retroTracks;
    u16 retroCount;
    u16* ctOnlyTracks;
    u16 ctOnlyCount;
    bool IsFilteredLayoutOn() const { return this->isFilteredLayout && this->ctsCupCount != 0; }
    PulsarId RandomizeFilteredPosition() const;
}; //0x28

}//namespace Pulsar

#endif