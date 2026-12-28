#include <MarioKartWii/Archive/ArchiveMgr.hpp>
#include <UI/CtrlRaceBase/CustomCtrlRaceBase.hpp>

namespace Pulsar {
namespace UI {
CustomCtrlBuilder* CustomCtrlBuilder::sHooks = nullptr;
void CustomCtrlBuilder::BuildCustomRaceCtrls(Pages::RaceHUD& racePage, u32 baseControlCount)
{
    u32 count = 0;
    for(CustomCtrlBuilder* p = sHooks; p; p = p->next) {
        p->ctrlCount = p->countCtrls();
        count += p->ctrlCount;
    }
    racePage.InitControlGroup(baseControlCount + count);
    u32 index = baseControlCount;
    for(CustomCtrlBuilder* p = sHooks; p; p = p->next) {
        if(p->ctrlCount != 0) {
            u32 initialIdx = index;
            index += p->ctrlCount;
            p->createCtrls(racePage, initialIdx, p->ctrlCount);
        }
    }
}
kmCall(0x808562d0, CustomCtrlBuilder::BuildCustomRaceCtrls);

bool HasRaceControl(const char* name) {
    char path[0x40];
    snprintf(path, sizeof(path), "%s/ctrl/%s.brctr", UI::raceFolder, name);
    return ArchiveMgr::sInstance->GetFile(ARCHIVE_HOLDER_UI, path) != nullptr;
}
}//namespace UI
}//namespace Pulsar