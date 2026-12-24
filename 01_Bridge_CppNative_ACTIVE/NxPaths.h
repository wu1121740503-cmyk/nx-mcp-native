#pragma once
#include <windows.h>
#include <string>

// Resolve files against the NX process that loaded this DLL.
inline std::string NxInstallFile(const char *relativePath)
{
    char path[MAX_PATH] = {};
    const DWORD length = GetModuleFileNameA(nullptr, path, MAX_PATH);
    if (!length || length >= MAX_PATH) return {};
    std::string root(path, length);
    for (int i = 0; i < 2; ++i) {
        const auto slash = root.find_last_of("\\/");
        if (slash == std::string::npos) return {};
        root.resize(slash);
    }
    return root + "\\" + relativePath;
}

