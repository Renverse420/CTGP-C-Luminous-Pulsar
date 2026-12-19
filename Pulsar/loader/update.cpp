// The update the game downloaded for itself, if there is a good one: Update/UpdateState.hpp has the whole picture. Whatever is wrong with it, the pack's own code
// starts as always
#pragma explicit_zero_data on
#include <kamekLoader.hpp>
#include <core/nw4r/ut/Misc.hpp>
#include <Update/UpdateState.hpp>

using namespace Pulsar::Update;

// IOS_Open without its first instruction, which is done here: some launchers hook it (as IO::OpenFix in PulsarEngine/IO/IO.hpp)
static asm int OpenFix(register const char* path, register u32 mode, register void* secondInstruction) {
    nofralloc
    mtctr r5
    stwu r1, -0x20(r1)
    bctr
}

// Riivolution numbers the modes from 0, the game's file system from 1: 0 here is reading, 2 reading and writing
static int OpenFile(const LoaderParams* params, u32 device, const char* name, u32 mode) {
    alignas(0x20) char path[64];
    params->sprintf(path, "%s" PUL_UPDATE_FOLDER "/%s", device == DEVICE_RIIVOLUTION ? "file" : "/shared2/Pulsar", name);
    return OpenFix(path, device == DEVICE_RIIVOLUTION ? mode : mode + 1, params->IOSOpen2nd);
}

// State and Try, the two files each region has of its own: "StateP.pul"
static int OpenRegionFile(const LoaderParams* params, u32 device, const char* kind, u32 mode) {
    char name[16];
    params->sprintf(name, "%s%c.pul", kind, *(const char*)0x80000003);
    return OpenFile(params, device, name, mode);
}

static u32 FindDevice(const LoaderParams* params) {
    int fd = OpenFix("file", 0, params->IOSOpen2nd);
    u32 device = DEVICE_RIIVOLUTION;
    if (fd < 0) {
        fd = OpenFix("/dev/dolphin", 0, params->IOSOpen2nd);
        device = DEVICE_DOLPHIN;
    }
    if (fd < 0) return DEVICE_NONE;
    params->IOSClose(fd);
    return device;
}

// Which beta the pack is: the number at the start of its Binaries/Version.txt
static u32 ReadPackVersion(const LoaderParams* params) {
    const int entrynum = params->DVDConvertPathToEntrynum("/Binaries/Version.txt");
    DVD::FileInfo fileInfo;
    alignas(0x20) char text[0x20];
    u32 number = 0;
    if (entrynum < 0 || !params->DVDFastOpen(entrynum, &fileInfo)) return 0;
    if (fileInfo.length != 0 && params->DVDReadPrio(&fileInfo, text, 0x20, 0, 2) > 0) {
        for (u32 i = 0; i < 5 && i < fileInfo.length && text[i] >= '0' && text[i] <= '9'; ++i) number = number * 10 + text[i] - '0';
    }
    params->DVDClose(&fileInfo);
    return number;
}

static bool IsHash(const LoaderParams* params, const void* data, u32 size, const u8* expected) {
    u8 context[0x60];
    u8 digest[20];
    params->NETSHA1Init(context);
    params->NETSHA1Update(context, data, size);
    params->NETSHA1GetDigest(context, digest);
    for (u32 i = 0; i < 20; ++i) {
        if (digest[i] != expected[i]) return false;
    }
    return true;
}

static bool IsFileThere(const LoaderParams* params, u32 device, const StoredFile& file) {
    const int fd = OpenFile(params, device, file.stored, 0);
    if (fd < 0) return false;
    const int size = params->IOSSeek(fd, 0, 2);
    params->IOSClose(fd);
    return size >= 0 && (u32)size >= file.size;  // longer: the rest of an older file of that name
}

