#pragma once
#ifdef _WIN32
#include <windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include <d3dcompiler.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "d3dcompiler.lib")

// Self-contained Direct3D 11 hardware presenter for redivivus.
// Uploads the 32-bit BGRA8888 software/PNG/font composite buffer to a GPU texture
// and renders a fullscreen triangle with:
//   - Sharp Bilinear (scaleMode=0): integer pre-scale + fractional bilinear (zero shimmer)
//   - Smooth Bilinear (scaleMode=1): clean linear filtering
//   - Crisp Nearest (scaleMode=2): integer/pixelated nearest neighbor
//   - AMD FidelityFX-style Contrast Adaptive Sharpening (CAS/RCAS, 5-tap)
//   - Hardware Gamma (Brightness) & Contrast
namespace D2D3D11 {

struct ShaderConstants {
    float srcSize[2];
    float invSrcSize[2];
    float dstSize[2];
    float brightness;
    float contrast;
    float sharpness;
    float saturation;
    int   scaleMode;
    float pad;
};

static const char* kHLSLSource = R"(
Texture2D    gTex     : register(t0);
SamplerState gLinear  : register(s0);
SamplerState gPoint   : register(s1);

cbuffer Params : register(b0) {
    float2 gSrcSize;
    float2 gInvSrcSize;
    float2 gDstSize;
    float  gBrightness;
    float  gContrast;
    float  gSharpness;
    float  gSaturation;
    int    gScaleMode;
    float  gPad;
};

struct VSOut {
    float4 pos : SV_POSITION;
    float2 uv  : TEXCOORD0;
};

VSOut VSMain(uint id : SV_VertexID) {
    VSOut o;
    // Clockwise fullscreen triangle (front-facing in D3D11 default rasterizer state)
    float2 p = float2(id & 2, (id << 1) & 2);
    o.uv  = float2(p.x, 1.0 - p.y);
    o.pos = float4(p * 2.0 - 1.0, 0.0, 1.0);
    return o;
}

float2 SharpBilinearUV(float2 uv) {
    // Compute optimal integer pre-scale factor (matches D2GL sharp-bilinear-simple)
    float2 scale = max(floor(gDstSize / gSrcSize), float2(1.0, 1.0));
    float2 texel = uv * gSrcSize;
    float2 texelFloor = floor(texel) + 0.5;
    float2 frac = texel - texelFloor;
    // Clamp transition region to 1/scale of a texel so edges stay crisp without shimmer
    float2 sharpFrac = clamp(frac * scale, -0.5, 0.5);
    return (texelFloor + sharpFrac) * gInvSrcSize;
}

float3 SampleFiltered(float2 uv) {
    if (gScaleMode == 2) {
        return gTex.Sample(gPoint, uv).rgb;
    }
    if (gScaleMode == 0) {
        return gTex.Sample(gLinear, SharpBilinearUV(uv)).rgb;
    }
    return gTex.Sample(gLinear, uv).rgb;
}

float3 ApplyCAS(float2 uv, float3 c) {
    if (gSharpness <= 0.001) return c;
    float2 dx = float2(gInvSrcSize.x, 0.0);
    float2 dy = float2(0.0, gInvSrcSize.y);
    float3 n = gTex.Sample(gLinear, uv - dy).rgb;
    float3 s = gTex.Sample(gLinear, uv + dy).rgb;
    float3 w = gTex.Sample(gLinear, uv - dx).rgb;
    float3 e = gTex.Sample(gLinear, uv + dx).rgb;

    // 5-tap AMD RCAS-inspired adaptive sharpening (suppresses halos on high-contrast edges)
    float3 mn = min(c, min(min(n, s), min(w, e)));
    float3 mx = max(c, max(max(n, s), max(w, e)));
    float3 amp = saturate(min(mn, 1.0 - mx) / max(mx, 1e-4));
    amp = sqrt(amp);

    float peak = -1.0 / lerp(8.0, 5.0, saturate(gSharpness));
    float3 wt = amp * peak * gSharpness;
    float3 rcp = 1.0 / (1.0 + 4.0 * wt);
    float3 outC = (c + (n + s + w + e) * wt) * rcp;
    return saturate(outC);
}

float4 PSMain(VSOut i) : SV_TARGET {
    float2 uv = i.uv;
    float3 col = SampleFiltered(uv);
    col = ApplyCAS(uv, col);

    // Hardware Gamma (Brightness) + Contrast + Saturation
    float invGamma = 1.0 / max(gBrightness, 0.1);
    col = pow(max(col, 0.0), invGamma);
    col = (col - 0.5) * gContrast + 0.5;
    float luma = dot(col, float3(0.2126, 0.7152, 0.0722));
    col = lerp(float3(luma, luma, luma), col, gSaturation);
    return float4(saturate(col), 1.0);
}
)";

