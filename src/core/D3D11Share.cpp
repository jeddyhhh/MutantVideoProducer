#include "core/D3D11Share.h"

#include "core/Hardware.h"

#include <QOpenGLContext>
#include <QOpenGLFunctions>
#include <QtGlobal>

#ifdef _WIN32
#include <d3d11.h>
#include <d3dcompiler.h>
#include <wrl/client.h>

#include <map>
#include <utility>

extern "C" {
#include <libavutil/frame.h>
#include <libavutil/hwcontext.h>
#include <libavutil/hwcontext_d3d11va.h>
}

namespace d3dshare {
namespace {

using Microsoft::WRL::ComPtr;

constexpr GLenum kWglAccessReadOnly = 0x0000; // WGL_ACCESS_READ_ONLY_NV
using OpenDevice = HANDLE(WINAPI*)(void*);
using CloseDevice = BOOL(WINAPI*)(HANDLE);
using RegisterObject = HANDLE(WINAPI*)(HANDLE, void*, GLuint, GLenum, GLenum);
using UnregisterObject = BOOL(WINAPI*)(HANDLE, HANDLE);
using LockObjects = BOOL(WINAPI*)(HANDLE, GLint, HANDLE*);

// A triangle covering the target, and the two copies (each pixel loaded, not sampled: exact).
const char* kVertex = R"(
float4 main(uint id : SV_VertexID) : SV_Position
{
    float2 p = float2((id << 1) & 2, id & 2);
    return float4(p * float2(2, -2) + float2(-1, 1), 0, 1);
})";
const char* kLuma = R"(
Texture2DArray<float> plane : register(t0);
float main(float4 p : SV_Position) : SV_Target { return plane.Load(int4(int2(p.xy), 0, 0)); })";
const char* kChroma = R"(
Texture2DArray<float2> plane : register(t0);
float2 main(float4 p : SV_Position) : SV_Target { return plane.Load(int4(int2(p.xy), 0, 0)); })";

ComPtr<ID3DBlob> compile(const char* source, const char* target)
{
    ComPtr<ID3DBlob> code, errors;
    if (FAILED(D3DCompile(source, strlen(source), nullptr, nullptr, nullptr, "main", target, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &errors)))
        return nullptr;
    return code;
}

// Every use of the device: the decoders and the other renderers use it from their own threads, and sharing with OpenGL
// (register, lock, unlock) works on it too. Unlocked, those could run in the middle of a decoder's or another
// renderer's work. (FFmpeg's lock: the same thread may take it again.)
struct DeviceLock {
    AVD3D11VADeviceContext* hw;
    explicit DeviceLock(AVD3D11VADeviceContext* h) : hw(h) { hw->lock(hw->lock_ctx); }
    ~DeviceLock() { hw->unlock(hw->lock_ctx); }
    DeviceLock(const DeviceLock&) = delete;
    DeviceLock& operator=(const DeviceLock&) = delete;
};

} // namespace

struct Sharer::Impl {
    QOpenGLContext* context = nullptr;
    AVBufferRef* deviceRef = nullptr; // (keeps the decoders' device alive while its textures are shared)
    AVD3D11VADeviceContext* hw = nullptr;
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11PixelShader> luma, chroma;
    HANDLE glDevice = nullptr;
    OpenDevice openDevice = nullptr;
    CloseDevice closeDevice = nullptr;
    RegisterObject registerObject = nullptr;
    UnregisterObject unregisterObject = nullptr;
    LockObjects lockObjects = nullptr, unlockObjects = nullptr;

    struct Slot {
        int w = 0, h = 0;
        DXGI_FORMAT fy = DXGI_FORMAT_UNKNOWN, fuv = DXGI_FORMAT_UNKNOWN;
        ComPtr<ID3D11Texture2D> tex[2];
        ComPtr<ID3D11RenderTargetView> rtv[2];
        GLuint gl[2] = {0, 0};
        HANDLE objects[2] = {nullptr, nullptr};
        bool locked = false;
    };
    std::map<const void*, Slot> bySlot;
    // The views of the decoder's texture array slices (the texture held, so its address isn't reused).
    struct Views {
        ComPtr<ID3D11Texture2D> texture;
        ComPtr<ID3D11ShaderResourceView> srv[2];
    };
    std::map<std::pair<ID3D11Texture2D*, UINT>, Views> views;

    bool current() const { return context && QOpenGLContext::currentContext() == context; }

    void unlock(Slot& s)
    {
        if (s.locked)
            unlockObjects(glDevice, 2, s.objects);
        s.locked = false;
    }

    void free(Slot& s)
    {
        unlock(s);
        for (HANDLE& o : s.objects)
            if (o) {
                unregisterObject(glDevice, o);
                o = nullptr;
            }
        if (s.gl[0] || s.gl[1])
            context->functions()->glDeleteTextures(2, s.gl);
        s = Slot();
    }

