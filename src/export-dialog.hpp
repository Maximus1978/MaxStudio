#pragma once
#include "mix.hpp"
namespace studio {
// Returns the path published by the worker, or an empty path if cancelled.
Path exportDialog(HWND owner,const Project&,ExportSettings&);
}
