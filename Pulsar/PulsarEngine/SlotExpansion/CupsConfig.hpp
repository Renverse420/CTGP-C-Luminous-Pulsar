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

    /*
        A cup can have fewer than 4 tracks; the menus hide its empty places. The pack creator gives every cup 4, so a place to leave empty has
        a file with nothing in it there (0 bytes), and a crc32 of 0 in Config.pul. In the creator that is any place left as it comes ("File",
        "Name", "Author"), with an empty File.szs in its input folder. The lists the cups show (layoutTracks) have emptyPlace instead
    */
    bool IsEmptyTrack(u32 trackIdx) const { return this->mainTracks[trackIdx].crc32 == 0; }
    static const u16 emptyPlace = 0xFFFF;

    //PULSARID_NONE for an empty place, which the menus hide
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
    int GetCtsTrackCount() const { return this->ctsCupCount == 0 ? 0 : this->trackCount; } //the pack's CTs, none while they are off
    int GetEffectiveTrackCount() const { return (definedCTsCupCount + HasRegs() * 8) * 4; } //settings: every place of the pack's file, the empty ones too
    u32 GetDefinedCtsCupCount() const { return this->definedCTsCupCount; } //the pack's CT cups: its track indices go up to 4 times that
    void ToggleCTs(bool enabled);
    void FindRetros(); //the tracks Retros Only and CTs Only show; needs the track names, so after the BMGs are loaded
    static void SetLayout();
    //the tracks by name (the cup organizer's list), by their place in that order
    u32 GetAlphabeticalCount() const { return this->alphabeticalCount; }
    u16 GetAlphabeticalTrack(u32 idx) const { return this->alphabeticalTracks[idx]; }
    //one of the pack's own layouts (MenuSettingLayout), as places: cup * 4 + row; Custom isn't one. Their count, 0 for a layout without tracks
    u32 GetLayoutPlaces(u8 layout, const u16*& places) const;
    void GetExpertPath(char* dest, PulsarId id, TTMode mode, u8 variantIdx = 0) const;

    //a cup's number in the pack, for its name, its icon and its trophies: the pack's cups without any track aren't shown, and the ones after them keep theirs. In another layout than
    //the pack's own its place there
    u32 GetCupNumber(PulsarCupId pulsarCupId) const;

    // Ghosts
    int GetCRC32(PulsarId id) const;
    void GetTrackGhostFolder(char* dest, PulsarId pulsarId, u8 variantIdx = 0) const;

    //Slot Getters
    CourseId GetCorrectTrackSlot() const;
    inline int GetCorrectMusicSlot() const;

    bool HasRegs() const { return hasRegs; }
    bool IsAlphabetical() const { return isAlphabeticalLayout; }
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
    //A track a race can be on, whatever this console's layout shows: one of the game's 32, or a place of the pack's cups with a track. For what the other consoles name (Network/PulSELECT.cpp)
    bool IsRaceTrack(u32 id) const {
        const u32 trackIdx = id - PULSARID_FIRSTCT;
        return id < 32 || (trackIdx < this->definedCTsCupCount * 4 && !this->IsEmptyTrack(trackIdx));
    }

    //Slot Expansion
    void SaveSelectedCourse(const PushButton& courseButton);
    PulsarCupId GetNextCupId(PulsarCupId cupId, s32 direction) const;
    PulsarId RandomizeTrack() const; //any track: online, where the host picks for everyone
    PulsarId RandomizeShownTrack() const; //a track the layout shows: with Retros Only a retro, with CTs Only any other track
    PulsarId RandomizeShownPosition() const; //the same as a place in the cups, cup * 4 + row, which the cup select's random goes to
    s32 FindShownPlace(u16 track) const; //the first place in the cups the layout shows with that track (cup * 4 + row), -1: none
    u32 GetShownTrackCount() const; //the places with a track RandomizeShownTrack picks from
    u32 GetShownDifferentTrackCount() const; //how many tracks they are: Custom can have one at more than one place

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
    bool isAlphabeticalLayout; //0x12
    const u8 regsMode;  //0x13
    u32 definedCTsCupCount; //0x14
    u32  ctsCupCount; //0x18
    u16  trophyCount[4]; //0x1c


    Track* mainTracks; //0x28
    Variant* variants;
    u16* variantsOffs;

    u32 trackCount; //the pack's tracks, without the empty places
    //the pack's cups as they are: each one's tracks, then emptyPlace if it has fewer than 4
    u16* packTracks;
    u16* packCups; //the number in the pack of each cup in it
    u32 packCupCount; //the ones with a track
    //all the tracks by name, filling the cups one after the other, then emptyPlace up to the end of the last cup
    u16* alphabeticalTracks;
    u32 alphabeticalCount;

    u8* lastVariantIdxByTrack;
    u8 pendingVariantIdx;
    bool hasPendingVariant;

    //the CT order the cups show (SetLayout): the track index at each place, cup * 4 + row, or emptyPlace; nullptr for a pack without CTs
    const u16* layoutTracks;
    u32 layoutCupCount; //the layout's CT cups
    u32 layoutTrackCount; //its tracks, without the empty places
    //Retros Only: the tracks whose name starts with a console (FindRetros), like alphabeticalTracks; CTs Only: all the others, the same way
    u16* retroTracks;
    u16 retroCount;
    u16* ctOnlyTracks;
    u16 ctOnlyCount;
    //Custom: the player's cups (CustomLayout) as the menus show them, each cup's tracks before its empty places and without empty cups
    u16* customTracks;
    u32 customCupCount;
    u32 customCount; //its tracks, as often as they are in it
    u32 customDifferentCount; //each one once
    bool ReadCustomLayout();
}; //0x28

}//namespace Pulsar

#endif