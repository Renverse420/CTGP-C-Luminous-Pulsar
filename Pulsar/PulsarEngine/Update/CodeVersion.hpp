#ifndef _PUL_CODEVERSION_
#define _PUL_CODEVERSION_
#include <types.hpp>

/*
Which beta this code is. .claude/hooks/make-beta-zip.ps1 finds the magic in the finished CodeR.pul (once for each region) and writes the number and the name behind it, when it
makes the beta's zip. A build that never went into a zip has the number 0: then the name comes from the update in use or the pack's Binaries/Version.txt (UpdateClient).

Version.txt alone said the wrong thing to a player whose CodeR.pul was newer than the file next to it (2026-12-16). It still says which beta the pack's files are, which
is what an update is made for (UpdateState.hpp).
*/
namespace Pulsar {
namespace Update {
struct CodeVersion {
    char magic[16]; //"LumBetaVersion: ", nowhere else in the code
    u32 number;
    char name[24];
};
extern const volatile CodeVersion codeVersion;
}//namespace Update
}//namespace Pulsar
#endif
