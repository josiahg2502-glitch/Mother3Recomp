#include "m3_hdr.h"

#include <atomic>

#ifdef M3_HDR_SHADERS
#include <SDL.h>
#include <SDL_syswm.h>
#include <windows.h>
#include <d3d11_1.h>
#include <dcomp.h>
#include <dxgi1_6.h>
#include <wrl/client.h>

#include <algorithm>
#include <cstdio>
#include <cwchar>
#include <vector>

#include M3_HDR_SHADERS
#endif

namespace m3hdr {
namespace {
std::atomic_bool wanted{false};

#ifdef M3_HDR_SHADERS
using Microsoft::WRL::ComPtr;

// Our own surface, which Windows lays over the window. SDL's has 8 bits a color.
struct Output {
    ComPtr<ID3D11Device1> device;
    ComPtr<ID3D11DeviceContext1> context;
    ComPtr<ID3DDeviceContextState> state;  // SDL remembers its own, so ours stays apart
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11PixelShader> ps;
    ComPtr<ID3D11Buffer> screen;
    ComPtr<ID3D11Texture2D> copy;
    ComPtr<ID3D11ShaderResourceView> view;
    ComPtr<IDXGISwapChain3> chain;
    ComPtr<IDCompositionDevice> composer;
    ComPtr<IDCompositionTarget> target;
    ComPtr<IDCompositionVisual> visual;
    HWND window = nullptr;
    UINT w = 0, h = 0;
    bool shown = false;

    bool start(ID3D11Device* from, HWND at) {
        if (FAILED(from->QueryInterface(IID_PPV_ARGS(&device)))) return false;
        device->GetImmediateContext1(&context);
        window = at;
        D3D_FEATURE_LEVEL level = device->GetFeatureLevel(), got;
        const UINT flags = device->GetCreationFlags() & D3D11_CREATE_DEVICE_SINGLETHREADED ? D3D11_1_CREATE_DEVICE_CONTEXT_STATE_SINGLETHREADED : 0;
        const D3D11_BUFFER_DESC values{16, D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0};
        ComPtr<IDXGIDevice> dxgi;
        return level >= D3D_FEATURE_LEVEL_11_0 &&
               SUCCEEDED(device->CreateDeviceContextState(flags, &level, 1, D3D11_SDK_VERSION, __uuidof(ID3D11Device1), &got, &state)) &&
               SUCCEEDED(device->CreateVertexShader(hdr_vs, sizeof hdr_vs, nullptr, &vs)) &&
               SUCCEEDED(device->CreatePixelShader(hdr_ps, sizeof hdr_ps, nullptr, &ps)) &&
               SUCCEEDED(device->CreateBuffer(&values, nullptr, &screen)) &&
               SUCCEEDED(device.As(&dxgi)) &&
               SUCCEEDED(DCompositionCreateDevice(dxgi.Get(), IID_PPV_ARGS(&composer))) &&
               SUCCEEDED(composer->CreateTargetForHwnd(window, TRUE, &target)) &&
               SUCCEEDED(composer->CreateVisual(&visual)) && SUCCEEDED(target->SetRoot(visual.Get()));
    }

