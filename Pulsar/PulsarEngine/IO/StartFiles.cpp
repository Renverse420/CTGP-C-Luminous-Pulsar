#include <kamek.hpp>
#include <core/rvl/OS/OS.hpp>
#include <core/rvl/OS/OSCache.hpp>
#include <core/rvl/dvd/dvd.hpp>
#include <core/rvl/arc/arc.hpp>
#include <core/rvl/MEM/MEMexpHeap.hpp>
#include <core/rvl/RFL/RFL.hpp>
#include <core/rvl/HBM/HBM.hpp>
#include <core/egg/Decomp.hpp>
#include <core/nw4r/ut/Misc.hpp>
#include <core/System/SystemManager.hpp>
#include <MarioKartWii/Archive/ArchiveMgr.hpp>
#include <MarioKartWii/Archive/ArchiveHolder.hpp>
#include <MarioKartWii/Audio/AudioManager.hpp>
#include <MarioKartWii/Audio/GameAudioHeap.hpp>
#include <MarioKartWii/Audio/FileManager.hpp>
#include <MarioKartWii/Mii/MiiGroup.hpp>
#include <MarioKartWii/Scene/GameScene.hpp>
#include <MarioKartWii/System/HomeButton.hpp>
#include <MarioKartWii/UI/Section/SectionMgr.hpp>
#include <MarioKartWii/UI/Text/FontMgr.hpp>
#include <PulsarSystem.hpp>
#include <Settings/SettingsParam.hpp>
#include <UI/EventTable/RoomTable.hpp>
#include <IO/MyStuff.hpp>
#include <IO/FastLoads.hpp>
#include <IO/StartFiles.hpp>

extern "C" {
bool ArchiveMgrExecuteTask(ArchiveMgr* mgr, EGG::TaskThread::TaskFunction function, void* args); //80541c48: on the archive thread, back once it is done
//the fonts
bool ResFontSetResource(nw4r::ut::ResFont* font, void* brfnt); //800b28d0
void GameFontInit(Text::GameFont* font); //805d1214: a texture object for each of its sheets
void* GameNewArray(u32 size); //80229df0
void GXInvalidateTexAll(); //80171110
//the Mii parts
u8* MiiPartsLoader(); //800bc420, RFL::iGetLoader: 0x90 the parts' size, 0x94 where they are
void MiiPartsReadHeader(); //800bc810: where each kind of part begins
//the HOME menu
void* HomeMenuLoadFile(HomeMenuMgr* home, const char* path, EGG::Heap* heap, bool isPacked, u32* size); //8051d5e8
void HomeStopSounds(); //801770ac
void HomeDeleteSpeaker(void* speaker, int isFreeing); //801763a8, its destructor: ends its timers, and homeSpeaker is null then, so that a Wii Remote's late answer finds nothing
void OSCancelAlarm(void* alarm); //801a0964
s32 TPLBind(void* tpl); //801b7410
extern void* homeSpeaker; //80344930, its part for the Wii Remotes' speakers
extern u8* homeSound; //80344938: 0x1434c its archive, 0x146b4 and 0x146b8 its two files
extern u8* homeButton; //80344950, the menu itself
extern u8 homeRemoteTimers[]; //80344860, one for each Wii Remote: they run on for a second after the menu was closed
//the sound bank
void ArcPlayerStopAllSound(EGG::ArcPlayer* player); //80210fec
void* DisposeCallbackMgrGet(); //80090c00
void DisposeCallbackErase(void* mgr, void* callback); //80090d30
void* AudioFilesInit(nw4r::snd::SoundArchive* archive, nw4r::snd::SoundHeap* heap); //806feaa0
void AudioLoadControlsGroup(Audio::Manager* manager); //807175a0
u32 GameHeapSetType(Audio::GameHeap* heap, u32 type); //806fe084
}