struct Presenter {
    ID3D11Device*             pDevice       = nullptr;
    ID3D11DeviceContext*      pContext      = nullptr;
    IDXGISwapChain*           pSwapChain    = nullptr;
    ID3D11RenderTargetView*   pRTV          = nullptr;
    ID3D11VertexShader*       pVS           = nullptr;
    ID3D11PixelShader*        pPS           = nullptr;
    ID3D11SamplerState*       pLinearSamp   = nullptr;
    ID3D11SamplerState*       pPointSamp    = nullptr;
    ID3D11RasterizerState*    pRastState    = nullptr;
    ID3D11Buffer*             pConstBuf     = nullptr;
    ID3D11Texture2D*          pSrcTex       = nullptr;
    ID3D11ShaderResourceView* pSrcSRV       = nullptr;

    HWND hWnd    = nullptr;
    int  srcW    = 0;
    int  srcH    = 0;
    int  dstW    = 0;
    int  dstH    = 0;
    bool bFailed = false;

    void ReleaseSourceTex() {
        if (pSrcSRV) { pSrcSRV->Release(); pSrcSRV = nullptr; }
        if (pSrcTex) { pSrcTex->Release(); pSrcTex = nullptr; }
        srcW = srcH = 0;
    }

    void ReleaseRTV() {
        if (pRTV) { pRTV->Release(); pRTV = nullptr; }
    }

    void Shutdown() {
        ReleaseSourceTex();
        ReleaseRTV();
        if (pConstBuf)   { pConstBuf->Release();   pConstBuf = nullptr; }
        if (pLinearSamp) { pLinearSamp->Release(); pLinearSamp = nullptr; }
        if (pPointSamp)  { pPointSamp->Release();  pPointSamp = nullptr; }
        if (pRastState)  { pRastState->Release();  pRastState = nullptr; }
        if (pPS)         { pPS->Release();         pPS = nullptr; }
        if (pVS)         { pVS->Release();         pVS = nullptr; }
        if (pSwapChain)  { pSwapChain->Release();  pSwapChain = nullptr; }
        if (pContext)    { pContext->Release();    pContext = nullptr; }
        if (pDevice)     { pDevice->Release();     pDevice = nullptr; }
        hWnd = nullptr;
        dstW = dstH = 0;
        bFailed = false;
    }

    bool CreateRTV() {
        ReleaseRTV();
        ID3D11Texture2D* pBack = nullptr;
        if (FAILED(pSwapChain->GetBuffer(0, __uuidof(ID3D11Texture2D), (void**)&pBack)) || !pBack) {
            return false;
        }
        HRESULT hr = pDevice->CreateRenderTargetView(pBack, nullptr, &pRTV);
        pBack->Release();
        return SUCCEEDED(hr);
    }

    bool EnsureSourceTex(int w, int h) {
        if (pSrcTex && srcW == w && srcH == h) return true;
        ReleaseSourceTex();
        D3D11_TEXTURE2D_DESC td = {};
        td.Width = (UINT)w;
        td.Height = (UINT)h;
        td.MipLevels = 1;
        td.ArraySize = 1;
        td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        td.SampleDesc.Count = 1;
        td.Usage = D3D11_USAGE_DYNAMIC;
        td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        td.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        if (FAILED(pDevice->CreateTexture2D(&td, nullptr, &pSrcTex))) return false;
        if (FAILED(pDevice->CreateShaderResourceView(pSrcTex, nullptr, &pSrcSRV))) return false;
        srcW = w;
        srcH = h;
        return true;
    }