    bool size(const D3D11_TEXTURE2D_DESC& of) {
        if (chain && of.Width == w && of.Height == h) return true;
        view.Reset();
        copy.Reset();
        D3D11_TEXTURE2D_DESC like = of;
        like.Usage = D3D11_USAGE_DEFAULT;
        like.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        like.CPUAccessFlags = like.MiscFlags = 0;
        if (FAILED(device->CreateTexture2D(&like, nullptr, &copy)) || FAILED(device->CreateShaderResourceView(copy.Get(), nullptr, &view))) return false;
        if (chain) {
            if (FAILED(chain->ResizeBuffers(0, of.Width, of.Height, DXGI_FORMAT_UNKNOWN, 0))) return false;
        } else {
            ComPtr<IDXGIDevice> dxgi;
            ComPtr<IDXGIAdapter> adapter;
            ComPtr<IDXGIFactory2> factory;
            ComPtr<IDXGISwapChain1> made;
            DXGI_SWAP_CHAIN_DESC1 want{};
            want.Width = of.Width;
            want.Height = of.Height;
            want.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
            want.SampleDesc.Count = 1;
            want.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
            want.BufferCount = 3;
            want.Scaling = DXGI_SCALING_STRETCH;
            want.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
            want.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
            if (FAILED(device.As(&dxgi)) || FAILED(dxgi->GetAdapter(&adapter)) || FAILED(adapter->GetParent(IID_PPV_ARGS(&factory))) ||
                FAILED(factory->CreateSwapChainForComposition(device.Get(), &want, nullptr, &made)) || FAILED(made.As(&chain)) ||
                FAILED(chain->SetColorSpace1(DXGI_COLOR_SPACE_RGB_FULL_G10_NONE_P709))) return false;
        }
        w = of.Width;
        h = of.Height;
        return true;
    }

    bool draw(ID3D11Texture2D* picture, float white, float peak) {
        D3D11_TEXTURE2D_DESC of;
        picture->GetDesc(&of);
        if (of.SampleDesc.Count != 1 || !size(of)) return false;
        context->CopyResource(copy.Get(), picture);
        ComPtr<ID3D11Texture2D> back;
        ComPtr<ID3D11RenderTargetView> to;
        if (FAILED(chain->GetBuffer(0, IID_PPV_ARGS(&back))) || FAILED(device->CreateRenderTargetView(back.Get(), nullptr, &to))) return false;
        ComPtr<ID3DDeviceContextState> theirs;
        context->SwapDeviceContextState(state.Get(), &theirs);
        const float values[4] = {white, peak, 0, 0};
        const D3D11_VIEWPORT whole{0, 0, float(w), float(h), 0, 1};
        context->UpdateSubresource(screen.Get(), 0, nullptr, values, 0, 0);
        context->OMSetRenderTargets(1, to.GetAddressOf(), nullptr);
        context->RSSetViewports(1, &whole);
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context->VSSetShader(vs.Get(), nullptr, 0);
        context->PSSetShader(ps.Get(), nullptr, 0);
        context->PSSetConstantBuffers(0, 1, screen.GetAddressOf());
        context->PSSetShaderResources(0, 1, view.GetAddressOf());
        context->Draw(3, 0);
        context->OMSetRenderTargets(0, nullptr, nullptr);
        context->SwapDeviceContextState(theirs.Get(), nullptr);
        if (FAILED(chain->Present(0, 0))) return false;
        if (!shown) {
            visual->SetContent(chain.Get());
            composer->Commit();
            shown = true;
        }
        return true;
    }

    void hide() {
        if (!shown) return;
        visual->SetContent(nullptr);
        composer->Commit();
        shown = false;
    }
};

Output* output = nullptr;
bool failed = false;

// What the display under the window does right now.
struct Display {
    HMONITOR monitor = nullptr;
    ComPtr<IDXGIFactory1> factory;
    ULONGLONG asked = 0;
    bool hdr = false;
    float white = 1, peak = 1;  // in 80 nits, and as many times that white

