#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

// Fixed world & UI logical resolution (strictly 4:3, 1.2x vanilla 800x600).
// High-res UI artwork authoring baseline is 1440x1080 (exact 1.5x of 960x720).
constexpr int kWorldLogicalWidth  = 960;
constexpr int kWorldLogicalHeight = 720;
constexpr int kUILogicalWidth     = 960;
constexpr int kUILogicalHeight    = 720;
constexpr int kUIArtDesignWidth   = 1440;
constexpr int kUIArtDesignHeight  = 1080;

// Minimal D2GL-inspired display configuration (no bloated settings).
// Output resolution, world logical resolution (fixed 960x720), world scale,
// UI scale, and font scale are managed independently.
// Saved as display.ini in the client working directory.
struct D2DisplayConfig {
    int   windowWidth;    // Output width  (4:3 presets: 960, 1280, 1440, 1920, 2880)
    int   windowHeight;   // Output height (4:3 presets: 720,  960, 1080, 1440, 2160)
    int   borderless;     // 0 = windowed frame, 1 = borderless
    int   targetFPS;      // 0 = unlocked, or 60 / 120 / 144 / 165 / 240
    float brightness;     // 0.50 .. 2.00 (1.00 = default gamma)
    float contrast;       // 0.50 .. 1.50 (1.00 = default contrast)
    float saturation;     // 0.50 .. 1.50 (1.00 = default saturation)
    float sharpness;      // 0.00 .. 1.00 (AMD CAS sharpening strength)
    int   scaleMode;      // 0 = Sharp Bilinear + CAS, 1 = Bilinear, 2 = Nearest
    int   modernFont;     // 1 = TrueType ClearType font (always kept on)
    float worldScale;     // 1.00 = default world zoom (reserved independent world scale)
    float uiScale;        // 0.80 .. 1.30 (independent UI scale)
    float fontSizeScale;  // 0.80 .. 1.50 (independent font scale)
    char  fontName[64];   // e.g. "Microsoft YaHei UI"
};

