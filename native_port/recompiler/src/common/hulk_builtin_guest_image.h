#pragma once
#include "xex/xex.h"
#include <string>
namespace hulk::xexrecomp {
bool LoadBuiltinGuestImage(xex::Image& image,std::string& error) noexcept;
}
