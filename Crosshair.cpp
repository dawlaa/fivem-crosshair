#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "d3dcompiler.lib")

typedef HRESULT(__stdcall* PresentFn)(IDXGISwapChain* pSwapChain, UINT SyncInterval, UINT Flags);
PresentFn oPresent = nullptr;

ID3D11Device* pDevice = nullptr;
ID3D11DeviceContext* pContext = nullptr;
ID3D11RenderTargetView* pRenderTargetView = nullptr;
ID3D11VertexShader* pVS = nullptr;
ID3D11PixelShader* pPS = nullptr;
ID3D11BlendState* pBlendState = nullptr;
bool initialized = false;

const char* shaderCode = R"(
struct VS_OUT { float4 pos : SV_POSITION; float2 uv : TEXCOORD; };
VS_OUT VS(uint id : SV_VertexID) {
    VS_OUT o;
    o.uv = float2((id << 1) & 2, id & 2);
    o.pos = float4(o.uv * float2(2.0f, -2.0f) + float2(-1.0f, 1.0f), 0.0f, 1.0f);
    return o;
}
cbuffer Params : register(b0) { float2 center; float radius; float border; };
float4 PS(VS_OUT i) : SV_TARGET {
    float dist = length(i.pos.xy - center);
    if (dist <= radius) return float4(1.0f, 0.0f, 0.0f, 1.0f); // أحمر
    if (dist <= radius + border) return float4(0.0f, 0.0f, 0.0f, 1.0f); // إطار أسود
    discard;
    return float4(0, 0, 0, 0);
}
)";

ID3D11Buffer* pConstantBuffer = nullptr;
struct Constants { float center[2]; float radius; float border; };

void InitDX11(IDXGISwapChain* pSwapChain) {
    if (SUCCEEDED(pSwapChain->GetDevice(__uuidof(ID3D11Device), (void**)&pDevice))) {
        pDevice->GetImmediateContext(&pContext);
        ID3D11Texture2D* pBackBuffer = nullptr;
        pSwapChain->GetBuffer(0, __uuidof(ID3D11Texture2D), (void**)&pBackBuffer);
        if (pBackBuffer) {
            pDevice->CreateRenderTargetView(pBackBuffer, nullptr, &pRenderTargetView);
            pBackBuffer->Release();
        }

        ID3DBlob* vsBlob = nullptr;
        ID3DBlob* psBlob = nullptr;
        D3DCompile(shaderCode, strlen(shaderCode), nullptr, nullptr, nullptr, "VS", "vs_4_0", 0, 0, &vsBlob, nullptr);
        D3DCompile(shaderCode, strlen(shaderCode), nullptr, nullptr, nullptr, "PS", "ps_4_0", 0, 0, &psBlob, nullptr);
        if (vsBlob && psBlob) {
            pDevice->CreateVertexShader(vsBlob->GetBufferPointer(), vsBlob->GetBufferSize(), nullptr, &pVS);
            pDevice->CreatePixelShader(psBlob->GetBufferPointer(), psBlob->GetBufferSize(), nullptr, &pPS);
            vsBlob->Release();
            psBlob->Release();
        }

        D3D11_BUFFER_DESC bd = {};
        bd.Usage = D3D11_USAGE_DEFAULT;
        bd.ByteWidth = sizeof(Constants);
        bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        pDevice->CreateBuffer(&bd, nullptr, &pConstantBuffer);

        initialized = true;
    }
}

