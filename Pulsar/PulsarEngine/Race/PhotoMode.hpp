#ifndef _PUL_PHOTOMODE_
#define _PUL_PHOTOMODE_
#include <kamek.hpp>

namespace Pages { class RaceMenu; }
class LayoutUIControl;

namespace Pulsar {
namespace Race {

bool IsPhotoMode();
bool IsPauseMenuUp(); //an offline race's, also while it opens
//one more control for a pause menu that has photo mode: the line that says its button, at the bottom right. InitControlGroup comes first
bool HasPhotoHint(const Pages::RaceMenu& page);
LayoutUIControl* AddPhotoHint(Pages::RaceMenu& page, u32 index);

}//namespace Race
}//namespace Pulsar
#endif