    bool make(Slot& s, int w, int h, DXGI_FORMAT fy, DXGI_FORMAT fuv)
    {
        free(s);
        s.w = w;
        s.h = h;
        s.fy = fy;
        s.fuv = fuv;
        QOpenGLFunctions* gl = context->functions();
        gl->glGenTextures(2, s.gl);
        for (int i = 0; i < 2; ++i) {
            D3D11_TEXTURE2D_DESC td = {};
            td.Width = UINT(i ? (w + 1) / 2 : w);
            td.Height = UINT(i ? (h + 1) / 2 : h);
            td.MipLevels = 1;
            td.ArraySize = 1;
            td.Format = i ? fuv : fy;
            td.SampleDesc.Count = 1;
            td.Usage = D3D11_USAGE_DEFAULT;
            td.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
            if (FAILED(hw->device->CreateTexture2D(&td, nullptr, &s.tex[i]))
                || FAILED(hw->device->CreateRenderTargetView(s.tex[i].Get(), nullptr, &s.rtv[i])))
                return false;
            s.objects[i] = registerObject(glDevice, s.tex[i].Get(), s.gl[i], GL_TEXTURE_2D, kWglAccessReadOnly);
            if (!s.objects[i])
                return false;
            gl->glBindTexture(GL_TEXTURE_2D, s.gl[i]);
            gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        }
        return true;
    }

    Views* viewsOf(ID3D11Texture2D* texture, UINT slice, DXGI_FORMAT fy, DXGI_FORMAT fuv)
    {
        const auto key = std::make_pair(texture, slice);
        if (auto it = views.find(key); it != views.end())
            return &it->second;
        if (views.size() > 256) // (decoders come and go: their old arrays let go)
            views.clear();
        Views v;
        v.texture = texture;
        for (int i = 0; i < 2; ++i) {
            D3D11_SHADER_RESOURCE_VIEW_DESC sd = {};
            sd.Format = i ? fuv : fy; // (the plane: R8/R16 the luma, R8G8/R16G16 the chroma)
            sd.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DARRAY;
            sd.Texture2DArray.MostDetailedMip = 0;
            sd.Texture2DArray.MipLevels = 1;
            sd.Texture2DArray.FirstArraySlice = slice;
            sd.Texture2DArray.ArraySize = 1;
            if (FAILED(hw->device->CreateShaderResourceView(texture, &sd, &v.srv[i])))
                return nullptr;
        }
        return &views.emplace(key, std::move(v)).first->second;
    }

    ~Impl()
    {
        if (current()) {
            const DeviceLock lock(hw);
            for (auto& [key, s] : bySlot)
                free(s);
            if (glDevice)
                closeDevice(glDevice);
        } // (else the context is gone, and the driver freed what it shared)
        bySlot.clear();
        views.clear();
        vs.Reset();
        luma.Reset();
        chroma.Reset();
        av_buffer_unref(&deviceRef);
    }
};

bool usable(QOpenGLContext* context)
{
    if (!context || qEnvironmentVariableIsSet("MVP_CPU_INTEROP") || !hw::settings().hardwareDecoding)
        return false;
    int type = 0;
    if (!hw::decodeDevice(&type) || type != AV_HWDEVICE_TYPE_D3D11VA)
        return false;
    return context->getProcAddress("wglDXOpenDeviceNV") && context->getProcAddress("wglDXRegisterObjectNV")
           && context->getProcAddress("wglDXLockObjectsNV");
}

std::unique_ptr<Sharer> Sharer::create(QOpenGLContext* context, const AVFrame* frame)
{
    if (!usable(context) || !frame || frame->format != AV_PIX_FMT_D3D11 || !frame->hw_frames_ctx)
        return nullptr;
    const auto* frames = reinterpret_cast<const AVHWFramesContext*>(frame->hw_frames_ctx->data);
    if (frames->device_ctx->type != AV_HWDEVICE_TYPE_D3D11VA)
        return nullptr;
    auto d = std::make_unique<Impl>();
    d->context = context;
    d->deviceRef = av_buffer_ref(frames->device_ref);
    d->hw = static_cast<AVD3D11VADeviceContext*>(frames->device_ctx->hwctx);
    d->openDevice = reinterpret_cast<OpenDevice>(context->getProcAddress("wglDXOpenDeviceNV"));
    d->closeDevice = reinterpret_cast<CloseDevice>(context->getProcAddress("wglDXCloseDeviceNV"));
    d->registerObject = reinterpret_cast<RegisterObject>(context->getProcAddress("wglDXRegisterObjectNV"));
    d->unregisterObject = reinterpret_cast<UnregisterObject>(context->getProcAddress("wglDXUnregisterObjectNV"));
    d->lockObjects = reinterpret_cast<LockObjects>(context->getProcAddress("wglDXLockObjectsNV"));
    d->unlockObjects = reinterpret_cast<LockObjects>(context->getProcAddress("wglDXUnlockObjectsNV"));
    if (!d->deviceRef || !d->openDevice || !d->closeDevice || !d->registerObject || !d->unregisterObject || !d->lockObjects || !d->unlockObjects)
        return nullptr;
    const ComPtr<ID3DBlob> vs = compile(kVertex, "vs_4_0"), luma = compile(kLuma, "ps_4_0"), chroma = compile(kChroma, "ps_4_0");
    if (!vs || !luma || !chroma
        || FAILED(d->hw->device->CreateVertexShader(vs->GetBufferPointer(), vs->GetBufferSize(), nullptr, &d->vs))
        || FAILED(d->hw->device->CreatePixelShader(luma->GetBufferPointer(), luma->GetBufferSize(), nullptr, &d->luma))
        || FAILED(d->hw->device->CreatePixelShader(chroma->GetBufferPointer(), chroma->GetBufferSize(), nullptr, &d->chroma)))
        return nullptr;
    {
        const DeviceLock lock(d->hw);
        d->glDevice = d->openDevice(d->hw->device);
    }
    if (!d->glDevice)
        return nullptr;
    return std::unique_ptr<Sharer>(new Sharer(std::move(d)));
}

