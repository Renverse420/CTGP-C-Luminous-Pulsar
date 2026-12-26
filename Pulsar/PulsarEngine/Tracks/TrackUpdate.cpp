#include <kamek.hpp>
#include <Network/RoomKey.hpp>
#include <Update/UpdateStorage.hpp>
#include <Tracks/TrackUpdate.hpp>

namespace Pulsar {
namespace Tracks {

static bool EndsWith(const char* text, u32 length, const char* end) {
    const u32 endLength = strlen(end);
    return length > endLength && strcmp(text + length - endLength, end) == 0;
}

bool IsTrackPath(const char* path, u32 size) {
    static const char* const files[] = { "/Binaries/Config.pul", "/Binaries/Arenas.pul", "/Binaries/CupIcons.pul", revisionFile };
    static const struct {
        const char* folder;
        const char* end;
    } folders[] = { { "/Race/Course/", ".szs" }, { "/Experts/", ".rkg" }, { "/sound/strm/", ".brstm" } };
    u32 length = 0;
    while(length < size && path[length] != '\0') {
        if(path[length] < ' ' || path[length] > '~' || path[length] == '\\') return false;
        ++length;
    }
    if(length == size) return false; //no end
    for(u32 i = 0; i < sizeof(files) / sizeof(files[0]); ++i) if(strcmp(path, files[i]) == 0) return true;
    for(u32 i = 0; i < sizeof(folders) / sizeof(folders[0]); ++i) {
        const u32 folderLength = strlen(folders[i].folder);
        if(strncmp(path, folders[i].folder, folderLength) != 0) continue;
        for(const char* rest = path + folderLength; *rest != '\0'; ++rest) if(*rest == '/') return false; //right in the folder
        return EndsWith(path + folderLength, length - folderLength, folders[i].end);
    }
    return false;
}

u32 GetRoomKey() { return Network::HARD_CODED_ROOM_KEY ^ Update::Storage::GetTrackFingerprint(); }

}//namespace Tracks
}//namespace Pulsar