namespace Pulsar {
namespace StartFiles {

static const u32 packedMagic = 0x59617A, u8Magic = 0x55AA382D, brfntMagic = 0x52464E54, tplMagic = 0x0020AF30, rsarMagic = 0x52534152, infoMagic = 0x46494E46, lettersMagic = 0x54474C50;
static const u32 moreRoom = 0x400000; //what a file of the player's may have on top of the game's: a broken one mustn't ask for all there is

//(packedMagic: "Yaz", whatever comes after it, as in EGG::Decomp::getExpandSize)
//The game's copies stay where they are for good. Their memory is given out once, at the game's start (later there is none to be had): as much as the largest file takes that
//the setting can bring
static u32 GetSize(s32 entry, bool isPacked) { //unpacked; 0: it isn't there, or not what it should be
    DVD::FileInfo info;
    if(entry < 0 || !DVD::FastOpen(entry, &info)) return 0;
    u32 size = info.length;
    if(isPacked) {
        alignas(0x20) u32 start[8];
        const bool isRead = size >= sizeof(start) && DVD::ReadPrio(&info, start, sizeof(start), 0, 2) == sizeof(start); //the game stops for good when asked for more than there is
        size = isRead && start[0] >> 8 == packedMagic ? start[1] : 0;
    }
    DVD::Close(&info);
    return size;
}
static u32 GetRoom(const char* path, s32 inUse, bool isPacked, u32 size) { //size: of the one in use
    u32 room = size;
    for(u32 mode = MENUSETTING2_MYSTUFF_DISABLED; mode <= MENUSETTING2_MYSTUFF_CTGP; ++mode) {
        const s32 entry = MyStuff::GetEntryNumFor(path, mode);
        if(entry == inUse) continue;
        const u32 other = GetSize(entry, isPacked);
        if(other > room && other <= size + moreRoom) room = other;
    }
    return nw4r::ut::RoundUp(room, 0x20);
}

static bool IsWhole(const u8* file, u32 size) { //a packed file, followed to its end: unpacking one that was only copied in part gives anything, and the game stops over it
    const u32 length = reinterpret_cast<const u32*>(file)[1];
    u32 from = 0x10, made = 0;
    while(made < length) {
        if(from >= size) return false;
        u32 flags = file[from];
        ++from;
        for(u32 i = 0; i < 8 && made < length; ++i, flags <<= 1) {
            if((flags & 0x80) != 0) {
                ++from;
                ++made;
                continue;
            }
            if(from + 2 > size) return false;
            const u32 distance = ((file[from] & 0xF) << 8 | file[from + 1]) + 1;
            u32 count = file[from] >> 4;
            from += 2;
            if(distance > made) return false;
            if(count != 0) count += 2;
            else {
                if(from >= size) return false;
                count = file[from] + 0x12;
                ++from;
            }
            made += count;
        }
    }
    return from <= size;
}

//The whole file in the scene's memory, at its end, unpacked; nullptr: it isn't there, isn't what it should be, doesn't fit or can't be read
static u8* ReadFile(s32 entry, bool isPacked, u32 room, EGG::Heap* heap, u32& size) {
    DVD::FileInfo info;
    if(entry < 0 || !DVD::FastOpen(entry, &info)) return nullptr;
    size = info.length;
    const u32 readSize = nw4r::ut::RoundUp(size, 0x20);
    u8* file = nullptr;
    if(size != 0) file = EGG::Heap::alloc<u8>(readSize, -0x20, heap);
    const bool isRead = file != nullptr && DVD::ReadPrio(&info, file, readSize, 0, 2) >= static_cast<s32>(size);
    DVD::Close(&info);
    u8* data = nullptr;
    if(isRead && !isPacked && size <= room) data = file;
    else if(isRead && isPacked && size > 0x10 && *reinterpret_cast<const u32*>(file) >> 8 == packedMagic && IsWhole(file, size)) {
        size = EGG::Decomp::getExpandSize(file);
        if(size <= room) data = EGG::Heap::alloc<u8>(nw4r::ut::RoundUp(size, 0x20), -0x20, heap);
        if(data != nullptr) EGG::Decomp::decodeSZS(file, data);
    }
    if(file != nullptr && file != data) EGG::Heap::free(file, heap);
    return data;
}

static u32 GetMagic(const void* data) { return *static_cast<const u32*>(data); }
static u32 GetHalf(const u8* data) { return *reinterpret_cast<const u16*>(data); }

//--- The fonts

static const u32 fontCount = 6; //Text::FontMgr's
static char fontPath[0x40]; //as the game asks for it: the Korean disc has Font_K.szs
static char fontNames[fontCount][0x30]; //in the archive: the Korean disc has others
static s32 fontEntry = -1; //whose are in use
static u32 fontRoom = 0;
static u16 textureCount[fontCount]; //the texture objects each font has room for
static void* texturesInUse = nullptr;
static volatile bool isLoadingFonts = false;
/*Dolphin knows a texture again by its address and some samples of its data: fonts with only a few letters changed could keep their old ones for a while. So each
change puts them 32 bytes further on, at one of four places*/
static const u32 placeCount = 4;
static u32 place = 0;

void NoteLookup(const char* path) {
    if(isLoadingFonts && fontPath[0] == '\0' && strstr(path, "/UI/Font") != nullptr && strlen(path) < sizeof(fontPath)) strcpy(fontPath, path);
}

static u32 GetArchiveRoom(u8* packed) { //ArchiveFile::Decompress: how much memory any archive gets
    const u32 size = EGG::Decomp::getExpandSize(packed);
    if(!isLoadingFonts || fontPath[0] == '\0') return size;
    isLoadingFonts = false;
    fontEntry = DVD::ConvertPathToEntryNum(fontPath);
    fontRoom = GetRoom(fontPath, fontEntry, true, size);
    return fontRoom + (placeCount - 1) * 0x20;
}
kmCall(0x80519530, GetArchiveRoom);

static ArchivesHolder* LoadFonts(ArchiveMgr& mgr, ArchiveSource type, EGG::Heap* heap, const char* name) { //RootScene::InitInstances
    isLoadingFonts = true;
    ArchivesHolder* fonts = mgr.LoadArchive(type, heap, name);
    isLoadingFonts = false;
    return fonts;
}
kmCall(0x80543988, LoadFonts);

static void* NewTextures(u32 size) { return texturesInUse != nullptr ? texturesInUse : GameNewArray(size); } //GameFont::Init
kmCall(0x805d123c, NewTextures);

static u32 GetSheetCount(const Text::GameFont& font) { return font.fontInfo->glyph->imageCount; }

static bool IsFont(const u8* font, u32 size) { //what ResFont::SetResource asks for (IsValidBinaryFile), and its blocks one after the other: a font without them stops the game
    if(size < 0x20 || GetMagic(font) != brfntMagic || GetHalf(font + 4) != 0xFEFF || (GetHalf(font + 6) != 0x104 && GetHalf(font + 6) != 0x102) || GetMagic(font + 8) < 0x20) return false;
    bool hasInfo = false, hasLetters = false;
    u32 at = GetHalf(font + 12);
    for(u32 i = GetHalf(font + 14); i > 0; --i) {
        if(at % 4 != 0 || at > size - 8) return false;
        const u32 kind = GetMagic(font + at), blockSize = GetMagic(font + at + 4);
        if(blockSize < 8 || blockSize > size) return false;
        if(kind == infoMagic) hasInfo = at + 0x14 <= size && GetMagic(font + at + 0x10) < size; //where the letters are
        else if(kind == lettersMagic) hasLetters = true;
        at += blockSize;
    }
    return hasInfo && hasLetters;
}

static void* FindFont(ARC::Handle& archive, u32 idx, u32 archiveSize) {
    const s32 entry = ARC::ConvertPathToEntrynum(&archive, fontNames[idx]);
    ARC::FileInfo info;
    if(entry < 0 || !ARC::FastOpen(&archive, entry, &info) || info.startOffset >= archiveSize || info.length > archiveSize - info.startOffset) return nullptr;
    void* font = ARC::GetStartAddrInMem(&info);
    return IsFont(static_cast<const u8*>(font), info.length) ? font : nullptr;
}

//Which file of the archive each of the game's fonts is, once: by where it lies
static bool FindFontNames() {
    if(fontNames[fontCount - 1][0] != '\0') return true;
    const ARC::Handle& archive = ArchiveMgr::sInstance->archivesHolders[ARCHIVE_HOLDER_FONT]->archives[0].archive->handle;
    const u32* nodes = reinterpret_cast<const u32*>(archive.nodes); //of each: a folder (8 bits) and where its name is, where the file is, its size
    for(u32 i = 0; i < fontCount; ++i) {
        const Text::GameFont& font = *Text::FontMgr::sInstance->fonts[i];
        u32 entry = 1;
        while(entry < archive.entryNum && ((nodes[entry * 3] >> 24) != 0 || reinterpret_cast<const u8*>(archive.header) + nodes[entry * 3 + 1] != font.resource)) ++entry;
        if(entry >= archive.entryNum) return false;
        strncpy(fontNames[i], archive.fstStringPtr + (nodes[entry * 3] & 0xFFFFFF), sizeof(fontNames[i]) - 1);
        textureCount[i] = GetSheetCount(font);
    }
    return true;
}

static bool NeedsFonts() {
    if(UI::RoomTable::GetPictureState() == UI::RoomTable::PICTURE_SAVING) return false; //the table's picture is still drawn with them, on a thread of its own: the next scene then
    return fontRoom != 0 && DVD::ConvertPathToEntryNum(fontPath) != fontEntry;
}

static bool SwitchFonts(s32 entry, EGG::Heap* heap) {
    if(!FindFontNames()) return false;
    u32 size;
    u8* data = ReadFile(entry, true, fontRoom, heap, size);
    if(data == nullptr) return false;
    ARC::Handle archive;
    bool isGood = GetMagic(data) == u8Magic && ARC::InitHandle(data, &archive);
    for(u32 i = 0; isGood && i < fontCount; ++i) isGood = FindFont(archive, i, size) != nullptr;
    if(isGood) {
        ArchiveFile& file = ArchiveMgr::sInstance->archivesHolders[ARCHIVE_HOLDER_FONT]->archives[0];
        place = (place + 1) % placeCount;
        u8* fonts = static_cast<u8*>(file.rawArchive) + place * 0x20;
        memcpy(fonts, data, size);
        OS::DCStoreRange(fonts, size); //the letters are drawn from the memory
        ARC::InitHandle(fonts, &file.archive->handle);
        for(u32 i = 0; i < fontCount; ++i) { //the font objects stay: whoever has one has the new letters
            Text::GameFont& font = *Text::FontMgr::sInstance->fonts[i];
            font.resource = nullptr; //as its constructor leaves it
            font.fontInfo = nullptr;
            font.lastCharCode = 0;
            font.lastGlyphIndex = 0xFFFF;
            ResFontSetResource(&font, FindFont(file.archive->handle, i, size));
            const u32 sheets = GetSheetCount(font);
            if(sheets > textureCount[i]) {
                font.fontTexObjs = static_cast<GX::TexObj*>(System::AllocPermanent(sheets * sizeof(GX::TexObj)));
                textureCount[i] = sheets;
            }
            texturesInUse = font.fontTexObjs;
            GameFontInit(&font);
            texturesInUse = nullptr;
        }
        fontEntry = entry;
    }
    EGG::Heap::free(data, heap);
    return isGood;
}

//--- The parts of the Miis. The game copies them out of their archive once and tells its Mii library where they are, which takes from there what a Mii needs when it is made

static const char miiPath[] = "/contents/RFLRes01.arc";
static s32 miiEntry = -1;
static u32 miiRoom = 0;
static bool areMiisOld = false; //the pictures that stay from scene to scene

static void* LoadMiiParts(const ArchiveMgr& mgr, u32 idx, const char* path, EGG::Heap* heap, u32* size, s32 alignment) { //MiiManager::Init, in place of ArchiveMgr::GetContentFileNewBuffer
    u32 partsSize = 0;
    const void* parts = mgr.contentArchives[idx].GetFile(path, &partsSize);
    if(parts == nullptr) return nullptr;
    miiEntry = DVD::ConvertPathToEntryNum(miiPath);
    const u32 room = GetRoom(miiPath, miiEntry, false, partsSize); //an archive is a bit larger than what is in it
    void* copy = EGG::Heap::alloc(room, alignment, heap);
    if(copy == nullptr) return nullptr;
    miiRoom = room;
    memcpy(copy, parts, partsSize);
    *size = partsSize;
    return copy;
}
kmCall(0x80526df0, LoadMiiParts);

static bool NeedsMiiParts() { return miiRoom != 0 && DVD::ConvertPathToEntryNum(miiPath) != miiEntry; }

static bool SwitchMiiParts(s32 entry, EGG::Heap* heap) {
    u8* loader = MiiPartsLoader();
    if(loader == nullptr) return false;
    u32 size;
    u8* data = ReadFile(entry, false, miiRoom + 0x1000, heap, size);
    if(data == nullptr) return false;
    ARC::Handle archive;
    ARC::FileInfo info;
    const s32 idx = GetMagic(data) == u8Magic && ARC::InitHandle(data, &archive) ? ARC::ConvertPathToEntrynum(&archive, RFL::GetArcFilePath()) : -1;
    bool isGood = idx >= 0 && ARC::FastOpen(&archive, idx, &info) && info.length <= miiRoom && info.startOffset < size && info.length <= size - info.startOffset;
    if(isGood) {
        static const u32 kindCount = 18;
        const u8* parts = static_cast<const u8*>(ARC::GetStartAddrInMem(&info));
        const u32* starts = reinterpret_cast<const u32*>(parts + 4); //after how many kinds there are, and a version
        isGood = *reinterpret_cast<const u16*>(parts) >= kindCount;
        for(u32 i = 0; isGood && i < kindCount; ++i) isGood = starts[i] < info.length;
        if(isGood) {
            memcpy(*reinterpret_cast<void**>(loader + 0x94), parts, info.length);
            *reinterpret_cast<u32*>(loader + 0x90) = info.length;
            MiiPartsReadHeader();
            miiEntry = entry;
            areMiisOld = true;
        }
    }
    EGG::Heap::free(data, heap);
    return isGood;
}

static void RedrawGroup(MiiGroup& group) {
    if(group.mii == nullptr) return;
    for(u32 i = 0; i < group.miiCount; ++i) {
        Mii* mii = group.mii[i];
        if(mii == nullptr) continue;
        group.mii[i] = nullptr; //or it would be deleted first
        group.AddMii(i, mii);
    }
}

void RedrawMiis() { //the players of this console, and everybody of a room: drawn once, for all the scenes after that
    if(!areMiisOld || GameScene::GetCurrent()->id == SCENE_ID_RACE) return; //a race hasn't the light that the menus draw them with: when the next menu begins
    areMiisOld = false;
    SectionParams* params = SectionMgr::sInstance->sectionParams;
    if(params == nullptr) return;
    RedrawGroup(params->playerMiis);
    RedrawGroup(params->localPlayerMiis);
}

/*--- The HOME menu. The game makes it once, and its library has no way to end it. But all it makes lies in one block of memory that it was given for that, and while the menu is closed only
its timers and its sound know of it from outside. So the timers are stopped, and it is made once more in the same block, from the new files*/

struct HomeFile {
    char path[0x24];
    u8* data;
    u32 room;
    s32 entry;
    bool isPacked;
};
enum { HOME_LAYOUT, HOME_SPEAKER, HOME_TEXTS, HOME_CONFIG, HOME_ICON, HOME_SOUND, HOME_COUNT }; //in the order of HomeMenuMgr's constructor
static HomeFile homeFiles[HOME_COUNT];
static u32 homeCount = 0;

static u32 GetHomeRoom(u32 size, bool isPacked) { return isPacked ? size : nw4r::ut::RoundUp(size, 0x20); } //what the game asks for: not a byte more may be written there

static void* LoadHomeFile(HomeMenuMgr* home, const char* path, EGG::Heap* heap, bool isPacked, u32* size) { //HomeMenuMgr's constructor
    const bool isKept = homeCount < HOME_COUNT && strlen(path) < sizeof(homeFiles[0].path); //without all of them it stays as it is
    const s32 entry = DVD::ConvertPathToEntryNum(path);
    /*A larger place is made before the game loads the file into one of its own, which is given back: then nothing is left of that but free memory behind the larger one. And it is given
    back empty. At its start the game counts on memory that nobody has used yet: the network's Controller never sets its currentSub, and with the menu's pictures in there Beta 172 crashed
    at the first menu*/
    const u32 inUse = GetSize(entry, isPacked);
    const u32 room = isKept && inUse != 0 ? GetRoom(path, entry, isPacked, inUse) : 0;
    u8* larger = nullptr;
    if(room > GetHomeRoom(inUse, isPacked)) larger = EGG::Heap::alloc<u8>(room, 0x20, heap);
    u32 ownSize = 0;
    u8* data = static_cast<u8*>(HomeMenuLoadFile(home, path, heap, isPacked, &ownSize));
    if(size != nullptr) *size = ownSize;
    if(larger != nullptr && (data == nullptr || ownSize > room)) {
        EGG::Heap::free(larger, heap);
        larger = nullptr;
    }
    if(data == nullptr || !isKept) return data;
    HomeFile& file = homeFiles[homeCount++];
    strcpy(file.path, path);
    file.isPacked = isPacked;
    file.entry = entry;
    file.room = GetHomeRoom(ownSize, isPacked);
    if(larger != nullptr) {
        memcpy(larger, data, ownSize);
        memset(larger + ownSize, 0, room - ownSize);
        memset(data, 0, file.room);
        EGG::Heap::free(data, heap);
        data = larger;
        file.room = room;
    }
    file.data = data;
    return data;
}
kmCall(0x8051d744, LoadHomeFile);
kmCall(0x8051d760, LoadHomeFile);
kmCall(0x8051d77c, LoadHomeFile);
kmCall(0x8051d798, LoadHomeFile);
kmCall(0x8051d7bc, LoadHomeFile);
kmCall(0x8051d828, LoadHomeFile);

static bool NeedsHome() {
    const HomeMenuMgr* home = HomeMenuMgr::sInstance;
    if(home == nullptr || homeCount != HOME_COUNT || home->isActive) return false;
    for(u32 i = 0; i < HOME_COUNT; ++i) if(DVD::ConvertPathToEntryNum(homeFiles[i].path) != homeFiles[i].entry) return true;
    return false;
}

static bool ReplaceHomeFile(u32 idx, s32 entry, EGG::Heap* heap, u32& size) { //false: it is no good, and the game's copy is as it was
    HomeFile& file = homeFiles[idx];
    u8* data = ReadFile(entry, file.isPacked, file.room, heap, size);
    if(data == nullptr) return false;
    const bool isGood = idx == HOME_LAYOUT || idx == HOME_SPEAKER || idx == HOME_SOUND ? GetMagic(data) == u8Magic : idx != HOME_ICON || GetMagic(data) == tplMagic;
    if(isGood) {
        memcpy(file.data, data, size);
        memset(file.data + size, 0, file.room - size); //the texts end with a zero
        OS::DCStoreRange(file.data, file.room);
        file.entry = entry;
    }
    EGG::Heap::free(data, heap);
    return isGood;
}

static bool RenewHomeFile(u32 idx, EGG::Heap* heap, u32& size) {
    for(u32 tries = 0; tries < 2; ++tries) { //once more when the player's was refused: the game's then
        const s32 entry = DVD::ConvertPathToEntryNum(homeFiles[idx].path);
        if(entry == homeFiles[idx].entry && idx != HOME_LAYOUT) return false; //the layout's textures were changed when the menu was made from it: always a fresh one
        if(ReplaceHomeFile(idx, entry, heap, size)) return true;
        MyStuff::Refuse(entry);
    }
    return false;
}

static void SwitchHome(EGG::Heap* heap) {
    u32 size;
    if(!RenewHomeFile(HOME_LAYOUT, heap, size)) return; //not even the game's own could be read: the menu stays as it is
    HomeMenuMgr& home = *HomeMenuMgr::sInstance;
    HomeStopSounds();
    if(homeSpeaker != nullptr) HomeDeleteSpeaker(homeSpeaker, 0); //made again with the menu
    const u32 timers = *reinterpret_cast<const char*>(0x80000003) == 'K' ? 0x468 : 0x418; //the Korean game has a newer version of the library
    for(u32 i = 0; i < 9; ++i) OSCancelAlarm(homeButton + timers + i * 0x30); //one that doesn't run is left as it is
    for(u32 i = 0; i < 4; ++i) OSCancelAlarm(homeRemoteTimers + i * 0x30);
    MEM::DestroyExpHeap(static_cast<MEM::HeapHandle>(home.dataInfo.mem));
    for(u32 i = HOME_LAYOUT + 1; i < HOME_COUNT; ++i) {
        if(!RenewHomeFile(i, heap, size)) continue;
        if(i == HOME_CONFIG) home.dataInfo.configBufSize = size;
        else if(i == HOME_ICON) TPLBind(homeFiles[i].data);
    }
    if(homeSound != nullptr) { //as HBM::CreateSound does it
        static const char* const names[] = { "wt\\HomeButtonSe.wt", "wt\\HomeButtonSe.pcm" };
        ARC::Handle& archive = *reinterpret_cast<ARC::Handle*>(homeSound + 0x1434c);
        ARC::InitHandle(homeFiles[HOME_SOUND].data, &archive);
        for(u32 i = 0; i < 2; ++i) {
            ARC::FileInfo info;
            if(ARC::Open(&archive, names[i], &info)) *reinterpret_cast<void**>(homeSound + 0x146b4 + i * 4) = ARC::GetStartAddrInMem(&info);
        }
    }
    HBM::Create(&home.dataInfo);
    HBM::SetAdjustFlag(SystemManager::sInstance->isWideScreen != 0);
}

//--- The sound bank

static const char soundPath[] = "/sound/revo_kart.brsar";
static bool isSoundOpen = false;

static bool NeedsSound() { return MyStuff::GetSoundArchiveEntry() >= 0 && DVD::ConvertPathToEntryNum(soundPath) != MyStuff::GetSoundArchiveEntry(); }

static bool IsSoundBank(s32 entry) { //what isn't one stops the game when it opens it
    DVD::FileInfo info;
    if(entry < 0 || !DVD::FastOpen(entry, &info)) return false;
    alignas(0x20) u32 start[16]; //its name, version and size, then where its parts begin and how large they are: the names, the lists, the sounds
    bool isGood = info.length > sizeof(start) && DVD::ReadPrio(&info, start, sizeof(start), 0, 2) == sizeof(start) && start[0] == rsarMagic;
    for(u32 i = 4; isGood && i < 8; i += 2) isGood = start[i] < info.length && start[i + 1] <= info.length - start[i] && start[i + 1] <= 0x200000; //the game's: 0.5 and 0.6 MB
    if(isGood) isGood = start[8] < info.length && start[9] <= info.length - start[8] + 0x10000; //the sounds: a file that was only copied in part (a tool may count its last bytes otherwise)
    DVD::Close(&info);
    return isGood;
}

static void OpenSound(void*) { //as Audio::Manager::OpenBRSAR, which doesn't say whether it worked
    EGG::ArcPlayer* player = Audio::Manager::sInstance;
    isSoundOpen = player->OpenArchive(soundPath, nullptr, 1, nullptr) != nullptr;
}

static void CloseSound() { //and gives back all that came out of it: EGG::ExpAudioMgr kept the heap's state right before it opened the bank, as its level 1
    Audio::Manager* manager = Audio::Manager::sInstance;
    static_cast<EGG::ArcPlayer*>(manager)->CloseArchive();
    static_cast<EGG::SoundHeapMgr*>(manager)->LoadState(1);
    *reinterpret_cast<void**>(&manager->sound3DManager.sound3DParamPool) = nullptr; //its free blocks lay in there: the next bank's are only added to the ones it has
    MyStuff::NoteSoundArchiveAgain();
}

static void SwitchSound() {
    Audio::Manager* manager = Audio::Manager::sInstance;
    EGG::ArcPlayer* player = manager;
    ArcPlayerStopAllSound(player);
    OS::SleepTicks(20 * (OS::GetTimerClock() / 1000)); //the sound thread's own round
    DisposeCallbackErase(DisposeCallbackMgrGet(), reinterpret_cast<u8*>(player->soundArchivePlayer->fileManager) + 4); //Audio::FileManager: AudioFilesInit tells of it again
    CloseSound();
    FastLoads::ForgetSounds();
    ArchiveMgrExecuteTask(ArchiveMgr::sInstance, &OpenSound, nullptr);
    if(!isSoundOpen) { //the player's is no good: the game's
        MyStuff::Refuse(MyStuff::GetSoundArchiveEntry());
        CloseSound();
        ArchiveMgrExecuteTask(ArchiveMgr::sInstance, &OpenSound, nullptr);
    }
    player->soundArchivePlayer->fileManager = static_cast<nw4r::snd::detail::SoundArchivePlayer_FileManager*>(
        AudioFilesInit(player->dvdSoundArchiveptr, &static_cast<EGG::SoundHeapMgr*>(manager)->heap));
    AudioLoadControlsGroup(manager); //the sounds that are always there
}

//--- When

bool NeedsSwitch() { return NeedsFonts() || NeedsMiiParts() || NeedsHome() || NeedsSound(); }

static void SwitchFiles(void*) { //the archive thread, where the game reads its archives: a disc that can't be read is told as always
    EGG::Heap* heap = GameScene::GetCurrent()->structsHeaps.heaps[1];
    if(NeedsFonts()) {
        const s32 entry = DVD::ConvertPathToEntryNum(fontPath);
        if(!SwitchFonts(entry, heap)) MyStuff::Refuse(entry);
    }
    if(NeedsMiiParts()) {
        const s32 entry = DVD::ConvertPathToEntryNum(miiPath);
        if(!SwitchMiiParts(entry, heap)) MyStuff::Refuse(entry);
    }
    if(NeedsHome()) SwitchHome(heap);
    if(NeedsSound()) {
        const s32 entry = DVD::ConvertPathToEntryNum(soundPath);
        if(!IsSoundBank(entry)) MyStuff::Refuse(entry);
    }
}

void Switch() {
    if(!NeedsSwitch()) return;
    ArchiveMgrExecuteTask(ArchiveMgr::sInstance, &SwitchFiles, nullptr);
    if(NeedsFonts() || NeedsMiiParts()) ArchiveMgrExecuteTask(ArchiveMgr::sInstance, &SwitchFiles, nullptr); //a file of the player's was refused: the game's then
    GXInvalidateTexAll();
    if(NeedsSound()) SwitchSound();
    OS::Report("Pulsar: My Stuff: fonts %d, Mii parts %d, HOME menu %d, sound bank %d\n", fontEntry, miiEntry, homeFiles[HOME_LAYOUT].entry, MyStuff::GetSoundArchiveEntry());
}

static u32 StartScene(Audio::GameHeap* heap, u32 type) {
    Switch();
    return GameHeapSetType(heap, type);
}
kmCall(0x805551a0, StartScene); //MenuScene::CreateAndInitInstances
kmCall(0x805542a4, StartScene); //RaceScene::CreateAndInitInstances, a battle. A race's: FastLoads' SetRaceSoundSize, the globe's: its CreateGlobe

}//namespace StartFiles
}//namespace Pulsar
