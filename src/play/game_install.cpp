#include "play/game_install.h"

#ifdef _WIN32
#include <windows.h>
#endif

#include <algorithm>

namespace play {

#ifdef _WIN32
namespace {

std::string narrow(const std::wstring& w) {
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), int(w.size()), nullptr, 0, nullptr, nullptr);
    std::string out(size_t(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), int(w.size()), out.data(), n, nullptr, nullptr);
    return out;
}

std::string readString(HKEY root, const wchar_t* key, const wchar_t* value) {
    DWORD size = 0;
    if (RegGetValueW(root, key, value, RRF_RT_REG_SZ, nullptr, nullptr, &size) != ERROR_SUCCESS || size == 0) return {};
    std::wstring text(size / sizeof(wchar_t), L'\0');
    if (RegGetValueW(root, key, value, RRF_RT_REG_SZ, nullptr, text.data(), &size) != ERROR_SUCCESS) return {};
    text.resize(wcsnlen(text.c_str(), text.size()));
    return narrow(text);
}

int readNumber(HKEY root, const wchar_t* key, const wchar_t* value) {
    DWORD number = 0, size = sizeof number;
    if (RegGetValueW(root, key, value, RRF_RT_REG_DWORD, nullptr, &number, &size) != ERROR_SUCCESS) return -1;
    return int(number);
}

// The installer's uninstall entry whose DisplayName names Juiced.
std::string uninstallLocation() {
    const wchar_t* const roots[] = {L"SOFTWARE\\WOW6432Node\\Microsoft\\Windows\\CurrentVersion\\Uninstall",
                                    L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall"};
    for (const wchar_t* root : roots) {
        HKEY list = nullptr;
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, root, 0, KEY_READ, &list) != ERROR_SUCCESS) continue;
        std::string found;
        wchar_t name[256];
        for (DWORD i = 0; found.empty(); ++i) {
            DWORD length = 256;
            if (RegEnumKeyExW(list, i, name, &length, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) break;
            const std::wstring key = std::wstring(root) + L"\\" + name;
            if (readString(HKEY_LOCAL_MACHINE, key.c_str(), L"DisplayName").find("Juiced") == std::string::npos)
                continue;
            found = readString(HKEY_LOCAL_MACHINE, key.c_str(), L"InstallLocation");
        }
        RegCloseKey(list);
        if (!found.empty()) return found;
    }
    return {};
}

} // namespace
#endif

GameRegistry readGameRegistry() {
    GameRegistry r;
#ifdef _WIN32
    const wchar_t* key = L"Software\\THQ\\Juiced";
    r.appPath = readString(HKEY_CURRENT_USER, key, L"apppath");
    r.installLocation = uninstallLocation();
    r.language = readNumber(HKEY_CURRENT_USER, key, L"language");
    r.width = std::max(readNumber(HKEY_CURRENT_USER, key, L"RezWidth"), 0);
    r.height = std::max(readNumber(HKEY_CURRENT_USER, key, L"RezHeight"), 0);
    r.windowed = readNumber(HKEY_CURRENT_USER, key, L"Windowed");
    r.widescreen = readNumber(HKEY_CURRENT_USER, key, L"widescreen");
#endif
    return r;
}

} // namespace play
