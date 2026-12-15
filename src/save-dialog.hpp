#pragma once
#include "project.hpp"

namespace studio {
bool saveProjectDialog(HWND owner,Project& project,const Path& parent,bool first);
}