    bool Init(HWND targetWnd, int w, int h) {
        if (pDevice && hWnd == targetWnd) return true;
        if (bFailed) return false;
        Shutdown();

        if (!targetWnd || w <= 0 || h <= 0) return false;
        hWnd = targetWnd;
        dstW = w;
        dstH = h;

        DXGI_SWAP_CHAIN_DESC sd = {};
        sd.BufferCount = 2;
        sd.BufferDesc.Width = (UINT)w;
        sd.BufferDesc.Height = (UINT)h;
        sd.BufferDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        sd.OutputWindow = targetWnd;
        sd.SampleDesc.Count = 1;
        sd.Windowed = TRUE;
        sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

        D3D_FEATURE_LEVEL levels[] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0 };
        D3D_FEATURE_LEVEL gotLevel;
        HRESULT hr = D3D11CreateDeviceAndSwapChain(
            nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0,
            levels, 3, D3D11_SDK_VERSION,
            &sd, &pSwapChain, &pDevice, &gotLevel, &pContext);
        if (FAILED(hr)) {
            bFailed = true;
            Shutdown();
            bFailed = true;
            return false;
        }

        if (!CreateRTV()) { Shutdown(); bFailed = true; return false; }

        ID3DBlob* pVSBlob = nullptr;
        ID3DBlob* pPSBlob = nullptr;
        ID3DBlob* pErr    = nullptr;
        hr = D3DCompile(kHLSLSource, strlen(kHLSLSource), "d2_present.hlsl", nullptr, nullptr, "VSMain", "vs_4_0", 0, 0, &pVSBlob, &pErr);
        if (pErr) { pErr->Release(); pErr = nullptr; }
        if (FAILED(hr) || FAILED(pDevice->CreateVertexShader(pVSBlob->GetBufferPointer(), pVSBlob->GetBufferSize(), nullptr, &pVS))) {
            if (pVSBlob) pVSBlob->Release();
            Shutdown(); bFailed = true; return false;
        }
        pVSBlob->Release();

        hr = D3DCompile(kHLSLSource, strlen(kHLSLSource), "d2_present.hlsl", nullptr, nullptr, "PSMain", "ps_4_0", 0, 0, &pPSBlob, &pErr);
        if (pErr) { pErr->Release(); pErr = nullptr; }
        if (FAILED(hr) || FAILED(pDevice->CreatePixelShader(pPSBlob->GetBufferPointer(), pPSBlob->GetBufferSize(), nullptr, &pPS))) {
            if (pPSBlob) pPSBlob->Release();
            Shutdown(); bFailed = true; return false;
        }
        pPSBlob->Release();

        D3D11_SAMPLER_DESC samp = {};
        samp.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        samp.AddressU = samp.AddressV = samp.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        samp.MaxLOD = D3D11_FLOAT32_MAX;
        pDevice->CreateSamplerState(&samp, &pLinearSamp);
        samp.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
        pDevice->CreateSamplerState(&samp, &pPointSamp);

        D3D11_RASTERIZER_DESC rd = {};
        rd.FillMode = D3D11_FILL_SOLID;
        rd.CullMode = D3D11_CULL_NONE;
        rd.DepthClipEnable = TRUE;
        pDevice->CreateRasterizerState(&rd, &pRastState);

