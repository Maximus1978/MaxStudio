#pragma once
#include "project.hpp"

namespace studio {
bool saveProjectDialog(HWND owner,Project& project,const Path& lastParent,const Path& localParent,bool first);
}
