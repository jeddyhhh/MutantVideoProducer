#pragma once

// Decoded video handed from the GPU's video decoder to OpenGL without a trip through system memory (Windows, D3D11VA
// decoding). A D3D11 pass copies the decoder's picture (NV12 or P010, a slice of the decoder's texture array) into
// two textures, Y and UV, that OpenGL shares through WGL_NV_DX_interop2; the GPU compositor's YUV shader then reads
// them as it reads uploaded planes, so the colours are the same. Anything it can't do (another driver, format or
// device) is left to the usual copy (av_hwframe_transfer_data).

#include <memory>

struct AVFrame;
class QOpenGLContext;

namespace d3dshare {

// Whether `context` (current) can share D3D11 textures: Windows, D3D11VA decoding, WGL_NV_DX_interop2, and
// MVP_CPU_INTEROP unset. When true, the compositor's decoders keep their D3D11 frames (VideoDecoder::setKeepHardwareFrames).
bool usable(QOpenGLContext* context);

class Sharer {
public:
    // For `frame`'s D3D11 device, with `context` current; null when it can't be done.
    static std::unique_ptr<Sharer> create(QOpenGLContext* context, const AVFrame* frame);
    ~Sharer();
    Sharer(const Sharer&) = delete;
    Sharer& operator=(const Sharer&) = delete;

    // The frame's planes as OpenGL textures (`gl`: Y as R8 or R16, UV as RG8 or RG16, linear filtering), locked for
    // OpenGL until release(slot). `slot` keeps one pair of textures (one per decoder). False: not shared.
    bool share(const void* slot, const AVFrame* frame, unsigned gl[2]);
    void release(const void* slot);
    // Frees the slot's textures.
    void forget(const void* slot);

    struct Impl;

private:
    explicit Sharer(std::unique_ptr<Impl> impl);
    std::unique_ptr<Impl> d;
};

} // namespace d3dshare