// Counts this start, until the update has got to the main menu once. The code notes how far it got (Update/UpdateStorage)
static u32 CountStart(const LoaderParams* params, u32 device, const State& state) {
    alignas(0x20) Trial trial;
    const int fd = OpenRegionFile(params, device, "Try", 2);
    if (fd < 0) return STATUS_DAMAGED;
    u32 status = STATUS_DAMAGED;
    if (params->IOSRead(fd, &trial, sizeof(Trial)) == sizeof(Trial) && trial.magic == Trial::goodMagic && trial.state == *(const u32*)state.sha1) {
        status = STATUS_ACTIVE;
        if (trial.reached < REACHED_MAINMENU) {
            if (trial.starts >= (trial.reached == REACHED_NOTHING ? Trial::maxStarts : Trial::maxStartsSection))
                status = STATUS_NOSTART;
            else {
                ++trial.starts;
                params->IOSSeek(fd, 0, 0);
                params->IOSWrite(fd, &trial, sizeof(Trial));
            }
        }
    }
    params->IOSClose(fd);
    return status;
}

static u32 CheckState(const LoaderParams* params, const Handoff& handoff, const State& state, u32 size, bool* isReadable) {
    if (size < State::headerSize || state.magic != State::goodMagic || state.version != 1 || state.fileCount > State::maxFiles
        || size < State::headerSize + state.fileCount * sizeof(StoredFile)) return STATUS_DAMAGED;
    const u32 hashed = State::headerSize + state.fileCount * sizeof(StoredFile) - stateHashStart;
    if (!IsHash(params, (const u8*)&state + stateHashStart, hashed, state.sha1)) return STATUS_DAMAGED;
    *isReadable = true;
    if (state.region != *(const char*)0x80000003) return STATUS_NONE;
    if (state.base != handoff.base) return STATUS_OTHERPACK;
    for (u32 i = 0; i < state.fileCount; ++i) {
        if (!IsFileThere(params, handoff.device, state.files[i])) return STATUS_DAMAGED;
    }
    return STATUS_ACTIVE;
}

// The update's code, read into the second memory like the pack's, and its length; nullptr if there is none to use. The Handoff says what was decided either way
void* LoadUpdate(LoaderParams* params, EGG::ExpHeap* heap, u32* length) {
    Handoff& handoff = *(Handoff*)PUL_UPDATE_HANDOFF;
    handoff.magic = Handoff::goodMagic;
    handoff.status = STATUS_NONE;
    handoff.device = FindDevice(params);
    handoff.base = ReadPackVersion(params);
    handoff.state = nullptr;
    handoff.zero = 0;
    if (handoff.device == DEVICE_NONE || handoff.base == 0 || heap == nullptr) return nullptr;

    const int fd = OpenRegionFile(params, handoff.device, "State", 0);
    if (fd < 0) return nullptr;
    // It stays, for the code
    EGG::ExpHeap* systemHeap = params->rkSystem->EGGSystem;
    State* state = (State*)systemHeap->alloc(sizeof(State), 0x20);
    if (state == nullptr) {
        params->IOSClose(fd);
        return nullptr;
    }
    const int size = params->IOSRead(fd, state, sizeof(State));
    params->IOSClose(fd);
    bool isReadable = false;
    u32 status = CheckState(params, handoff, *state, size < 0 ? 0 : size, &isReadable);
    void* code = nullptr;
    if (status == STATUS_ACTIVE) status = CountStart(params, handoff.device, *state);
    if (status == STATUS_ACTIVE) {
        status = STATUS_DAMAGED;
        const u32 codeSize = state->code.size;
        const u32 roundedSize = nw4r::ut::RoundUp(codeSize, 0x20);
        const int codeFd = OpenFile(params, handoff.device, state->code.stored, 0);
        if (codeFd >= 0) {
            code = heap->alloc(roundedSize, -0x20);
            if (code != nullptr) {
                // the code's own SHA-1 stands where a file's path would
                if (params->IOSRead(codeFd, code, codeSize) == (int)codeSize && IsHash(params, code, codeSize, (const u8*)state->code.path))
                    status = STATUS_ACTIVE;
                else {
                    heap->free(code);
                    code = nullptr;
                }
            }
            params->IOSClose(codeFd);
        }
    }
    handoff.status = status;
    params->OSReport("\nupdate: %s, the pack is %d, status %d\n", isReadable ? state->name : "unreadable", handoff.base, status);
    if (isReadable && status != STATUS_NONE) handoff.state = state;
    else systemHeap->free(state);
    if (status == STATUS_ACTIVE) *length = state->code.size;
    return code;
}