namespace D2Display {

// Pure aspect-locked 4:3 viewport calculator.
// When the output window is 4:3 (e.g. 1280x960, 1440x1080, 1600x1200),
// outX = outY = 0 with zero black bars. For non-4:3 windows/displays,
// centers the 4:3 frame with pure black pillarbox/letterbox bars (no stretch, no crop).
inline void CalcAspectViewport4x3(
    int dstW, int dstH, int srcW, int srcH,
    int& outX, int& outY, int& outW, int& outH) {
    if (dstW <= 0 || dstH <= 0 || srcW <= 0 || srcH <= 0) {
        outX = outY = 0; outW = dstW; outH = dstH; return;
    }
    const double targetAspect = (double)srcW / (double)srcH;
    const double dstAspect    = (double)dstW / (double)dstH;
    if (dstAspect > targetAspect) {
        outH = dstH;
        outW = (int)((double)dstH * targetAspect + 0.5);
        outX = (dstW - outW) / 2;
        outY = 0;
    } else {
        outW = dstW;
        outH = (int)((double)dstW / targetAspect + 0.5);
        outX = 0;
        outY = (dstH - outH) / 2;
    }
}

inline D2DisplayConfig& Get() {
    static D2DisplayConfig s_cfg = {
        960, 720, 0, 144, 1.00f, 1.00f, 1.00f, 0.65f, 0, 1, 1.00f, 1.00f, 1.00f, "Microsoft YaHei UI"
    };
    return s_cfg;
}

inline void Save(const char* path = "display.ini") {
    const D2DisplayConfig& c = Get();
    FILE* f = fopen(path, "w");
    if (!f) return;
    fprintf(f, "[Display]\n");
    fprintf(f, "WindowWidth=%d\n", c.windowWidth);
    fprintf(f, "WindowHeight=%d\n", c.windowHeight);
    fprintf(f, "Borderless=%d\n", c.borderless ? 1 : 0);
    fprintf(f, "TargetFPS=%d\n", c.targetFPS);
    fprintf(f, "Brightness=%.2f\n", c.brightness);
    fprintf(f, "Contrast=%.2f\n", c.contrast);
    fprintf(f, "Saturation=%.2f\n", c.saturation);
    fprintf(f, "Sharpness=%.2f\n", c.sharpness);
    fprintf(f, "ScaleMode=%d\n", c.scaleMode);
    fprintf(f, "ModernFont=%d\n", c.modernFont ? 1 : 0);
    fprintf(f, "WorldScale=%.2f\n", c.worldScale);
    fprintf(f, "UIScale=%.2f\n", c.uiScale);
    fprintf(f, "FontSizeScale=%.2f\n", c.fontSizeScale);
    fprintf(f, "FontName=%s\n", c.fontName);
    fclose(f);
}

inline void Load(const char* path = "display.ini") {
    static bool s_loaded = false;
    if (s_loaded) return;
    s_loaded = true;
    FILE* f = fopen(path, "r");
    if (!f) {
        Save(path);
        return;
    }
    D2DisplayConfig& c = Get();
    char line[256];
    while (fgets(line, sizeof(line), f)) {
        char* nl = strpbrk(line, "\r\n");
        if (nl) *nl = '\0';
        char* eq = strchr(line, '=');
        if (!eq) continue;
        *eq = '\0';
        const char* k = line;
        const char* v = eq + 1;
        if (_stricmp(k, "WindowWidth") == 0) {
            int n = atoi(v);
            if (n >= 640 && n <= 7680) c.windowWidth = n;
        } else if (_stricmp(k, "WindowHeight") == 0) {
            int n = atoi(v);
            if (n >= 480 && n <= 4320) c.windowHeight = n;
        } else if (_stricmp(k, "Borderless") == 0) {
            c.borderless = atoi(v) ? 1 : 0;
        } else if (_stricmp(k, "TargetFPS") == 0) {
            int n = atoi(v);
            if (n >= 0 && n <= 1000) c.targetFPS = n;
        } else if (_stricmp(k, "Brightness") == 0) {
            float b = (float)atof(v);
            if (b >= 0.50f && b <= 2.00f) c.brightness = b;
        } else if (_stricmp(k, "Contrast") == 0) {
            float ct = (float)atof(v);
            if (ct >= 0.50f && ct <= 1.50f) c.contrast = ct;
        } else if (_stricmp(k, "Saturation") == 0) {
            float sa = (float)atof(v);
            if (sa >= 0.50f && sa <= 1.50f) c.saturation = sa;
        } else if (_stricmp(k, "Sharpness") == 0) {
            float sh = (float)atof(v);
            if (sh >= 0.00f && sh <= 1.00f) c.sharpness = sh;
        } else if (_stricmp(k, "ScaleMode") == 0) {
            int m = atoi(v);
            if (m >= 0 && m <= 2) c.scaleMode = m;
        } else if (_stricmp(k, "ModernFont") == 0) {
            c.modernFont = atoi(v) ? 1 : 0;
        } else if (_stricmp(k, "WorldScale") == 0) {
            float w = (float)atof(v);
            if (w >= 0.75f && w <= 2.00f) c.worldScale = w;
        } else if (_stricmp(k, "UIScale") == 0) {
            float u = (float)atof(v);
            if (u >= 0.80f && u <= 1.30f) c.uiScale = u;
        } else if (_stricmp(k, "FontSizeScale") == 0) {
            float s = (float)atof(v);
            if (s >= 0.80f && s <= 1.50f) c.fontSizeScale = s;
        } else if (_stricmp(k, "FontName") == 0 && *v) {
            strncpy(c.fontName, v, sizeof(c.fontName) - 1);
            c.fontName[sizeof(c.fontName) - 1] = '\0';
        }
    }
    fclose(f);
}

} // namespace D2Display

#ifdef __cplusplus
extern "C" {
#endif

// Modern TrueType text measurement & rendering (implemented in D2Gdi/Renderer/Windowed.cpp).
// Handles UTF-16 strings with Diablo II color codes (0x00FF 'c' <digit/symbol>).
int  __stdcall D2Gdi_MeasureModernText(const uint16_t* wszText, int nFontId);
void __stdcall D2Gdi_DrawModernText(const uint16_t* wszText, int nX, int nY, int nFontId, int nDefaultColor, int bCentered);

// Integrated modern Esc Game Menu bridge (implemented in D2Gdi/Renderer/Windowed.cpp).
// Actions returned by D2Gdi_PollEscMenuAction: 0=none, 1=resume, 2=key_config, 3=save_and_exit.
void __stdcall D2Gdi_SetEscMenuActive(int bActive);
int  __stdcall D2Gdi_PollEscMenuAction();
void __stdcall D2Gdi_DrawEscMenuNow();
void __stdcall D2Gdi_SyncEscAudio(int nMasterVol, int nMusicVol);
int  __stdcall D2Gdi_PollEscAudioChanged(int* pOutMasterVol, int* pOutMusicVol);
int  __stdcall D2Gdi_GetBufferSize(int* pOutW, int* pOutH);
int  __stdcall D2Gdi_MapClientToGame(void* hWnd, int inX, int inY, int* pOutX, int* pOutY);

#ifdef __cplusplus
}
#endif
