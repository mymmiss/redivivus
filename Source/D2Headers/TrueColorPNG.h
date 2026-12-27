#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdio.h>
#include "Source/D2Win/DC6.h"
#include "Source/D2Win/DC6Block.h"

// True-color PNG sprite extension for redivivus.
// Stores BGRA8888 (native Win32 32-bit DIB order, PixelFormat32bppARGB on x86 LE)
// inside a synthetic DC6 / DC6Block so all existing UI/cache/draw APIs keep working.
//
// Asset lookup (under client working directory / data\):
//   - Single frame: <stem>.png
//   - Multi frame:  <stem>_0.png, <stem>_1.png, ...
constexpr int DC6_FORMAT_TRUECOLOR_PNG = 0x504E4731; // 'PNG1'
constexpr int DC6_TRUECOLOR_MAX_FRAMES = 512;

struct TrueColorFrameData {
    uint32_t nMagic;    // DC6_FORMAT_TRUECOLOR_PNG
    int32_t  nWidth;
    int32_t  nHeight;
    uint32_t aPixels[1]; // nWidth * nHeight BGRA8888 pixels (top-down row order)
};

inline bool IsTrueColorDC6(const DC6* pDC6) {
    return pDC6 && pDC6->nFormat == DC6_FORMAT_TRUECOLOR_PNG;
}

inline const TrueColorFrameData* GetTrueColorFrameData(const DC6Block* pBlock) {
    if (!pBlock || pBlock->dwControlSize < (int)sizeof(TrueColorFrameData)) {
        return nullptr;
    }
    const TrueColorFrameData* pData = reinterpret_cast<const TrueColorFrameData*>(pBlock->bControlData);
    if (pData->nMagic != (uint32_t)DC6_FORMAT_TRUECOLOR_PNG) {
        return nullptr;
    }
    if (pData->nWidth <= 0 || pData->nHeight <= 0) {
        return nullptr;
    }
    return pData;
}

inline bool IsTrueColorDC6Block(const DC6Block* pBlock) {
    return GetTrueColorFrameData(pBlock) != nullptr;
}

#ifdef D2_TRUECOLOR_PNG_IMPL
#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <vector>
#include <string>
#include <algorithm>
#include "Source/Fog/Fog.h"

#pragma comment(lib, "gdiplus.lib")

