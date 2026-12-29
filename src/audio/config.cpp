// MuseSound3DBox — config.cpp
// SPDX-License-Identifier: GPL-3.0-or-later
#include "config.h"

#include <windows.h>

#include <cstdio>
#include <cstdlib>

namespace glsb {

std::wstring dll_directory() {
    wchar_t path[MAX_PATH] = {};
    HMODULE mod = nullptr;
    // The DLL handle of this module: GetModuleHandleEx with the address of
    // a function in this file.
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCWSTR>(&dll_directory), &mod))
        return {};
    if (GetModuleFileNameW(mod, path, MAX_PATH) == 0) return {};
    std::wstring dir(path);
    const size_t slash = dir.find_last_of(L"\\/");
    return slash == std::wstring::npos ? std::wstring{} : dir.substr(0, slash);
}

namespace {
float ini_float(const wchar_t* file, const wchar_t* key, float def) {
    wchar_t buf[64] = {};
    if (GetPrivateProfileStringW(L"Box", key, L"", buf, 64, file) == 0) return def;
    const float v = static_cast<float>(wcstod(buf, nullptr));
    return v == v ? v : def;  // NaN guard
}
int ini_int(const wchar_t* file, const wchar_t* key, int def) {
    return static_cast<int>(GetPrivateProfileIntW(L"Box", key, def, file));
}
}  // namespace

bool load_config(const std::wstring& dll_dir, Config& out, std::string* error) {
    if (dll_dir.empty()) {
        if (error) *error = "dll directory unknown";
        return false;
    }
    std::wstring file = dll_dir + L"\\MuseSound3DBox.ini";
    // Distinguish "no ini file" (fine: defaults) from a present one.
    if (GetFileAttributesW(file.c_str()) == INVALID_FILE_ATTRIBUTES) return true;
    Config c;
    c.range_m = ini_float(file.c_str(), L"Range", c.range_m);
    c.exterior_cutoff_hz = ini_float(file.c_str(), L"ExteriorCutoffHz", c.exterior_cutoff_hz);
    c.closed_cutoff_hz = ini_float(file.c_str(), L"ClosedCutoffHz", c.closed_cutoff_hz);
    c.interior_volume = ini_float(file.c_str(), L"InteriorVolume", c.interior_volume);
    c.exterior_volume = ini_float(file.c_str(), L"ExteriorVolume", c.exterior_volume);
    c.radio_volume = ini_float(file.c_str(), L"RadioVolume", c.radio_volume);
    c.target_rms = ini_float(file.c_str(), L"TargetRms", c.target_rms);
    c.mixer_low = ini_float(file.c_str(), L"MixerLevel", c.mixer_low);
    c.log_level = ini_int(file.c_str(), L"Log", c.log_level);
    c.ring_ms = ini_int(file.c_str(), L"RingMs", c.ring_ms);
    c.preroll_ms = ini_int(file.c_str(), L"PrerollMs", c.preroll_ms);
    // Sanity clamps: never let a typo in the .ini blow the speakers out.
    if (c.range_m < 5.f) c.range_m = 5.f;
    if (c.range_m > 100.f) c.range_m = 100.f;
    if (c.exterior_cutoff_hz < 200.f) c.exterior_cutoff_hz = 200.f;
    if (c.exterior_cutoff_hz > 20000.f) c.exterior_cutoff_hz = 20000.f;
    if (c.closed_cutoff_hz < 100.f) c.closed_cutoff_hz = 100.f;
    if (c.closed_cutoff_hz > c.exterior_cutoff_hz) c.closed_cutoff_hz = c.exterior_cutoff_hz;
    if (c.interior_volume < 0.f) c.interior_volume = 0.f;
    if (c.interior_volume > 2.f) c.interior_volume = 2.f;
    if (c.exterior_volume < 0.f) c.exterior_volume = 0.f;
    if (c.exterior_volume > 2.f) c.exterior_volume = 2.f;
    if (c.radio_volume < 0.f) c.radio_volume = 0.f;
    if (c.radio_volume > 2.f) c.radio_volume = 2.f;
    if (c.mixer_low < 0.00005f) c.mixer_low = 0.00005f;  // below this the tap goes silent
    if (c.mixer_low > 0.01f) c.mixer_low = 0.01f;        // above this Spotify is audible on desktop
    if (c.ring_ms < 60) c.ring_ms = 60;
    if (c.ring_ms > 2000) c.ring_ms = 2000;
    if (c.preroll_ms < 0) c.preroll_ms = 0;
    if (c.preroll_ms > c.ring_ms) c.preroll_ms = c.ring_ms;
    out = c;
    return true;
}

}  // namespace glsb
