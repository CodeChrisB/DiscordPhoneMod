// The camera's filters. The game can only change the colours of the whole screen, so the plugin draws the filtered picture itself: Look = a
// window that lets everything through, exactly over the hole of the viewfinder; it shows the game's own window (captured, so it never sees
// itself) through a small shader. Photos and videos get the same shader in Camera (camera.h).
#pragma once
#include <windows.h>
#include <d3d11_1.h>
#include <d3dcommon.h>
#include <winrt/base.h>
#include <atomic>

struct Filter { float gain[3], sat, contrast, lift, edges, grain; };
// Same order as FILTERS in tools/make_camera_frames.py; the script has their number (LOOKS)
static const Filter FILTERS[] = {
    {{1, 1, 1}, 1, 1, 0, 0, 0},                             // Normal
    {{1, 1, 1}, 1.45f, 1.08f, 0, 0, 0},                     // Vivid
    {{1.10f, 1.00f, .80f}, 1, 1, 0, 0, 0},                  // Warm
    {{.84f, .98f, 1.14f}, 1, 1, 0, 0, 0},                   // Cold
    {{1.08f, 1.00f, .80f}, .60f, .88f, .03f, .35f, .05f},   // Vintage
    {{1.12f, .95f, .72f}, 0, 1, 0, 0, 0},                   // Sepia
    {{1, 1, 1}, 0, 1.05f, 0, 0, 0},                         // Black & white
    {{1, 1, 1}, 0, 1.35f, 0, .50f, .08f},                   // Noir
};
static const int LOOKS = sizeof FILTERS / sizeof *FILTERS;
static std::atomic<int> g_look;  // which one; 0 = none

struct FilterPass {  // draws a part of a texture through a filter
    winrt::com_ptr<ID3D11VertexShader> vs; winrt::com_ptr<ID3D11PixelShader> ps; winrt::com_ptr<ID3D11Buffer> cb; winrt::com_ptr<ID3D11SamplerState> smp; UINT n = 0;
    void init(ID3D11Device* dev) {
        static const char SRC[] = R"(cbuffer C:register(b0){float4 part;float3 gain;float sat;float contrast,lift,edges,grain;float2 size;float seed,pad;}
Texture2D t:register(t0);SamplerState s:register(s0);struct V{float4 p:SV_Position;float2 u:TEXCOORD;};
V v(uint i:SV_VertexID){V o;o.u=float2(i&1,i>>1)*2;o.p=float4(o.u.x*2-1,1-o.u.y*2,0,1);return o;}
float4 p(V i):SV_Target{float3 c=t.Sample(s,lerp(part.xy,part.zw,i.u)).rgb;float g=dot(c,float3(.2126,.7152,.0722));c=lerp(g.xxx,c,sat)*gain;
c=(c-.5)*contrast+.5+lift;c*=1-edges*smoothstep(.45,1,length(i.u-.5)*1.4142);
float2 q=floor(i.u*size);c+=(frac(sin(dot(q+seed,float2(12.9898,78.233)))*43758.5453)-.5)*grain;return float4(saturate(c),1);})";
        typedef HRESULT(WINAPI * Compile)(LPCVOID, SIZE_T, LPCSTR, const void*, void*, LPCSTR, LPCSTR, UINT, UINT, ID3DBlob**, ID3DBlob**);
        HMODULE lib = LoadLibraryExW(L"d3dcompiler_47.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);  // part of Windows
        auto compile = lib ? (Compile)GetProcAddress(lib, "D3DCompile") : nullptr;
        if (!compile) winrt::throw_hresult(E_NOINTERFACE);
        auto make = [&](const char* f, const char* model) { winrt::com_ptr<ID3DBlob> b; winrt::check_hresult(compile(SRC, sizeof SRC - 1, nullptr, nullptr, nullptr, f, model, 0, 0, b.put(), nullptr)); return b; };
        auto a = make("v", "vs_4_0"), b = make("p", "ps_4_0");
        winrt::check_hresult(dev->CreateVertexShader(a->GetBufferPointer(), a->GetBufferSize(), nullptr, vs.put()));
        winrt::check_hresult(dev->CreatePixelShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, ps.put()));
        D3D11_BUFFER_DESC bd{64, D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER}; winrt::check_hresult(dev->CreateBuffer(&bd, nullptr, cb.put()));
        D3D11_SAMPLER_DESC sd{D3D11_FILTER_MIN_MAG_MIP_LINEAR, D3D11_TEXTURE_ADDRESS_CLAMP, D3D11_TEXTURE_ADDRESS_CLAMP, D3D11_TEXTURE_ADDRESS_CLAMP}; sd.MaxLOD = 0;
        winrt::check_hresult(dev->CreateSamplerState(&sd, smp.put()));
    }
    void draw(ID3D11Device* dev, ID3D11DeviceContext* c, ID3D11Texture2D* from, RECT part, ID3D11Texture2D* to, int which) {
        winrt::com_ptr<ID3D11ShaderResourceView> in; winrt::com_ptr<ID3D11RenderTargetView> out; D3D11_TEXTURE2D_DESC a, b; from->GetDesc(&a); to->GetDesc(&b);
        winrt::check_hresult(dev->CreateShaderResourceView(from, nullptr, in.put())); winrt::check_hresult(dev->CreateRenderTargetView(to, nullptr, out.put()));
        const Filter& f = FILTERS[which]; const bool tall = b.Height > b.Width;
        const float k[16] = {part.left / (float)a.Width, part.top / (float)a.Height, part.right / (float)a.Width, part.bottom / (float)a.Height, f.gain[0], f.gain[1], f.gain[2], f.sat,
                             f.contrast, f.lift, f.edges, f.grain, tall ? 720.f : 1280.f, tall ? 1280.f : 720.f, (float)(n++ % 61), 0};
        c->UpdateSubresource(cb.get(), 0, nullptr, k, 0, 0);
        D3D11_VIEWPORT vp{0, 0, (float)b.Width, (float)b.Height, 0, 1}; c->RSSetViewports(1, &vp);
        ID3D11RenderTargetView* o = out.get(); ID3D11ShaderResourceView* i = in.get(); ID3D11Buffer* cbs = cb.get(); ID3D11SamplerState* ss = smp.get();
        c->OMSetRenderTargets(1, &o, nullptr); c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST); c->IASetInputLayout(nullptr);
        c->VSSetShader(vs.get(), nullptr, 0); c->PSSetShader(ps.get(), nullptr, 0); c->PSSetConstantBuffers(0, 1, &cbs); c->PSSetSamplers(0, 1, &ss); c->PSSetShaderResources(0, 1, &i);
        c->Draw(3, 0);
        o = nullptr; i = nullptr; c->OMSetRenderTargets(1, &o, nullptr); c->PSSetShaderResources(0, 1, &i);
    }
};