HRESULT __stdcall hkPresent(IDXGISwapChain* pSwapChain, UINT SyncInterval, UINT Flags) {
    if (!initialized) InitDX11(pSwapChain);

    if (pContext && pVS && pPS && pConstantBuffer) {
        DXGI_SWAP_CHAIN_DESC desc;
        pSwapChain->GetDesc(&desc);

        // تجديد الـ RenderTargetView لكل فريم لضمان التوافق مع تغيير الدقة أو Fullscreen
        ID3D11Texture2D* pBackBuffer = nullptr;
        ID3D11RenderTargetView* rtv = nullptr;
        if (SUCCEEDED(pSwapChain->GetBuffer(0, __uuidof(ID3D11Texture2D), (void**)&pBackBuffer))) {
            pDevice->CreateRenderTargetView(pBackBuffer, nullptr, &rtv);
            pBackBuffer->Release();
        }

        if (rtv) {
            Constants c = {
                { desc.BufferDesc.Width / 2.0f, desc.BufferDesc.Height / 2.0f },
                2.5f, // نصف القطر (قطر 5 بكسل)
                1.2f  // سمك الإطار الأسود
            };
            pContext->UpdateSubresource(pConstantBuffer, 0, nullptr, &c, 0, 0);

            D3D11_VIEWPORT vp = { 0, 0, (float)desc.BufferDesc.Width, (float)desc.BufferDesc.Height, 0.0f, 1.0f };
            pContext->RSSetViewports(1, &vp);
            pContext->OMSetRenderTargets(1, &rtv, nullptr);
            pContext->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            pContext->IASetInputLayout(nullptr);
            pContext->VSSetShader(pVS, nullptr, 0);
            pContext->PSSetShader(pPS, nullptr, 0);
            pContext->PSSetConstantBuffers(0, 1, &pConstantBuffer);
            pContext->Draw(3, 0);
            rtv->Release();
        }
    }
    return oPresent(pSwapChain, SyncInterval, Flags);
}

DWORD WINAPI HookThread(LPVOID) {
    WNDCLASSEXA wc = { sizeof(WNDCLASSEXA), CS_CLASSDC, DefWindowProcA, 0, 0, GetModuleHandleA(nullptr), nullptr, nullptr, nullptr, nullptr, "DX11Dummy", nullptr };
    RegisterClassExA(&wc);
    HWND hWnd = CreateWindowA("DX11Dummy", nullptr, WS_OVERLAPPEDWINDOW, 0, 0, 100, 100, nullptr, nullptr, wc.hInstance, nullptr);

    DXGI_SWAP_CHAIN_DESC sd = {};
    sd.BufferCount = 1;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = hWnd;
    sd.SampleDesc.Count = 1;
    sd.Windowed = TRUE;

    IDXGISwapChain* pSwapChain = nullptr;
    ID3D11Device* pTempDevice = nullptr;
    D3D_FEATURE_LEVEL featureLevel;

    if (SUCCEEDED(D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &sd, &pSwapChain, &pTempDevice, &featureLevel, nullptr))) {
        void** vTable = *reinterpret_cast<void***>(pSwapChain);
        void* pPresentAddr = vTable[8];

        DWORD oldProtect;
        VirtualProtect(vTable + 8, sizeof(void*), PAGE_EXECUTE_READWRITE, &oldProtect);
        oPresent = reinterpret_cast<PresentFn>(pPresentAddr);

        // استخدام Inline Hook بسيط على بداية Present (x64)
        BYTE patch[14] = { 0xFF, 0x25, 0x00, 0x00, 0x00, 0x00 };
        *reinterpret_cast<void**>(patch + 6) = reinterpret_cast<void*>(hkPresent);

        // حفظ البايتات الأصلية في Trampoline
        BYTE* trampoline = (BYTE*)VirtualAlloc(nullptr, 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
        memcpy(trampoline, pPresentAddr, 14);
        trampoline[14] = 0xFF; trampoline[15] = 0x25;
        *(DWORD*)(trampoline + 16) = 0;
        *(void**)(trampoline + 20) = (BYTE*)pPresentAddr + 14;
        oPresent = reinterpret_cast<PresentFn>(trampoline);

        DWORD pOld;
        VirtualProtect(pPresentAddr, 14, PAGE_EXECUTE_READWRITE, &pOld);
        memcpy(pPresentAddr, patch, 14);
        VirtualProtect(pPresentAddr, 14, pOld, &pOld);

        pSwapChain->Release();
        pTempDevice->Release();
    }

    DestroyWindow(hWnd);
    UnregisterClassA("DX11Dummy", wc.hInstance);
    return 0;
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hModule);
        CreateThread(nullptr, 0, HookThread, nullptr, 0, nullptr);
    }
    return TRUE;
}
