#pragma once
#include <stdint.h>

// Direct true-color PNG image (no DC6 / DC6Block wrapper, no 256px cel slicing).
// Pixels are stored top-down in native Win32 32-bit BGRA8888 order (PixelFormat32bppARGB on x86 LE).
struct D2PngImage {
    int32_t   nWidth;
    int32_t   nHeight;
    uint32_t* pPixels;
};

#ifdef __cplusplus
extern "C" {
#endif

// Loads a PNG (or JPG/BMP) file directly via Windows GDI+.
// Searches exact path, then data\<path>, then data\global\<path>.
D2PngImage* __stdcall D2Gdi_LoadPNGDirect(const char* szPath);

// Frees a D2PngImage returned by D2Gdi_LoadPNGDirect.
void __stdcall D2Gdi_FreePNGDirect(D2PngImage* pPng);

// Alpha-blends a D2PngImage directly into the 32-bit true-color backbuffer
// using top-left screen coordinates and exact Z-order delta compositing.
// Pass nDstWidth <= 0 or nDstHeight <= 0 to draw at native pixel size.
int __stdcall D2Gdi_BlitPNGDirect(
    const D2PngImage* pPng,
    int nDstLeft,
    int nDstTop,
    int nDstWidth,
    int nDstHeight,
    const uint32_t* pCropRect);

#ifdef __cplusplus
}
#endif
