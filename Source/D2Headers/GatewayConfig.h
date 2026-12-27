#pragma once
#ifdef _WIN32
#include <windows.h>
#endif
#include <cstdint>
#include <cstring>

// Cloud-ready Battle.net gateway config loader.
// Reads <exe_dir>\gateway.ini so clients never rely on global Windows registry keys
// (HKCU\Software\Blizzard Entertainment\Diablo II\BNETIP).
// Switch from local dev to a cloud server by changing Host= (and Port=) in gateway.ini.
namespace GatewayConfig {

struct Config {
    bool enabled = false;
    char host[128] = "127.0.0.1";
    int port = 6112;
    char name[64] = "TuMo-Local";
};

inline const Config& current() {
    static Config cfg = []() {
        Config c{};
#ifdef _WIN32
        char iniPath[MAX_PATH] = {};
        DWORD n = GetModuleFileNameA(nullptr, iniPath, MAX_PATH);
        if (n > 0 && n < MAX_PATH) {
            char* slash = nullptr;
            for (char* p = iniPath; *p; ++p) {
                if (*p == '\\' || *p == '/') slash = p;
            }
            if (slash) lstrcpyA(slash + 1, "gateway.ini");
            if (GetFileAttributesA(iniPath) != INVALID_FILE_ATTRIBUTES) {
                c.enabled = GetPrivateProfileIntA("Gateway", "Enabled", 1, iniPath) != 0;
                GetPrivateProfileStringA("Gateway", "Host", "127.0.0.1", c.host, sizeof(c.host), iniPath);
                c.port = GetPrivateProfileIntA("Gateway", "Port", 6112, iniPath);
                if (c.port < 1 || c.port > 65535) c.port = 6112;
                GetPrivateProfileStringA("Gateway", "Name", "TuMo-Local", c.name, sizeof(c.name), iniPath);
            }
        }
#endif
        return c;
    }();
    return cfg;
}

} // namespace GatewayConfig