Sharer::Sharer(std::unique_ptr<Impl> impl) : d(std::move(impl)) {}
Sharer::~Sharer() = default;

bool Sharer::share(const void* slot, const AVFrame* frame, unsigned gl[2])
{
    if (!d->current() || !frame || frame->format != AV_PIX_FMT_D3D11 || !frame->hw_frames_ctx)
        return false;
    const auto* frames = reinterpret_cast<const AVHWFramesContext*>(frame->hw_frames_ctx->data);
    if (frames->device_ctx->hwctx != d->hw)
        return false;
    DXGI_FORMAT fy, fuv;
    if (frames->sw_format == AV_PIX_FMT_NV12)
        fy = DXGI_FORMAT_R8_UNORM, fuv = DXGI_FORMAT_R8G8_UNORM;
    else if (frames->sw_format == AV_PIX_FMT_P010)
        fy = DXGI_FORMAT_R16_UNORM, fuv = DXGI_FORMAT_R16G16_UNORM;
    else
        return false;
    auto* texture = reinterpret_cast<ID3D11Texture2D*>(frame->data[0]);
    const UINT slice = UINT(reinterpret_cast<intptr_t>(frame->data[1]));
    D3D11_TEXTURE2D_DESC td;
    texture->GetDesc(&td);
    if (!(td.BindFlags & D3D11_BIND_SHADER_RESOURCE))
        return false; // (the decoder's own pool: shaders can't read it)
    const DeviceLock lock(d->hw);
    Impl::Slot& s = d->bySlot[slot];
    d->unlock(s);
    if ((s.w != frame->width || s.h != frame->height || s.fy != fy || !s.objects[0]) && !d->make(s, frame->width, frame->height, fy, fuv)) {
        d->free(s);
        d->bySlot.erase(slot);
        return false;
    }
    Impl::Views* v = d->viewsOf(texture, slice, fy, fuv);
    if (v) {
        ID3D11DeviceContext* dc = d->hw->device_context;
        dc->IASetInputLayout(nullptr);
        dc->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        dc->VSSetShader(d->vs.Get(), nullptr, 0);
        for (int i = 0; i < 2; ++i) {
            const D3D11_VIEWPORT vp = {0, 0, float(i ? (s.w + 1) / 2 : s.w), float(i ? (s.h + 1) / 2 : s.h), 0, 1};
            ID3D11RenderTargetView* rtv = s.rtv[i].Get();
            ID3D11ShaderResourceView* srv = v->srv[i].Get();
            dc->OMSetRenderTargets(1, &rtv, nullptr);
            dc->RSSetViewports(1, &vp);
            dc->PSSetShader(i ? d->chroma.Get() : d->luma.Get(), nullptr, 0);
            dc->PSSetShaderResources(0, 1, &srv);
            dc->Draw(3, 0);
        }
        ID3D11ShaderResourceView* none = nullptr;
        dc->PSSetShaderResources(0, 1, &none);
        dc->OMSetRenderTargets(0, nullptr, nullptr);
        dc->Flush();
    }
    if (!v || !d->lockObjects(d->glDevice, 2, s.objects))
        return false;
    s.locked = true;
    gl[0] = s.gl[0];
    gl[1] = s.gl[1];
    return true;
}

void Sharer::release(const void* slot)
{
    if (auto it = d->bySlot.find(slot); it != d->bySlot.end() && d->current()) {
        const DeviceLock lock(d->hw);
        d->unlock(it->second);
    }
}

void Sharer::forget(const void* slot)
{
    if (auto it = d->bySlot.find(slot); it != d->bySlot.end()) {
        const DeviceLock lock(d->hw);
        if (d->current())
            d->free(it->second);
        d->bySlot.erase(it);
    }
}

} // namespace d3dshare

#else // not Windows: nothing to share with

namespace d3dshare {
struct Sharer::Impl {};
bool usable(QOpenGLContext*) { return false; }
std::unique_ptr<Sharer> Sharer::create(QOpenGLContext*, const AVFrame*) { return nullptr; }
Sharer::Sharer(std::unique_ptr<Impl> impl) : d(std::move(impl)) {}
Sharer::~Sharer() = default;
bool Sharer::share(const void*, const AVFrame*, unsigned*) { return false; }
void Sharer::release(const void*) {}
void Sharer::forget(const void*) {}
} // namespace d3dshare

#endif
