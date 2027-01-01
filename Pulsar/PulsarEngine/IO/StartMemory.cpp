/*The start (2026-12-31): until the game's second code file (StaticR.rel) is there, the pack's code and everything the game sets up share one small piece of memory, the
system heap (1.5 MB). Beta 178's code left 23 KB of it, and a start that runs out just stops. What is taken out of it here doesn't change anything else*/
#include <kamek.hpp>
#include <core/egg/mem/ExpHeap.hpp>
#include <core/rvl/mem/MEMexpHeap.hpp>
#include <core/RK/RKSystem.hpp>

namespace Pulsar {

/*The loader (loader/kamekLoader.cpp) reads the code's file into the second memory, puts the code in its place and starts it (the constructors, so also this one). Then it
keeps a copy of the file's commands in the system heap, for StaticR.rel once that is linked: all of them, 130 KB, although only a tenth is for it. The loader itself
can't be changed: the packs that are out there would no longer take a download. But it looks up where the commands begin only after the constructors. So the ones it
still needs are put together at the file's end here, and the header says that they begin there*/
struct FileHeader { //KBHeader in the loader
    u32 magic1;
    u16 magic2;
    u16 version;
    u32 bssSize;
    u32 codeSize;
    u32 ctorStart;
    u32 ctorEnd;
    u32 length; //of the whole
    u32 padding;
};

static const u32 firstRelAddress = 0x804f0000; //StaticR.rel's addresses begin at 0x804fdfe0 (Korea) or 0x805102e0, main.dol's end far before

static u32 GetCommandSize(u32 command) { //with its value, 0: unknown
    switch(command) {
        case 1: case 4: case 5: case 6: case 10: case 32: case 33: case 34: case 64: case 65: return 4;
        case 35: case 36: case 37: case 38: return 8;
        default: return 0;
    }
}

static void KeepRelCommands(FileHeader& file) {
    u8* const begin = reinterpret_cast<u8*>(&file + 1) + file.codeSize;
    u8* const end = reinterpret_cast<u8*>(&file) + file.length;
    for(int pass = 0; pass < 2; ++pass) { //the first one only looks whether everything is as expected
        const u8* src = begin;
        u8* dest = begin;
        while(src < end) {
            const u32 head = *reinterpret_cast<const u32*>(src);
            const u32 valueSize = GetCommandSize(head >> 24);
            const bool isAbsolute = (head & 0xffffff) == 0xfffffe;
            const u32 size = 4 + (isAbsolute ? 4 : 0) + valueSize;
            if(valueSize == 0 || size > static_cast<u32>(end - src)) return;
            if(pass == 1 && isAbsolute && reinterpret_cast<const u32*>(src)[1] >= firstRelAddress) {
                memmove(dest, src, size);
                dest += size;
            }
            src += size;
        }
        if(pass == 1) {
            const u32 kept = dest - begin;
            memmove(end - kept, begin, kept);
            file.codeSize += (end - begin) - kept;
        }
    }
}

struct Shortener {
    Shortener() {
        const EGG::ExpHeap* heap = RKSystem::mInstance.EGGRootMEM2;
        if(heap == nullptr || heap->rvlHeap == nullptr) return;
        const MEM::iExpHeapHead* head = reinterpret_cast<const MEM::iExpHeapHead*>(reinterpret_cast<const u8*>(heap->rvlHeap) + sizeof(MEM::iHeapHead));
        for(MEM::iExpHeapMBlockHead* block = head->usedBlocks.tail; block != nullptr; block = block->prevBlock) { //the newest first
            FileHeader& file = *reinterpret_cast<FileHeader*>(block + 1);
            if(block->blockSize < sizeof(FileHeader) || file.magic1 != 'Kame' || file.magic2 != 'k\0' || file.version != 3) continue;
            if(file.length > block->blockSize || (file.length & 3) != 0 || (file.codeSize & 3) != 0 || file.codeSize > file.length - sizeof(FileHeader)) return;
            KeepRelCommands(file);
            return;
        }
    }
};
static Shortener shortener;

/*64 KB for good: the working memory of a library for FAT images in the console's own storage (VFInitEx), of which the game uses 2*/
kmWrite32(0x800091cc, 0x807f001c); //RKSystem::Initialize: lwz r3, EGGRootMEM2 in place of the system heap

}//namespace Pulsar
