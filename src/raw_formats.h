#pragma once
#include <filesystem>
#include <string>
#include <cwchar>

// Extensions only route a file to LibRaw. No extension or maker name is proof
// of a RAW file or of a usable embedded JPEG.
namespace camera {
inline constexpr const wchar_t* rawExtensions[]{
    L".arw", L".sr2", L".srf",                          // Sony
    L".cr2", L".cr3", L".crw",                          // Canon
    L".nef", L".nrw",                                   // Nikon
    L".dng", L".raf", L".rw2", L".raw",                 // DNG, Fujifilm, Panasonic
    L".orf", L".ori", L".pef", L".ptx",                 // Olympus / OM System, Pentax
    L".rwl", L".dcs", L".dcr", L".kdc", L".k25",       // Leica, Kodak
    L".3fr", L".fff", L".iiq", L".mos", L".mef",       // Medium format
    L".srw", L".mrw", L".x3f", L".erf", L".mdc", L".gpr"
};

inline bool isRaw(const std::filesystem::path& path) {
    const auto ext=path.extension().wstring();
    for (auto known:rawExtensions)
        if (_wcsicmp(ext.c_str(),known)==0) return true;
    return false;
}

inline std::wstring rawPatterns() {
    std::wstring patterns;
    for (auto ext:rawExtensions) {
        if (!patterns.empty()) patterns+=L';';
        patterns+=L'*';
        patterns+=ext;
    }
    return patterns;
}
}
