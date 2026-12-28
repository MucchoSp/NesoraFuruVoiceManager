#pragma once
#include "Packages.h"

namespace packages::selfupdate {
void Start(const Path& root, const std::string& id, const std::string& zipHash,
           const std::string& planHash, const std::string& managerHash);
}
