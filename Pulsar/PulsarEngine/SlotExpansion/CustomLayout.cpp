#include <PulsarSystem.hpp>
#include <SlotExpansion/CupsConfig.hpp>
#include <SlotExpansion/CustomLayout.hpp>
#include <UI/UI.hpp>

namespace Pulsar {

struct CustomLayout::Place {
    u32 fileCrc; //the track's crc32 in the pack, 0 for an empty place
    u32 nameHash;
    u16 track; //its index in the pack, CupsConfig::emptyPlace for an empty place
    u16 padding;
};

struct CustomLayout::File {
    static const u32 fileMagic = 'LAYT';
    static const u32 curVersion = 1;
    u32 magic;
    u32 version;
    u32 cupCount; //the pack's when it was saved
    u32 padding[5]; //the places start 0x20 aligned
    Place places[1]; //4 per cup
};

CustomLayout::File* CustomLayout::file = nullptr;
u32 CustomLayout::cupCount = 0;
IO* CustomLayout::io = nullptr;
char CustomLayout::path[IOS::ipcMaxPath];

static u32 GetFileSize(u32 headerSize, u32 placeSize, u32 placeCount) { return nw4r::ut::RoundUp(headerSize + placeSize * placeCount, 0x20); }

//a hash (FNV-1a) of the track's name as the menus show it, without its escapes (0x1A, then the escape's size in bytes); 0 for no name
static u32 GetNameHash(u16 track) {
    const wchar_t* name = UI::GetCustomMsg(UI::BMG_TRACKS + track);
    if(name == nullptr) return 0;
    u32 hash = 0x811c9dc5;
    while(*name != L'\0') {
        if(*name == 0x1A) {
            const u8 size = reinterpret_cast<const u8*>(name)[2];
            if(size < 4 || (size & 1) != 0) break; //not an escape the game reads either
            name = reinterpret_cast<const wchar_t*>(reinterpret_cast<const u8*>(name) + size);
            continue;
        }
        hash = (hash ^ static_cast<u32>(*name)) * 0x01000193;
        ++name;
    }
    return hash;
}

static u32 GetFileCrc(u16 track) {
    return CupsConfig::sInstance->GetTrack(static_cast<PulsarId>(track + PULSARID_FIRSTCT)).crc32;
}

void CustomLayout::Init(IO& separateIO, const char* modFolder) {
    io = &separateIO;
    snprintf(path, IOS::ipcMaxPath, "%s/%s", modFolder, "LUMLayout.pul");
    cupCount = CupsConfig::sInstance->GetDefinedCtsCupCount();
    if(cupCount == 0) return;
    const u32 size = GetFileSize(offsetof(File, places), sizeof(Place), GetPlaceCount());
    file = static_cast<File*>(System::AllocPermanent(nw4r::ut::RoundUp(size, 0x20)));
    if(file == nullptr) {
        cupCount = 0;
        return;
    }
    file->magic = File::fileMagic;
    file->version = File::curVersion;
    file->cupCount = cupCount;
    Clear();
}

/*
    Every place's track in this pack: the same index if it still has the saved file, else the track with that file, else the one with the
    saved name (a track that was updated, at the same index first), else none. Almost always the first; the names are only hashed, once,
    when a file isn't found
*/
void CustomLayout::Load() {
    if(cupCount == 0 || !io->OpenFile(path, FILE_MODE_READ)) return;
    const u32 size = GetFileSize(offsetof(File, places), sizeof(Place), GetPlaceCount());
    const s32 read = io->Read(size, file); //a pack that had more cups: the first ones
    io->Close();
    const u32 placeCount = GetPlaceCount();
    u32 savedCount = 0;
    if(read >= static_cast<s32>(offsetof(File, places)) && file->magic == File::fileMagic && file->version == File::curVersion) {
        savedCount = (read - offsetof(File, places)) / sizeof(Place);
        if(savedCount > file->cupCount * 4) savedCount = file->cupCount * 4;
        if(savedCount > placeCount) savedCount = placeCount;
    }
    file->magic = File::fileMagic;
    file->version = File::curVersion;
    file->cupCount = cupCount;

    const CupsConfig* cupsConfig = CupsConfig::sInstance;
    u32* nameHashes = nullptr;
    for(u32 place = 0; place < placeCount; ++place) {
        Place& cur = file->places[place];
        u16 track = CupsConfig::emptyPlace;
        if(place < savedCount && cur.fileCrc != 0) {
            const bool isInPack = cur.track < placeCount && !cupsConfig->IsEmptyTrack(cur.track);
            if(isInPack && GetFileCrc(cur.track) == cur.fileCrc) track = cur.track;
            for(u32 i = 0; i < placeCount && track == CupsConfig::emptyPlace; ++i) {
                if(GetFileCrc(i) == cur.fileCrc) track = i;
            }
            if(track == CupsConfig::emptyPlace && cur.nameHash != 0) {
                if(nameHashes == nullptr) {
                    nameHashes = new u32[placeCount];
                    for(u32 i = 0; i < placeCount; ++i) nameHashes[i] = cupsConfig->IsEmptyTrack(i) ? 0 : GetNameHash(i);
                }
                if(isInPack && nameHashes[cur.track] == cur.nameHash) track = cur.track;
                for(u32 i = 0; i < placeCount && track == CupsConfig::emptyPlace; ++i) {
                    if(nameHashes[i] == cur.nameHash) track = i;
                }
            }
        }
        if(track == CupsConfig::emptyPlace || track != cur.track || GetFileCrc(track) != cur.fileCrc) SetTrack(place, track);
    }
    delete[] nameHashes;
    Tidy(0); //tracks that are gone, or a game that was turned off in the organizer, can leave gaps
}

void CustomLayout::SaveTask(void*) {
    if(!io->OpenFile(path, FILE_MODE_WRITE) && !io->CreateAndOpen(path, FILE_MODE_WRITE)) return;
    io->Overwrite(GetFileSize(offsetof(File, places), sizeof(Place), GetPlaceCount()), file);
    io->Close();
}

void CustomLayout::Save() {
    if(cupCount != 0) System::sInstance->taskThread->Request(&CustomLayout::SaveTask, nullptr, 0);
}

u16 CustomLayout::GetTrack(u32 place) {
    return place < GetPlaceCount() ? file->places[place].track : CupsConfig::emptyPlace;
}

void CustomLayout::SetTrack(u32 place, u16 track) {
    if(place >= GetPlaceCount()) return;
    Place& cur = file->places[place];
    const bool isEmpty = track == CupsConfig::emptyPlace;
    cur.fileCrc = isEmpty ? 0 : GetFileCrc(track);
    cur.nameHash = isEmpty ? 0 : GetNameHash(track);
    cur.track = track;
    cur.padding = 0;
}

bool CustomLayout::IsCupEmpty(u32 cup) {
    for(u32 row = 0; row < 4; ++row) if(GetTrack(cup * 4 + row) != CupsConfig::emptyPlace) return false;
    return true;
}

u32 CustomLayout::GetUsedCupCount() {
    u32 count = cupCount;
    while(count > 0 && IsCupEmpty(count - 1)) --count;
    return count;
}

u32 CustomLayout::GetTrackCount() {
    u32 count = 0;
    for(u32 place = 0; place < GetPlaceCount(); ++place) if(file->places[place].track != CupsConfig::emptyPlace) ++count;
    return count;
}

bool CustomLayout::HasTrack(u16 track) {
    for(u32 place = 0; place < GetPlaceCount(); ++place) if(file->places[place].track == track) return true;
    return false;
}

bool CustomLayout::RemoveTrack(u16 track) {
    bool isRemoved = false;
    for(u32 place = 0; place < GetPlaceCount(); ++place) {
        if(file->places[place].track != track) continue;
        SetTrack(place, CupsConfig::emptyPlace);
        isRemoved = true;
    }
    return isRemoved;
}

void CustomLayout::Copy(const u16* places, u32 count) {
    for(u32 place = 0; place < GetPlaceCount(); ++place) SetTrack(place, place < count ? places[place] : CupsConfig::emptyPlace);
}

void CustomLayout::Clear() {
    Copy(nullptr, 0);
}

void CustomLayout::CloseGaps() {
    const Place none ={ 0, 0, CupsConfig::emptyPlace, 0 };
    u32 count = 0;
    for(u32 place = 0; place < GetPlaceCount(); ++place) {
        if(file->places[place].track == CupsConfig::emptyPlace) continue;
        const Place cur = file->places[place];
        file->places[place] = none;
        file->places[count++] = cur;
    }
}

u32 CustomLayout::Tidy(u32 cup) {
    const Place none ={ 0, 0, CupsConfig::emptyPlace, 0 };
    u32 count = 0; //the cups with a track so far
    u32 newCup = 0;
    for(u32 i = 0; i < cupCount; ++i) {
        if(i == cup) newCup = count; //an empty one: the cup that takes its number
        Place tracks[4];
        u32 trackCount = 0;
        for(u32 row = 0; row < 4; ++row) {
            Place& cur = file->places[i * 4 + row];
            if(cur.track == CupsConfig::emptyPlace) continue;
            tracks[trackCount++] = cur;
            cur = none;
        }
        if(trackCount == 0) continue;
        for(u32 row = 0; row < trackCount; ++row) file->places[count * 4 + row] = tracks[row];
        ++count;
    }
    return newCup < count || count == 0 ? newCup : count - 1;
}

}//namespace Pulsar
