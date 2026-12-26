#include <core/rvl/OS/OS.hpp>
#include <core/rvl/OS/OSCache.hpp>
#include <core/rvl/dvd/dvd.hpp>
#include <core/egg/mem/Heap.hpp>
#include <core/nw4r/lyt/Pane.hpp>
#include <core/nw4r/lyt/Material.hpp>
#include <PulsarSystem.hpp>
#include <SlotExpansion/UI/CupIcons.hpp>

namespace Pulsar {
namespace UI {
namespace CupIcons {

struct Icon {
    u16 cup;
    u16 zero0;
    u32 offset; //of its picture (TPL) in the file, 0x20-aligned
    u32 size;
    u32 zero1;
};
struct File {
    static const u32 goodMagic = 0x4C555043; //'LUPC'
    u32 magic;
    u16 version; //1
    u16 count;
    u32 size;
    u32 zero;
    Icon icons[1];
};
static File* file = nullptr;
static u32 users = 0; //pages of the section: the race's cup select and the battle's can both be there

void Load() {
    if(users++ != 0) return;
    const s32 entry = DVD::ConvertPathToEntryNum("/Binaries/CupIcons.pul");
    DVD::FileInfo info;
    if(entry < 0 || !DVD::FastOpen(entry, &info)) return;
    const u32 size = info.length;
    const u32 blockSize = (size + 31) & ~31;
    EGG::Heap* heap = System::sInstance->heap->BecomeCurrentHeap(); //(gives the current heap: the section's)
    heap->BecomeCurrentHeap();
    File* read = nullptr;
    if(size > sizeof(File) && size < 0x200000) read = static_cast<File*>(EGG::Heap::alloc(blockSize, 0x20, heap));
    if(read != nullptr) {
        bool isRight = DVD::ReadPrio(&info, read, blockSize, 0, 2) >= static_cast<s32>(size) && read->magic == File::goodMagic && read->version == 1 && read->size == size
            && sizeof(File) + read->count * sizeof(Icon) <= size + sizeof(Icon);
        for(u32 i = 0; isRight && i < read->count; ++i) isRight = (read->icons[i].offset & 0x1F) == 0 && read->icons[i].offset < size && read->icons[i].size <= size - read->icons[i].offset;
        if(isRight) {
            OS::DCFlushRange(read, blockSize); //the graphics chip reads the pictures
            file = read;
        }
        else OS::Report("Pulsar: CupIcons.pul can't be used\n"); //(the block goes with the section)
    }
    DVD::Close(&info);
}

void Release() {
    if(users != 0 && --users == 0) file = nullptr; //its memory is the section's
}

bool Set(LayoutUIControl& control, u32 cup, const char* const* panes, u32 paneCount) {
    if(file == nullptr) return false;
    for(u32 i = 0; i < file->count; ++i) {
        const Icon& icon = file->icons[i];
        if(icon.cup != cup) continue;
        TPLPalettePtr picture = reinterpret_cast<TPLPalettePtr>(reinterpret_cast<u8*>(file) + icon.offset);
        for(u32 k = 0; k < paneCount; ++k) {
            nw4r::lyt::Pane* pane = control.layout.GetPaneByName(panes[k]);
            if(pane != nullptr) pane->GetMaterial()->GetTexMapAry()->ReplaceImage(picture);
        }
        return true;
    }
    return false;
}

}//namespace CupIcons
}//namespace UI
}//namespace Pulsar