    // The slider "SDR content brightness" in the Windows settings.
    static float paper(const wchar_t* name) {
        UINT32 paths = 0, modes = 0;
        if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &paths, &modes)) return 1;
        std::vector<DISPLAYCONFIG_PATH_INFO> path(paths);
        std::vector<DISPLAYCONFIG_MODE_INFO> mode(modes);
        if (QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &paths, path.data(), &modes, mode.data(), nullptr)) return 1;
        for (UINT32 i = 0; i < paths; ++i) {
            DISPLAYCONFIG_SOURCE_DEVICE_NAME source{};
            source.header = {DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME, sizeof source, path[i].sourceInfo.adapterId, path[i].sourceInfo.id};
            if (DisplayConfigGetDeviceInfo(&source.header) || std::wcscmp(source.viewGdiDeviceName, name)) continue;
            DISPLAYCONFIG_SDR_WHITE_LEVEL level{};
            level.header = {DISPLAYCONFIG_DEVICE_INFO_GET_SDR_WHITE_LEVEL, sizeof level, path[i].targetInfo.adapterId, path[i].targetInfo.id};
            if (!DisplayConfigGetDeviceInfo(&level.header) && level.SDRWhiteLevel) return level.SDRWhiteLevel / 1000.f;
        }
        return 1;
    }

    bool ask(HWND window) {
        const HMONITOR at = MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST);
        const ULONGLONG now = GetTickCount64();
        if (at == monitor && now - asked < 2000) return hdr;
        asked = now;
        if (at != monitor || !factory || !factory->IsCurrent()) {
            monitor = at;
            hdr = false;
            factory.Reset();
            if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) return false;
        }
        ComPtr<IDXGIAdapter1> adapter;
        for (UINT a = 0; SUCCEEDED(factory->EnumAdapters1(a, adapter.ReleaseAndGetAddressOf())); ++a) {
            ComPtr<IDXGIOutput> plain;
            for (UINT o = 0; SUCCEEDED(adapter->EnumOutputs(o, plain.ReleaseAndGetAddressOf())); ++o) {
                ComPtr<IDXGIOutput6> out;
                DXGI_OUTPUT_DESC1 about;
                if (FAILED(plain.As(&out)) || FAILED(out->GetDesc1(&about)) || about.Monitor != monitor) continue;
                const bool was = hdr;
                hdr = about.ColorSpace == DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020;
                if (!hdr) return false;
                white = paper(about.DeviceName);
                // Four times the white of a page is bright; more would only glare.
                peak = std::clamp(about.MaxLuminance / (white * 80), 1.f, 4.f);
                if (!was) std::fprintf(stderr, "[mother3:hdr] on: white %.0f nits, lights up to %.0f nits\n", white * 80, white * 80 * peak);
                return true;
            }
        }
        return hdr = false;
    }
} display;
#endif
}  // namespace

void set_enabled(bool on) {
    wanted = on;
#ifdef M3_HDR_SHADERS
    if (!on && output) output->hide();
#endif
}
bool enabled() { return wanted; }

bool present([[maybe_unused]] void* sdl_renderer, [[maybe_unused]] void* sdl_window) {
#ifdef M3_HDR_SHADERS
    if (failed) return false;
    auto* renderer = static_cast<SDL_Renderer*>(sdl_renderer);
    SDL_SysWMinfo info;
    SDL_VERSION(&info.version);
    if (!wanted || !SDL_GetWindowWMInfo(static_cast<SDL_Window*>(sdl_window), &info) || !display.ask(info.info.win.window)) {
        if (output) output->hide();
        return false;
    }
    ComPtr<ID3D11Device> device;
    device.Attach(SDL_RenderGetD3D11Device(renderer));
    if (output && (output->window != info.info.win.window || output->device.Get() != device.Get())) {
        delete output;  // another window, or the graphics card started over
        output = nullptr;
    }
    bool good = device != nullptr;
    if (good && !output) good = (output = new Output)->start(device.Get(), info.info.win.window);
    if (good) {
        ComPtr<ID3D11DeviceContext> context;
        ComPtr<ID3D11RenderTargetView> bound;
        ComPtr<ID3D11Resource> resource;
        ComPtr<ID3D11Texture2D> picture;
        SDL_RenderFlush(renderer);
        device->GetImmediateContext(&context);
        context->OMGetRenderTargets(1, &bound, nullptr);
        if (!bound) return false;  // nothing was drawn; SDL sorts it out
        bound->GetResource(&resource);
        good = SUCCEEDED(resource.As(&picture)) && output->draw(picture.Get(), display.white, display.peak);
    }
    if (good) return true;
    std::fprintf(stderr, "[mother3:hdr] not possible here, using the ordinary picture\n");
    if (output) output->hide();
    delete output;
    output = nullptr;
    failed = true;
#endif
    return false;
}
}  // namespace m3hdr