        D3D11_BUFFER_DESC cb = {};
        cb.ByteWidth = (sizeof(ShaderConstants) + 15u) & ~15u;
        cb.Usage = D3D11_USAGE_DYNAMIC;
        cb.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        cb.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        pDevice->CreateBuffer(&cb, nullptr, &pConstBuf);
        return true;
    }

    bool Present(HWND targetWnd, const uint32_t* pBGRA, int sW, int sH, int dW, int dH,
                 float brightness, float contrast, float saturation, float sharpness, int scaleMode) {
        if (!pBGRA || sW <= 0 || sH <= 0 || dW <= 0 || dH <= 0) return false;
        if (!Init(targetWnd, dW, dH)) return false;

        if (dstW != dW || dstH != dH) {
            ReleaseRTV();
            if (FAILED(pSwapChain->ResizeBuffers(0, (UINT)dW, (UINT)dH, DXGI_FORMAT_UNKNOWN, 0))) {
                return false;
            }
            dstW = dW;
            dstH = dH;
            if (!CreateRTV()) return false;
        }

        if (!EnsureSourceTex(sW, sH)) return false;

        D3D11_MAPPED_SUBRESOURCE mapped = {};
        if (FAILED(pContext->Map(pSrcTex, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) return false;
        const BYTE* pSrc = reinterpret_cast<const BYTE*>(pBGRA);
        BYTE* pDst = reinterpret_cast<BYTE*>(mapped.pData);
        const size_t rowBytes = (size_t)sW * 4u;
        for (int y = 0; y < sH; ++y) {
            memcpy(pDst + (size_t)y * mapped.RowPitch, pSrc + (size_t)y * rowBytes, rowBytes);
        }
        pContext->Unmap(pSrcTex, 0);

        // Strictly preserve 4:3 aspect ratio: fill output with pure black first,
        // then render into the centered aspect-locked viewport (zero bars when output is 4:3).
        const int dstAspectW = dW;
        const int dstAspectH = dH;
        int vpX = 0, vpY = 0, vpW = dW, vpH = dH;
        {
            const double targetAspect = (double)sW / (double)sH;
            const double dstAspect    = (double)dstAspectW / (double)dstAspectH;
            if (dstAspect > targetAspect) {
                vpH = dstAspectH;
                vpW = (int)((double)dstAspectH * targetAspect + 0.5);
                vpX = (dstAspectW - vpW) / 2;
                vpY = 0;
            } else {
                vpW = dstAspectW;
                vpH = (int)((double)dstAspectW / targetAspect + 0.5);
                vpX = 0;
                vpY = (dstAspectH - vpH) / 2;
            }
        }

        D3D11_MAPPED_SUBRESOURCE cm = {};
        if (SUCCEEDED(pContext->Map(pConstBuf, 0, D3D11_MAP_WRITE_DISCARD, 0, &cm))) {
            ShaderConstants* sc = reinterpret_cast<ShaderConstants*>(cm.pData);
            sc->srcSize[0]    = (float)sW;
            sc->srcSize[1]    = (float)sH;
            sc->invSrcSize[0] = 1.0f / (float)sW;
            sc->invSrcSize[1] = 1.0f / (float)sH;
            // Use the actual 4:3 viewport size for optimal Sharp Bilinear pre-scaling
            sc->dstSize[0]    = (float)vpW;
            sc->dstSize[1]    = (float)vpH;
            sc->brightness    = brightness;
            sc->contrast      = contrast;
            sc->sharpness     = sharpness;
            sc->saturation    = saturation;
            sc->scaleMode     = scaleMode;
            sc->pad           = 0.0f;
            pContext->Unmap(pConstBuf, 0);
        }

        const float clearBlack[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
        pContext->ClearRenderTargetView(pRTV, clearBlack);
        D3D11_VIEWPORT vp = { (float)vpX, (float)vpY, (float)vpW, (float)vpH, 0.0f, 1.0f };
        pContext->RSSetViewports(1, &vp);
        if (pRastState) pContext->RSSetState(pRastState);
        pContext->OMSetRenderTargets(1, &pRTV, nullptr);
        pContext->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        pContext->IASetInputLayout(nullptr);
        pContext->VSSetShader(pVS, nullptr, 0);
        pContext->PSSetShader(pPS, nullptr, 0);
        pContext->PSSetConstantBuffers(0, 1, &pConstBuf);
        pContext->PSSetShaderResources(0, 1, &pSrcSRV);
        ID3D11SamplerState* samps[2] = { pLinearSamp, pPointSamp };
        pContext->PSSetSamplers(0, 2, samps);
        pContext->Draw(3, 0);

        pSwapChain->Present(0, 0);
        return true;
    }
};

inline Presenter& GetPresenter() {
    static Presenter s_presenter;
    return s_presenter;
}

} // namespace D2D3D11
#endif // _WIN32
