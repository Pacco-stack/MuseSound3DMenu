// MuseSound3DBox — config.h / config.cpp
// Reads MuseSound3DBox.ini next to the DLL (GetPrivateProfile*).
// Missing file / keys: defaults from Config in common.h.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string>

#include "common.h"

namespace glsb {

// Loads the .ini next to the DLL. Returns false only if the DLL directory
// itself could not be determined; missing keys keep their defaults.
bool load_config(const std::wstring& dll_dir, Config& out, std::string* error);
std::wstring dll_directory();  // directory of this module, no trailing '\'

}  // namespace glsb
