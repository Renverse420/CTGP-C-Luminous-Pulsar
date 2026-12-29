#include <kamek.hpp>
#include <MarioKartWii/Archive/ArchiveMgr.hpp>
#include <MarioKartWii/Scene/GameScene.hpp>
#include <core/rvl/dvd/dvd.hpp>
#include <core/rvl/OS/OS.hpp>
#include <core/egg/Decomp.hpp>
#include <core/egg/DVD/DvdRipper.hpp>
#include <core/System/SystemManager.hpp>
#include <core/nw4r/ut/Misc.hpp>
#include <include/c_string.h>
#include <PulsarSystem.hpp>
#include <IO/MyStuff.hpp>

namespace Pulsar {

/*The pack's menu archives (2026-12-14): one file, Binaries\LumMenus.pul (/Binaries/LumMenus.pul, made by .claude\tools\packconfig\
menu_container_build.ps1 from the archives in Desktop\Pulsar\input_menus), from which LoadFromMenus builds an archive when a menu
needs one. Also the menus' background models (/Scene/Model/Backmodel.szs) and the globe's (/Scene/Model/Earth.szs), and the globe
itself (/contents/globe.arc's earth.brres.LZ, which the game streams from the disc: LoadEarthLZ), each the pack's only when the
disc's file is the original. The boot screen (Strap) too, since Beta 68: RipFromDiscHook. The 17 menu videos the pack leaves blank:
RequestMovie. Until 2026-12-14 the XML put the pack's whole archives in the place of the game's, so a player's own archive and the pack's
could not both be there. The UI holder has 4 archives, the common holder 3:
  [0] the menu's own, /Scene/UI/<Menu>.szs      for Title, Race, Globe, Channel, MenuSingle, MenuOther and, since Beta 166, MenuMulti (the
                                                 multiplayer menus: MenuSingle's files wherever the game's two archives have the same) the
                                                 pack's when the disc's is the game's original, otherwise the disc's (the player's own, through
                                                 My Stuff)
  [1] its language one, <Menu>_<lang>.szs        for Title and Race the pack's unless My Stuff has one (until 2026-12-29: when the disc's
                                                 is an original, IsFromMyStuff): since Beta 124 the part of
                                                 Language each of them needs (LangTitle 1.9 MB, LangRace 1.5 MB; Language, all 3 MB, with an
                                                 older LumMenus.pul)
  [2] /UIAssets.szs (menus), /RaceAssets.szs (race)
  [3] when [0] or [1] is the player's own: what the pack's pages need on top of it (<Menu>Added, <Menu>LangAdded or <Menu>AllAdded,
      files the game's archives lack); otherwise Empty (a layout link needs an archive)
A player's own archive is used as it is: the game's archive and the pack's changes to it can't both be in memory (the Title menu's
take about 8 MB more than it has free). The game's archives have the same size on the Japanese, European and US discs; another size
is someone else's archive. Searching is as before: [3] only has paths the game's archives lack.
The Korean disc (since 2026-12-15) names its menu archives <Menu>_R.szs (the base) and <Menu>_K.szs (Korean, loaded first), its own sizes,
and keeps many of the base's files in its language archives instead. On it the pack's base archives (from the other discs' files) take
the place of its _R ones as above, Language that of Title_K and Race_K, and for the other menus <Menu>Ko, the Korean archive's texts
alone (message/*.bmg): the whole Korean archive next to the pack's base would hold its copies of the base's files twice (1.5 MB more
in MenuSingle and Channel) and, searched before the base, would hide the pack's changes to them. The game finds the files it asks
for in the last archive that has them ([3] first). Its fonts: the Korean game loads kart_font_korea.brfnt and its layouts still name
kart_kanji_font.brfnt, as the pack's do; the Korean font has every ASCII character the pack's texts use
Without LumMenus.pul (an older pack), the game's archives and UIAssets in [3].*/
kmWrite32(0x8052a108, 0x38800003); //Add one archive to CommonArchiveHolder
kmWrite32(0x8052a188, 0x38800004); //Add two archives to UIArchiveHolder

struct PackMenu {
    const char* name;
    u32 originalSize;
    bool hasLanguage; //the pack's Language takes the place of its language archives
    u32 koreanSize; //the Korean disc's <Menu>_R.szs
    u32 koreanLanguageSize; //and its <Menu>_K.szs: Language or <Menu>Ko in its place
};
static const PackMenu packMenus[] = {
    { "Title", 1721264, true, 1679455, 399685 }, { "Race", 999175, true, 999175, 269565 }, { "Globe", 685243, false, 641695, 94220 },
    { "Channel", 2202957, false, 1753919, 529915 }, { "MenuSingle", 1331300, false, 1131230, 416092 },
    { "MenuOther", 1922488, false, 1878801, 116923 }, { "MenuMulti", 957459, false, 957459, 97997 }
};
static bool IsKoreanDisc() { return *reinterpret_cast<const char*>(0x80000003) == 'K'; } //the disc's id, RMCK
//Title_<lang> and Race_<lang>: E F G I S (Europe), U M Q (US), J
static const u32 titleLanguageSizes[] = { 307364, 308140, 309190, 308234, 308199, 307162, 308556, 309266, 306065 };
static const u32 raceLanguageSizes[] = { 238902, 319398, 234886, 272955, 283517, 238490, 289275, 327504, 235166 };

static const char uiAssets[] = "/UIAssets.szs";
static const char raceAssets[] = "/RaceAssets.szs";

static const PackMenu* loadingMenu = nullptr; //the pack's menu whose archives the UI holder is loading
static bool isPlayersBase = false; //its [0] is the player's own
static bool isPlayersLanguage = false; //its [1] is
static bool isPlayersTitle = false; //either is, and the menu is Title

//LumMenus.pul (big endian): a header, the archives, the runs (each a Yaz0 stream unpacked at an offset of the archive), then the data
static const char menusFile[] = "/Binaries/LumMenus.pul"; //Binaries\LumMenus.pul, through the XML's Binaries folder (LumMenus.bin with an XML line of its own in Betas 63-68)
static const u32 menusMagic = 0x4C554D4D; //LUMM
struct MenusHeader {
    u32 magic;
    u32 version;
    u32 archiveCount;
    u32 runCount;
};
struct MenusArchive {
    char name[16];
    u32 headerOffset; //the U8 header and file table, read as they are to the archive's start
    u32 headerSize;
    u32 imageSize; //the archive in memory
    u32 firstRun;
    u32 runCount;
    u32 maxRunSize; //its largest run, packed
    u32 padding[2];
};
struct MenusRun {
    u32 srcOffset; //in LumMenus.pul, packed
    u32 srcSize;
    u32 dstOffset; //in the archive, unpacked
    u32 dstSize;
};
//a run stored as it is (not Yaz0): the top bit of srcSize (version 2)
static const u32 storedRun = 0x80000000;
static const u32 u8Magic = 0x55AA382D;
static const u32 yaz0Magic = 0x59617A30;

/*The header, the archives and the runs of LumMenus.pul, 5 KB, read once a game (since 2026-12-25; before, for each archive of every menu and race).
Again if the name stands for another file since (a downloaded beta's); null if it can't be read or isn't one*/
static const MenusHeader* GetMenusTables(DVD::FileInfo& info) {
    static const MenusHeader* tables = nullptr;
    static u32 tablesPlace = 0, tablesFileSize = 0;
    if(tables != nullptr && tablesPlace == info.startAddr && tablesFileSize == info.length) return tables;
    alignas(0x20) u8 start[0x20];
    if(DVD::ReadPrio(&info, start, 0x20, 0, 2) < 0x20) return nullptr;
    const MenusHeader* header = reinterpret_cast<const MenusHeader*>(start);
    if(header->magic != menusMagic || (header->version != 1 && header->version != 2) || header->archiveCount > 64 || header->runCount > 4096) return nullptr;
    const u32 size = nw4r::ut::RoundUp(sizeof(MenusHeader) + header->archiveCount * sizeof(MenusArchive) + header->runCount * sizeof(MenusRun), 0x20);
    void* read = System::AllocPermanent(size);
    if(read == nullptr) return nullptr;
    if(DVD::ReadPrio(&info, read, size, 0, 2) < static_cast<s32>(size)) {
        EGG::Heap::free(read, nullptr);
        return nullptr;
    }
    tables = static_cast<const MenusHeader*>(read); //another file's before: they stay, it happens once at most
    tablesPlace = info.startAddr;
    tablesFileSize = info.length;
    return tables;
}

//how many of the runs from r on one read brings into limit bytes, and up to where: those that follow each other in the file, with small gaps read too
static const u32 readSize = 0x40000, readGap = 0x4000;
static u32 CountRunsAtOnce(const MenusRun* runs, u32 r, u32 end, u32 limit, u32& readEnd) {
    const u32 start = runs[r].srcOffset;
    u32 count = 0;
    readEnd = start;
    for(; r + count < end; ++count) {
        const MenusRun& run = runs[r + count];
        if((run.srcSize & storedRun) != 0 || (run.srcSize & 0x1F) != 0 || (run.srcOffset & 0x1F) != 0) break;
        if(run.srcOffset < readEnd || run.srcOffset - readEnd > readGap || run.srcOffset + run.srcSize - start > limit) break;
        readEnd = run.srcOffset + run.srcSize;
    }
    return count;
}

//Builds the archive called name from LumMenus.pul in file's place, as ArchiveFile::Load would have loaded an .szs: the archive from
//mountHeap (freed by ArchiveFile::Unmount), the packed runs, a few at a time, in workHeap as the game's compressed file was. False without
static bool LoadFromMenus(ArchiveFile* file, const char* name, EGG::Heap* mountHeap, s32 allocDirection, EGG::Heap* workHeap) {
    if(file->status != ARCHIVE_STATUS_NONE) return false; //as ArchiveFile::Load, which loads nothing then
    DVD::FileInfo info;
    if(!DVD::Open(menusFile, &info)) return false;
    EGG::Heap* work = workHeap != nullptr ? workHeap : mountHeap;
    bool isDone = false;
    u8* image = nullptr;
    u8* packed = nullptr;
    const MenusArchive* archive = nullptr;
    const MenusHeader* header = GetMenusTables(info);
    if(header != nullptr) {
        const MenusArchive* archives = reinterpret_cast<const MenusArchive*>(&header[1]);
        const MenusRun* runs = reinterpret_cast<const MenusRun*>(&archives[header->archiveCount]);
        for(u32 i = 0; i < header->archiveCount; ++i) if(strncmp(archives[i].name, name, sizeof(archives[i].name)) == 0) archive = &archives[i];
        if(archive != nullptr && archive->firstRun + archive->runCount <= header->runCount && archive->headerSize <= archive->imageSize
            && (archive->headerSize & 0x1F) == 0 && (archive->imageSize & 0x1F) == 0) {
            image = EGG::Heap::alloc<u8>(archive->imageSize, allocDirection < 0 ? -0x20 : 0x20, mountHeap);
            u32 packedSize = archive->maxRunSize; //the least that works, one run at a time
            if(packedSize > 0) {
                if(packedSize < readSize) {
                    packed = EGG::Heap::alloc<u8>(readSize, -0x20, work);
                    if(packed != nullptr) packedSize = readSize;
                }
                if(packed == nullptr) packed = EGG::Heap::alloc<u8>(packedSize, -0x20, work);
            }
            if(image != nullptr && (packed != nullptr || packedSize == 0)
                && DVD::ReadPrio(&info, image, archive->headerSize, archive->headerOffset, 2) >= static_cast<s32>(archive->headerSize)
                && *reinterpret_cast<const u32*>(image) == u8Magic) {
                isDone = true;
                const u32 end = archive->firstRun + archive->runCount;
                for(u32 r = archive->firstRun; r < end && isDone;) {
                    const MenusRun& first = runs[r];
                    if((first.srcSize & storedRun) != 0) { //straight into place
                        const u32 srcSize = first.srcSize & ~storedRun;
                        isDone = (srcSize & 0x1F) == 0 && (first.dstOffset & 0x1F) == 0 && first.dstOffset >= archive->headerSize
                            && first.dstSize <= archive->imageSize - first.dstOffset && srcSize == first.dstSize
                            && DVD::ReadPrio(&info, image + first.dstOffset, srcSize, first.srcOffset, 2) >= static_cast<s32>(srcSize);
                        ++r;
                        continue;
                    }
                    u32 readEnd;
                    const u32 count = CountRunsAtOnce(runs, r, end, packedSize, readEnd);
                    const u32 size = readEnd - first.srcOffset;
                    if(count == 0 || DVD::ReadPrio(&info, packed, size, first.srcOffset, 2) < static_cast<s32>(size)) {
                        isDone = false;
                        break;
                    }
                    for(const MenusRun* run = &first; run < &first + count; ++run) {
                        u8* source = packed + (run->srcOffset - first.srcOffset);
                        if((run->dstOffset & 0x1F) != 0 || run->dstOffset < archive->headerSize || run->dstSize > archive->imageSize - run->dstOffset
                            || reinterpret_cast<const u32*>(source)[0] != yaz0Magic || reinterpret_cast<const u32*>(source)[1] != run->dstSize) {
                            isDone = false;
                            break;
                        }
                        EGG::Decomp::decodeSZS(source, image + run->dstOffset);
                    }
                    r += count;
                }
            }
        }
    }
    if(packed != nullptr) EGG::Heap::free(packed, work);
    DVD::Close(&info);
    if(!isDone) {
        if(image != nullptr) EGG::Heap::free(image, mountHeap);
        if(archive != nullptr) OS::Report("Pulsar: %s in %s could not be read\n", name, menusFile);
        return false;
    }
    file->rawArchive = image;
    file->archiveSize = archive->imageSize;
    file->archiveHeap = mountHeap;
    file->Mount(mountHeap);
    OS::Report("Pulsar: %s from %s\n", name, menusFile);
    return true;
}

//The models and the globe: the pack's from LumMenus.pul when the disc's file has the original's size (the same on the three discs)
struct PackFile {
    const char* path; //the end of the path the game asks for, case ignored
    const char* name; //in LumMenus.pul
    u32 originalSize;
};
static const PackFile packFiles[] = {
    { "Scene/Model/Backmodel.szs", "Backmodel", 238583 }, { "Scene/Model/Earth.szs", "Earth", 156240 }
};
static char ToLower(char c) { return c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c; }
static const PackFile* GetPackFile(const char* path) {
    const u32 length = strlen(path);
    for(u32 i = 0; i < sizeof(packFiles) / sizeof(packFiles[0]); ++i) {
        const u32 end = strlen(packFiles[i].path);
        if(length < end) continue;
        const char* tail = path + length - end;
        u32 j = 0;
        while(j < end && ToLower(tail[j]) == ToLower(packFiles[i].path[j])) ++j;
        if(j == end && (tail == path || tail[-1] == '/')) return &packFiles[i];
    }
    return nullptr;
}
static u32 GetDiscSize(const char* path);
//The pack's language archive for the title menu or the races: its part of Language (menu_trim.py makes them; a file of neither of the game's language
//archives is in both), or all of Language from a LumMenus.pul that has no parts yet
static bool LoadLanguage(ArchiveFile* file, const char* menuName, EGG::Heap* mountHeap, s32 allocDirection, EGG::Heap* workHeap) {
    return LoadFromMenus(file, menuName[0] == 'T' ? "LangTitle" : "LangRace", mountHeap, allocDirection, workHeap)
        || LoadFromMenus(file, "Language", mountHeap, allocDirection, workHeap);
}
//The archive without a file that the UI holder's 4th place has when nothing else belongs there (a layout link needs an archive): made here, as
//LoadFromMenus would have loaded LumMenus.pul's Empty (three reads from the disc at every menu and race until Beta 122)
static bool MountEmpty(ArchiveFile* file, EGG::Heap* mountHeap, s32 allocDirection) {
    static const u32 empty[0x10] = { u8Magic, 0x20, 13, 0x40, 0, 0, 0, 0, 0x01000000, 0, 1, 0, 0, 0, 0, 0 }; //the root folder alone
    if(file->status != ARCHIVE_STATUS_NONE) return false;
    u8* image = EGG::Heap::alloc<u8>(sizeof(empty), allocDirection < 0 ? -0x20 : 0x20, mountHeap);
    if(image == nullptr) return false;
    memcpy(image, empty, sizeof(empty));
    file->rawArchive = image;
    file->archiveSize = sizeof(empty);
    file->archiveHeap = mountHeap;
    file->Mount(mountHeap);
    return true;
}
static bool LoadPackFile(ArchiveFile* file, const char* path, EGG::Heap* mountHeap, s32 allocDirection, EGG::Heap* workHeap) {
    const PackFile* pack = GetPackFile(path);
    if(pack == nullptr || GetDiscSize(path) != pack->originalSize) return false; //not one of them, or the player's own
    return LoadFromMenus(file, pack->name, mountHeap, allocDirection, workHeap);
}

//Where a file of an archive of LumMenus.pul lies in LumMenus.pul: only in a run stored as it is (the globe's earth.brres.LZ, already
//compressed), so that the game can read it from there itself. The file by its name, in any folder, case ignored
static bool FindInMenus(const char* archiveName, const char* fileName, EGG::Heap* work, u32& offset, u32& size) {
    DVD::FileInfo info;
    if(!DVD::Open(menusFile, &info)) return false;
    bool isFound = false;
    u8* tables = nullptr;
    u8* fst = nullptr;
    MenusHeader* header = EGG::Heap::alloc<MenusHeader>(0x20, -0x20, work);
    if(header != nullptr && DVD::ReadPrio(&info, header, 0x20, 0, 2) >= 0x20 && header->magic == menusMagic && header->version == 2
        && header->archiveCount <= 64 && header->runCount <= 4096) {
        const u32 tablesSize = nw4r::ut::RoundUp(sizeof(MenusHeader) + header->archiveCount * sizeof(MenusArchive) + header->runCount * sizeof(MenusRun), 0x20);
        tables = EGG::Heap::alloc<u8>(tablesSize, -0x20, work);
        if(tables != nullptr && DVD::ReadPrio(&info, tables, tablesSize, 0, 2) >= static_cast<s32>(tablesSize)) {
            const MenusArchive* archives = reinterpret_cast<const MenusArchive*>(tables + sizeof(MenusHeader));
            const MenusRun* runs = reinterpret_cast<const MenusRun*>(&archives[header->archiveCount]);
            const MenusArchive* archive = nullptr;
            for(u32 i = 0; i < header->archiveCount; ++i) if(strncmp(archives[i].name, archiveName, sizeof(archives[i].name)) == 0) archive = &archives[i];
            if(archive != nullptr && archive->firstRun + archive->runCount <= header->runCount && (archive->headerSize & 0x1F) == 0 && archive->headerSize >= 0x40) {
                fst = EGG::Heap::alloc<u8>(archive->headerSize, -0x20, work);
                if(fst != nullptr && DVD::ReadPrio(&info, fst, archive->headerSize, archive->headerOffset, 2) >= static_cast<s32>(archive->headerSize)
                    && *reinterpret_cast<const u32*>(fst) == u8Magic) {
                    const u32 rootOffset = reinterpret_cast<const u32*>(fst)[1];
                    const u32* nodes = reinterpret_cast<const u32*>(fst + rootOffset);
                    const u32 count = nodes[2];
                    const char* names = reinterpret_cast<const char*>(fst + rootOffset + count * 12);
                    const u32 nameLength = strlen(fileName);
                    for(u32 n = 1; n < count && !isFound && rootOffset + (count * 12) <= archive->headerSize; ++n) {
                        const u32* node = &nodes[n * 3];
                        if((node[0] >> 24) != 0) continue; //a folder
                        const char* name = names + (node[0] & 0xFFFFFF);
                        if(reinterpret_cast<const u8*>(name) >= fst + archive->headerSize - nameLength) continue;
                        u32 j = 0;
                        while(j < nameLength && ToLower(name[j]) == ToLower(fileName[j])) ++j;
                        if(j != nameLength || name[j] != '\0') continue;
                        for(u32 r = archive->firstRun; r < archive->firstRun + archive->runCount; ++r) {
                            const MenusRun& run = runs[r];
                            if((run.srcSize & storedRun) == 0 || node[1] < run.dstOffset || node[1] + node[2] > run.dstOffset + run.dstSize) continue;
                            offset = run.srcOffset + (node[1] - run.dstOffset);
                            size = node[2];
                            isFound = true;
                            break;
                        }
                    }
                }
            }
        }
    }
    if(fst != nullptr) EGG::Heap::free(fst, work);
    if(tables != nullptr) EGG::Heap::free(tables, work);
    if(header != nullptr) EGG::Heap::free(header, work);
    DVD::Close(&info);
    return isFound;
}

//The globe: ArchiveMgr::LoadEarthBrres (3 of them) reads /contents/globe.arc's file table from the disc and streams its earth.brres.LZ
//from there, unpacking it as it reads. When the disc's globe.arc is the original, the pack's from LumMenus.pul instead
static const u32 globeArcSize = 10328143;
static void* LoadEarthLZ(const char* path, EGG::StreamDecompLZ* stream, void* buffer, EGG::Heap* heap, EGG::DvdRipper::EAllocDirection allocDirection,
    u32 offset, u32 size, u32 r10) {
    u32 menusOffset = 0, menusSize = 0;
    if(GetDiscSize(path) == globeArcSize && FindInMenus("GlobeArc", "earth.brres.LZ", heap, menusOffset, menusSize)) {
        OS::Report("Pulsar: the globe from %s\n", menusFile);
        path = menusFile;
        offset = menusOffset;
        size = menusSize;
    }
    return EGG::DvdRipper::LoadToMainRAMLZDecomp(path, stream, buffer, heap, allocDirection, offset, size, r10);
}
//The menus' videos the pack leaves blank (until Beta 66 the XML put menus\Noview.thp, random bytes, in their place, so that the movie
//player couldn't prepare them and nothing showed): MovieManager::RequestPrepare copies the path it is given (its strncpy, here) for its
//task thread, which opens it; it gets /LumMenus.pul instead, no THP either, and gives up the same way. Only when the disc's video is the
//game's original (the same size on the Japanese, European and US discs): a video of the player's own still plays
struct BlankVideo {
    const char* path; //the end of the path, case ignored
    u32 originalSize;
};
static const BlankVideo blankVideos[] = {
    { "thp/battle/battle_cup_select.thp", 24902032 }, { "thp/battle/battle_retro.thp", 40236880 }, { "thp/battle/battle_select.thp", 19430320 },
    { "thp/battle/battle_wii.thp", 40324144 }, { "thp/button/indiv_team.thp", 26297744 }, { "thp/button/multi_top.thp", 44987792 },
    { "thp/button/single_top.thp", 30509776 }, { "thp/course/banana.thp", 20162128 }, { "thp/course/cup_select.thp", 41433232 },
    { "thp/course/flower.thp", 20236976 }, { "thp/course/kinoko.thp", 20223184 }, { "thp/course/konoha.thp", 20284816 },
    { "thp/course/koura.thp", 20207216 }, { "thp/course/special.thp", 20215984 }, { "thp/course/star.thp", 20188240 },
    { "thp/course/thunder.thp", 20185360 }, { "thp/title/top_menu.thp", 29089296 }
};
static bool PathEndsWith(const char* path, const char* tail) {
    const u32 length = strlen(path), end = strlen(tail);
    if(length < end) return false;
    const char* from = path + length - end;
    for(u32 j = 0; j < end; ++j) if(ToLower(from[j]) != ToLower(tail[j])) return false;
    return from == path || from[-1] == '/';
}
static char* RequestMovie(char* dest, const char* path, size_t size) {
    for(u32 i = 0; i < sizeof(blankVideos) / sizeof(blankVideos[0]); ++i) {
        if(!PathEndsWith(path, blankVideos[i].path)) continue;
        if(GetDiscSize(path) == blankVideos[i].originalSize && GetDiscSize(menusFile) != 0) path = menusFile;
        break;
    }
    return strncpy(dest, path, size);
}
kmCall(0x80529e24, RequestMovie);

//The boot screen: StrapScene::enter reads /Boot/Strap/<region>/<language>.szs (Yaz0) with SystemManager::RipFromDisc before the game's
//module is linked. This code is there already (the loader takes it in at the end of EGG::TSystem::InitMemory and applies its patches to
//main.dol at once, those to StaticR after the link), but nothing of StaticR may be used yet: only main.dol's functions below. When the
//disc's file is an original (until Beta 68 the XML put menus\Strap.szs in the place of all 10), LumMenus.pul's strap.szs, stored as it
//is, in a buffer of the size and heap RipFromDisc would have given; a boot screen of the player's own is read as usual (My Stuff, which
//knows its setting before the settings are read: MyStuff::ReadEarly)
static const u32 strapSizes[] = { //Europe: Dutch, English, French, German, Italian, Spanish; US: English (French and Spanish as Europe's); Japan;
    304878, 299969, 317803, 326932, 305184, 305751, 290147, 318534, 141552 //Korea (kr/Korean.szs: 4:3 pictures only, the pack's has both)
};
static bool IsStrapPath(const char* path) {
    static const char folder[] = "/boot/strap/";
    for(const char* c = path; *c != '\0'; ++c) {
        u32 j = 0;
        while(folder[j] != '\0' && ToLower(c[j]) == folder[j]) ++j;
        if(folder[j] == '\0') return true;
    }
    return false;
}
//SystemManager::RipFromDisc(path, heap, allocFromHead, size), whole: the game's goes straight on to RipFromDiscImpl, as this does
static void* RipFromDiscHook(const char* path, EGG::Heap* heap, bool allocFromHead, u32* size) {
    if(IsStrapPath(path)) {
        MyStuff::ReadEarly();
        const u32 discSize = GetDiscSize(path);
        bool isOriginal = false;
        for(u32 i = 0; i < sizeof(strapSizes) / sizeof(strapSizes[0]); ++i) if(strapSizes[i] == discSize) isOriginal = true;
        u32 offset = 0, length = 0;
        DVD::FileInfo info;
        if(isOriginal && FindInMenus("Strap", "strap.szs", heap, offset, length) && DVD::Open(menusFile, &info)) {
            const u32 rounded = nw4r::ut::RoundUp(length, 0x20);
            void* buffer = EGG::Heap::alloc(rounded, allocFromHead ? 0x20 : -0x20, heap);
            const bool isRead = buffer != nullptr && DVD::ReadPrio(&info, buffer, rounded, offset, 2) >= static_cast<s32>(length);
            DVD::Close(&info);
            if(isRead) {
                if(size != nullptr) *size = length;
                OS::Report("Pulsar: the boot screen from %s\n", menusFile);
                return buffer;
            }
            if(buffer != nullptr) EGG::Heap::free(buffer, heap);
        }
    }
    return SystemManager::sInstance->RipFromDiscImpl(path, heap, allocFromHead, size, nullptr);
}
kmBranch(0x8000b5c8, RipFromDiscHook);

//On a 16:9 screen the Korean game draws this picture only in the middle, as wide as on a 4:3 one, with white beside it: its own has no 16:9 version. Full width
//as on the other discs: StrapScene::draw no longer asks whether the screen is wide. A Korean address, region writes have the disc's own
kmRegionWrite32(0x80007e28, 0x4800000c, 'K');

/*
The boot screen ends at the first button press after its first second (StrapScene::calc, which asks StrapScene::CheckInput), or after about
20 seconds. With the loader used until 2026-12-15 the game saw a press there without any button being pressed, so the screen was gone 1.5
seconds after the game's code was loaded; with the loader after it, it saw none and stayed its 20 seconds (the two leave different things on
the stack the check runs on, and nothing else differs between them there). The early end is kept on purpose now, so that starting the game
takes no longer than it did. Only main.dol is loaded this early: the function may call nothing else
*/
static bool EndBootScreen(void* strapScene) { return true; }
kmBranch(0x800077c8, EndBootScreen);

kmCall(0x8054250c, LoadEarthLZ);
kmCall(0x80542668, LoadEarthLZ);
kmCall(0x80542728, LoadEarthLZ);

static u32 GetDiscSize(const char* path) { //0 when the disc has no such file
    DVD::FileInfo info;
    if(!DVD::Open(path, &info)) return 0;
    const u32 size = info.length;
    DVD::Close(&info);
    return size;
}

//"/Scene/UI/Title_E.szs" -> "Title" (and isLanguage), nullptr for a menu the pack has no archive of; on the Korean disc "Title_R.szs" is the base
static const PackMenu* GetPackMenu(const char* path, bool& isLanguage) {
    const char* name = path;
    for(const char* c = path; *c != '\0'; ++c) if(*c == '/') name = c + 1;
    u32 length = strlen(name);
    if(length <= 4 || strcmp(&name[length - 4], ".szs") != 0) return nullptr;
    length -= 4;
    isLanguage = length > 2 && name[length - 2] == '_';
    if(isLanguage) {
        if(name[length - 1] == 'R' && IsKoreanDisc()) isLanguage = false; //the Korean disc's base archives are <Menu>_R.szs
        length -= 2;
    }
    for(u32 i = 0; i < sizeof(packMenus) / sizeof(packMenus[0]); ++i) {
        const char* packName = packMenus[i].name;
        u32 j = 0;
        while(j < length && packName[j] != '\0' && packName[j] == name[j]) ++j;
        if(j == length && packName[j] == '\0') return &packMenus[i];
    }
    return nullptr;
}

static bool IsOriginalLanguage(const PackMenu& menu, u32 size) {
    const u32* sizes = menu.name[0] == 'T' ? titleLanguageSizes : raceLanguageSizes;
    for(u32 i = 0; i < 9; ++i) if(sizes[i] == size) return true;
    return false;
}

//A language archive of the player's own comes from My Stuff. One that only isn't Nintendo's is the disc image's (2026-12-29: images made for another online service have texts of
//their own in it), and that is no choice of the player's: the pack's goes in as with any other image. Its title picture and the image's logo didn't fit each other
static bool IsFromMyStuff(const char* path) { return DVD::ConvertPathToEntryNum(path) != MyStuff::GetEntryNumWithout(path); }

//The title's layout is in the language archive and the pictures that it names are in the menu's, and only the two of the same maker fit each other: with one of them the
//player's and the pack's other one, the layout would be without its pictures (the game crashes) or have another one's. So when either is the player's, both are
//the disc's, the player's file and the game's other one, and [3] brings what the pack adds to the two, as on the Korean disc
static bool HasPlayersTitle(const PackMenu& menu, const char* path, const char* languageSuffix) { //"/Scene/UI/Title.szs", "_E.szs"
    if(GetDiscSize(path) != menu.originalSize) return true;
    char languagePath[0x40];
    const u32 length = strlen(path) - 4;
    if(languageSuffix == nullptr || length + strlen(languageSuffix) >= sizeof(languagePath)) return false;
    strcpy(languagePath, path);
    strcpy(&languagePath[length], languageSuffix);
    return IsFromMyStuff(languagePath) && !IsOriginalLanguage(menu, GetDiscSize(languagePath));
}
bool IsPlayersTitle() { return isPlayersTitle; } //for UI/UIColor.cpp

//The Korean disc's UI holder loads <Menu>_K.szs first ([0]) and <Menu>_R.szs second ([1]): its base is searched before its language
//archive, the other discs' the other way round. When both are the originals, the pack's archives go in as on the other discs, the base
//in [0] and Language (Title, Race) or <Menu>Ko (the Korean texts alone) in [1], so that they are searched as they were made to be (the
//title screen's pictures are in both Title and Language). Otherwise both stay the disc's, as the game loads them (a player's own Korean
//archive and the game's other one belong together: the Korean base lacks files its language archive has), and [3] gets the pack's added
//files. Returns true when it loaded the archive; path can change to the menu's other archive (Korean texts missing from LumMenus.pul)
static bool isKoreanPackMenu = false; //this menu's two archives are the pack's
static bool LoadKoreanMenu(ArchiveFile* file, const char*& path, const PackMenu& menu, bool isFirst, EGG::Heap* decompressedHeap,
    s32 allocDirection, EGG::Heap* archiveHeap) {
    static char otherPath[0x40];
    const u32 length = strlen(path);
    if(length < 6 || length >= sizeof(otherPath)) return false;
    strcpy(otherPath, path);
    char& letter = otherPath[length - 5]; //<Menu>_K.szs or <Menu>_R.szs
    if(isFirst) {
        letter = 'R';
        isKoreanPackMenu = (GetDiscSize(path) == menu.koreanLanguageSize || !IsFromMyStuff(path)) && GetDiscSize(otherPath) == menu.koreanSize;
        if(isKoreanPackMenu && LoadFromMenus(file, menu.name, decompressedHeap, allocDirection, archiveHeap)) return true;
        isKoreanPackMenu = false;
        isPlayersBase = true; //[3]: the pack's added files
        isPlayersLanguage = menu.hasLanguage;
        return false;
    }
    if(!isKoreanPackMenu) return false;
    char name[0x10];
    snprintf(name, sizeof(name), "%sKo", menu.name);
    if(menu.hasLanguage ? LoadLanguage(file, menu.name, decompressedHeap, allocDirection, archiveHeap)
        : LoadFromMenus(file, name, decompressedHeap, allocDirection, archiveHeap)) return true;
    letter = 'K'; //no Korean texts in LumMenus.pul: the disc's whole language archive, which has them
    path = otherPath;
    return false;
}

void LoadAssetsFile(ArchiveFile* file, const char* path, EGG::Heap* decompressedHeap, bool isCompressed, s32 allocDirection,
    EGG::Heap* archiveHeap, EGG::Archive::FileInfo* info) {
    const ArchiveMgr* archiveMgr = ArchiveMgr::sInstance;
    const ArchivesHolder* ui = archiveMgr->archivesHolders[ARCHIVE_HOLDER_UI];
    const ArchivesHolder* common = archiveMgr->archivesHolders[ARCHIVE_HOLDER_COMMON];
    if(LoadPackFile(file, path, decompressedHeap, allocDirection, archiveHeap)) return; //the models
    if(ui != nullptr && (file == &ui->archives[0] || file == &ui->archives[1])) {
        bool isLanguage = false;
        const PackMenu* menu = GetPackMenu(path, isLanguage);
        const bool isKorean = IsKoreanDisc();
        if(file == &ui->archives[0]) {
            loadingMenu = isLanguage && !isKorean ? static_cast<const PackMenu*>(nullptr) : menu; //the Korean disc's [0] is its language one
            const bool isTitle = loadingMenu != nullptr && loadingMenu->name[0] == 'T';
            isPlayersTitle = isTitle && !isKorean && HasPlayersTitle(*loadingMenu, path, ui->archiveSuffixes[1]);
            isPlayersBase = isPlayersTitle;
            isPlayersLanguage = isPlayersTitle;
        }
        if(menu != nullptr && menu == loadingMenu) {
            if(isKorean) {
                if(LoadKoreanMenu(file, path, *menu, file == &ui->archives[0], decompressedHeap, allocDirection, archiveHeap)) return;
            }
            else {
                const u32 size = GetDiscSize(path);
                if(!isLanguage) {
                    if(isPlayersBase || size != menu->originalSize) isPlayersBase = true;
                    else if(LoadFromMenus(file, menu->name, decompressedHeap, allocDirection, archiveHeap)) return;
                }
                else if(menu->hasLanguage) {
                    if(isPlayersLanguage || (IsFromMyStuff(path) && !IsOriginalLanguage(*menu, size))) isPlayersLanguage = true;
                    else if(LoadLanguage(file, menu->name, decompressedHeap, allocDirection, archiveHeap)) return;
                }
            }
        }
    }
    else if(ui != nullptr && file == &ui->archives[2]) path = GameScene::GetCurrent()->id == SCENE_ID_RACE ? raceAssets : uiAssets;
    else if(ui != nullptr && file == &ui->archives[3]) {
        if(loadingMenu != nullptr && (isPlayersBase || isPlayersLanguage)) {
            char name[0x20];
            snprintf(name, sizeof(name), "%s%s", loadingMenu->name, !isPlayersLanguage ? "Added" : isPlayersBase ? "AllAdded" : "LangAdded");
            if(LoadFromMenus(file, name, decompressedHeap, allocDirection, archiveHeap)) return;
        }
        if(GetDiscSize(menusFile) != 0 && MountEmpty(file, decompressedHeap, allocDirection)) return;
        path = uiAssets; //without LumMenus.pul
    }
    else if(common != nullptr && file == &common->archives[2]) path = System::CommonAssets;
    file->Load(path, decompressedHeap, isCompressed, allocDirection, archiveHeap, info);
}
kmCall(0x8052aa2c, LoadAssetsFile);

}//namespace Pulsar
