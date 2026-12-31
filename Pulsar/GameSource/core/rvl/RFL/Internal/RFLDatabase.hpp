#ifndef _RFL_DATABASE_
#define _RFL_DATABASE_
#include <types.hpp>
#include <core/rvl/RFL/RFLTypes.hpp>

/*
The library's own copy of the console's list of Miis (/shared2/menu/FaceLib/RFL_DB.dat), and its functions to save it. Names and structures: https://github.com/doldecomp/ogws (RVLFaceLib)
*/
namespace RFL {

static const u32 officialCount = 100; //places in the list
static const u32 nameLength = 10;

#pragma pack(push, 1)
struct RawData { //StoreData without its checksum
    u8 data[0x4a];
};
size_assert(RawData, 0x4a);

struct Database { //what the library keeps in memory and saves; in the file, the parade's Miis come after it
    u32 magic; //RNOD
    RawData miis[officialCount]; //0x4; a free place has no CreateID
    u32 isolation; //0x1cec
    u8 specialInvite[13]; //0x1cf0
    u8 nwc24Month; //0x1cfd
    u8 nwc24Day; //0x1cfe
    u8 padding; //0x1cff
    u8 hidden[0x1f1de - 0x1d00]; //0x1d00 the parade's index
    u16 crc; //0x1f1de of everything here, itself as 0
};
size_assert(Database, 0x1f1e0);
#pragma pack(pop)

struct FileInfo { //NANDFileInfo of a file opened with NANDPrivateSafeOpenAsync for writing: a copy in /tmp is written, which takes the file's place when it is closed
    s32 fd; //what is read and written: the copy
    s32 originalFd; //0x4
    char path[64]; //0x8
    char copyPath[64]; //0x48
    u8 accessType; //0x88
    u8 stage;
    u8 mark;
    u8 padding;
}; //0x8c
size_assert(FileInfo, 0x8c);

enum FileType {
    FILETYPE_DATABASE,
    FILETYPE_RESOURCE
};

typedef void (*Callback)(); //called from an interrupt; nullptr: ask RFLGetAsyncStatus

}//namespace RFL

extern "C" {
RFL::ErrCode RFLGetAsyncStatus(); //800bc480: RFLErrcode_Busy until it is done
RFL::Database** RFLiGetDBManager(); //800bc3e0: the first thing in it is where the list is
u8* RFLiGetManager(); //800bc470: 0x1b3c what is wrong with the list (bit 0: there is none, bit 1: it is damaged), 0x1b40 the last ErrCode, 0x1b98 the list's FileInfo, 0x1d28 whether it is open
BOOL RFLiNotFoundError(); //800bc6a0: there is no list
BOOL RFLiNeedRepairError(); //800bc6c0: its checksum is wrong, or it couldn't be read
RFL::ErrCode RFLiOpenAsync(RFL::FileType type, u8 mode, RFL::Callback callback); //800be150, mode 2 to write
RFL::ErrCode RFLiSaveDatabaseAsync(RFL::Callback callback); //800c6990: the open file; makes the checksum first, a bit every 19 ms
RFL::ErrCode RFLiCloseAsync(RFL::FileType type, RFL::Callback callback); //800bf8e0
s32 NETGetWirelessMacAddress(u8* address); //801d17f4
}
#endif