namespace D2TrueColorPNG {

inline bool EnsureGdiplusStarted() {
    static bool s_bInit = false;
    static bool s_bOk = false;
    static ULONG_PTR s_token = 0;
    if (!s_bInit) {
        s_bInit = true;
        Gdiplus::GdiplusStartupInput input;
        s_bOk = (Gdiplus::GdiplusStartup(&s_token, &input, nullptr) == Gdiplus::Ok);
    }
    return s_bOk;
}

inline std::wstring Utf8OrAnsiToWide(const std::string& s) {
    if (s.empty()) return L"";
    int nLen = MultiByteToWideChar(CP_ACP, 0, s.c_str(), (int)s.size(), static_cast<LPWSTR>(nullptr), 0);
    if (nLen <= 0) return L"";
    std::wstring w(nLen, L'\0');
    MultiByteToWideChar(CP_ACP, 0, s.c_str(), (int)s.size(), &w[0], nLen);
    return w;
}

inline bool FileExistsA(const std::string& path) {
    DWORD attr = GetFileAttributesA(path.c_str());
    return (attr != INVALID_FILE_ATTRIBUTES) && !(attr & FILE_ATTRIBUTE_DIRECTORY);
}

inline std::string NormalizeStem(const char* szFilename) {
    if (!szFilename) return "";
    std::string s(szFilename);
    for (char& c : s) {
        if (c == '/') c = '\\';
    }
    // Strip trailing .dc6 / .dcc / .png if caller passed an extension.
    auto endsWithCI = [&](const char* ext) {
        size_t el = strlen(ext);
        if (s.size() < el) return false;
        return _stricmp(s.c_str() + s.size() - el, ext) == 0;
    };
    if (endsWithCI(".dc6") || endsWithCI(".dcc") || endsWithCI(".png")) {
        s.resize(s.size() - 4);
    }
    return s;
}

inline bool ResolveExistingPNG(const std::string& candidate, std::string& outPath) {
    if (FileExistsA(candidate)) {
        outPath = candidate;
        return true;
    }
    std::string withData = std::string("data\\") + candidate;
    if (FileExistsA(withData)) {
        outPath = withData;
        return true;
    }
    std::string withGlobal = std::string("data\\global\\") + candidate;
    if (FileExistsA(withGlobal)) {
        outPath = withGlobal;
        return true;
    }
    return false;
}

struct DecodedFrame {
    int32_t w = 0;
    int32_t h = 0;
    std::vector<uint32_t> pixels; // BGRA8888
};

inline bool DecodePNGFile(const std::string& path, DecodedFrame& out) {
    if (!EnsureGdiplusStarted()) return false;
    std::wstring wpath = Utf8OrAnsiToWide(path);
    if (wpath.empty()) return false;
    Gdiplus::Bitmap bmp(wpath.c_str(), FALSE);
    if (bmp.GetLastStatus() != Gdiplus::Ok) return false;
    UINT w = bmp.GetWidth();
    UINT h = bmp.GetHeight();
    if (w == 0 || h == 0 || w > 4096 || h > 4096) return false;
    Gdiplus::Rect rect(0, 0, (INT)w, (INT)h);
    Gdiplus::BitmapData data;
    if (bmp.LockBits(&rect, Gdiplus::ImageLockModeRead, PixelFormat32bppARGB, &data) != Gdiplus::Ok) {
        return false;
    }
    out.w = (int32_t)w;
    out.h = (int32_t)h;
    out.pixels.resize((size_t)w * (size_t)h);
    const uint8_t* pSrc = static_cast<const uint8_t*>(data.Scan0);
    for (UINT y = 0; y < h; ++y) {
        memcpy(out.pixels.data() + (size_t)y * w, pSrc + (size_t)y * data.Stride, (size_t)w * 4);
    }
    bmp.UnlockBits(&data);
    return true;
}

inline DC6* LoadTrueColorPNGAsDC6(const char* szFilename) {
    std::string stem = NormalizeStem(szFilename);
    if (stem.empty()) return nullptr;

    std::vector<DecodedFrame> frames;
    std::string foundPath;

    // 1) Try single-frame <stem>.png
    if (ResolveExistingPNG(stem + ".png", foundPath)) {
        DecodedFrame f;
        if (!DecodePNGFile(foundPath, f)) {
            return nullptr;
        }
        frames.push_back(std::move(f));
    } else {
        // 2) Try multi-frame <stem>_0.png, <stem>_1.png, ...
        for (int i = 0; i < DC6_TRUECOLOR_MAX_FRAMES; ++i) {
            char suffix[32];
            sprintf(suffix, "_%d.png", i);
            if (!ResolveExistingPNG(stem + suffix, foundPath)) {
                break;
            }
            DecodedFrame f;
            if (!DecodePNGFile(foundPath, f)) {
                break;
            }
            frames.push_back(std::move(f));
        }
    }

    if (frames.empty()) {
        return nullptr;
    }

    // Compute total allocation size for synthetic DC6 + block pointers + blocks + pixel payloads.
    const size_t nFrames = frames.size();
    const size_t nHeaderSize = sizeof(DC6) + nFrames * sizeof(DC6Block*);
    size_t nTotalSize = nHeaderSize;
    for (const DecodedFrame& f : frames) {
        const size_t nPixelBytes = f.pixels.size() * sizeof(uint32_t);
        const size_t nControlBytes = sizeof(TrueColorFrameData) - sizeof(uint32_t) + nPixelBytes;
        const size_t nBlockBytes = (sizeof(DC6Block) + nControlBytes + 3u) & ~3u;
        nTotalSize += nBlockBytes;
    }

    uint8_t* pMem = static_cast<uint8_t*>(
        Fog::Memory::AllocClientMemory((uint32_t)nTotalSize, ".\\TrueColorPNG.h", __LINE__, 0));
    if (!pMem) {
        return nullptr;
    }
    memset(pMem, 0, nHeaderSize);

    DC6* pDC6 = reinterpret_cast<DC6*>(pMem);
    pDC6->nVersion = 6;
    pDC6->dwFlags = 0;
    pDC6->nFormat = DC6_FORMAT_TRUECOLOR_PNG;
    pDC6->nDirections = 1;
    pDC6->nFrames = (int)nFrames;

    uint8_t* pCursor = pMem + nHeaderSize;
    for (size_t i = 0; i < nFrames; ++i) {
        const DecodedFrame& f = frames[i];
        const size_t nPixelBytes = f.pixels.size() * sizeof(uint32_t);
        const size_t nControlBytes = sizeof(TrueColorFrameData) - sizeof(uint32_t) + nPixelBytes;
        const size_t nBlockBytes = (sizeof(DC6Block) + nControlBytes + 3u) & ~3u;

        DC6Block* pBlock = reinterpret_cast<DC6Block*>(pCursor);
        pBlock->nFlip = 0;
        pBlock->nWidth = f.w;
        pBlock->nHeight = f.h;
        pBlock->nOffsetX = 0;
        pBlock->nOffsetY = 0;
        pBlock->nAllocSize = (int)nBlockBytes;
        pBlock->nNextBlock = 0;
        pBlock->dwControlSize = (int)nControlBytes;

        TrueColorFrameData* pPayload = reinterpret_cast<TrueColorFrameData*>(pBlock->bControlData);
        pPayload->nMagic = (uint32_t)DC6_FORMAT_TRUECOLOR_PNG;
        pPayload->nWidth = f.w;
        pPayload->nHeight = f.h;
        memcpy(pPayload->aPixels, f.pixels.data(), nPixelBytes);

        pDC6->pBlocks[i] = pBlock;
        pCursor += nBlockBytes;
    }

    return pDC6;
}

} // namespace D2TrueColorPNG
#endif // D2_TRUECOLOR_PNG_IMPL
