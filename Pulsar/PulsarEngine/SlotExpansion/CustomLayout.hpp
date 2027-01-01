#ifndef _CUSTOMLAYOUT_
#define _CUSTOMLAYOUT_
#include <kamek.hpp>
#include <IO/IO.hpp>

namespace Pulsar {

/*
    The CT Layout's Custom (2026-12-16): the player's own cups, which the cup organizer (SlotExpansion/UI/CupOrganizer) edits. Every cup of
    the pack can be filled (their names and icons stay the pack's), any track can go anywhere, more than once or not at all. A place is
    cup * 4 + row and holds a track index, or CupsConfig::emptyPlace. CupsConfig::SetLayout makes the cups the menus show out of them.

    They are saved in LUMLayout.pul in the pack's folder, a file of its own. With each track's index it has the crc32 of the track's file
    and a hash of its name, so that the cups survive an update of the pack: a track with a new file is found by its name, a track that has
    another number by either, and the place of a track that is gone is empty
*/
class CustomLayout {
public:
    static void Init(IO& io, const char* modFolder); //System::InitIO, after the cups: the pack's count is the size of the layout
    static void Load(); //reads the file; after the BMGs are loaded (the tracks' names) and before CupsConfig::SetLayout
    static void Save(); //writes it, on the game's task thread
    static IO* GetTaskIO() { return io; } //for the task thread's other small file (DirectJoin/LastRoom.cpp), nullptr: none

    static u32 GetCupCount() { return cupCount; } //the cups that can be filled: the pack's, 0 for a pack without CTs
    static u32 GetPlaceCount() { return cupCount * 4; }
    static u16 GetTrack(u32 place);
    static void SetTrack(u32 place, u16 track);
    static bool IsCupEmpty(u32 cup);
    static u32 GetUsedCupCount(); //up to the last cup with a track
    static u32 GetTrackCount(); //the places with a track
    static bool HasTrack(u16 track);

    static bool RemoveTrack(u16 track); //from every place it is in; false if it was in none
    static void Copy(const u16* places, u32 count); //another layout's places, then empty ones
    static void Clear();
    static void CloseGaps(); //every track right after the one before: only the last cup can have fewer than 4
    static u32 Tidy(u32 cup); //each cup's tracks first, then its empty places, and no empty cup between the others; the cup's new number

private:
    struct Place;
    struct File;
    static File* file; //as it is saved; on the system heap, 0x20 aligned
    static u32 cupCount;
    static IO* io;
    static char path[IOS::ipcMaxPath];

    static void SaveTask(void*);
};

}//namespace Pulsar
#endif
