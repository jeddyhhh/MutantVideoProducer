#pragma once

#include "core/FrameRenderer.h"

#include <QPoint>
#include <map>
#include <memory>
#include <vector>

class QOffscreenSurface;
namespace nodes {
struct Graph;
}

// OpenGL 3.3 renderer with the same output as the CPU Compositor:
// YUV->RGB conversion, scaling, pan/crop, blending, effects and transitions
// run as shaders. Effects without a GPU implementation (e.g. FFmpeg Filter)
// transparently fall back to their CPU code. Not thread-safe; create and use
// it on one thread.
class GpuCompositor : public FrameRenderer {
public:
    static std::unique_ptr<GpuCompositor> create(QOffscreenSurface* surface, bool highQuality, QString* error);
    ~GpuCompositor() override;

    QImage render(const ProjectSnapshot& snap, TimeUs t, QSize outSize) override;
    QImage renderLive(const QImage& frame, const EffectChain& chain, TimeUs t, double fps, bool keepAlpha = false) override;
    QImage renderLiveFrame(const LiveFrameJob& job, QImage* clean = nullptr) override;
    QString name() const override;
    bool isGpu() const override { return true; }
    bool renderYuv(const ProjectSnapshot& snap, TimeUs t, AVFrame* frame, int framing = -1, QSize inner = {}, QSize fill = {}) override;
    bool queueYuv(const ProjectSnapshot& snap, TimeUs t, const AVFrame* frame, int framing = -1, QSize inner = {}, QSize fill = {}) override;
    bool takeYuv(AVFrame* frame) override;
    // Stabilize's block matching (Stabilizer.cpp): for each block (top-left corner, `size` pixels square, at most 64) of
    // grey picture `a`, the sum of the differences from `b` at every shift within +-radius, row by row of blocks
    // ((2 radius + 1) squared a block, dy then dx from -radius). Both Grayscale8 and the same size; false on failure.
    bool blockDifferences(const QImage& a, const QImage& b, const std::vector<QPoint>& blocks, int size, int radius, std::vector<float>* out);
    // Decoded frames taken straight from the GPU's video decoder (D3D11Share.h), not copied through system memory.
    int sharedFrames() const;
    // Effects run through their CPU code so far (download/upload round trips).
    int cpuFallbacks() const;
    // Profiling: while set, each top-level track's drawing time (ms, the GPU waited for) is added to `into`, by track
    // name. Slows drawing down a little; nullptr to stop.
    void setTrackTiming(std::map<QString, double>* into);
    // The Effect Builder's preview: `graph` on `source` (each node's state kept from one call to the next), with each
    // node's picture, at most `thumb` big, in `thumbs`; in `onGpu`, whether each node ran on the GPU (false: its CPU code).
    QImage renderGraph(const nodes::Graph& graph, const QImage& source, const RenderContext& ctx, std::map<int, QImage>* thumbs, QSize thumb,
                       std::map<int, bool>* onGpu = nullptr);

    struct Impl;

private:
    explicit GpuCompositor(std::unique_ptr<Impl> impl);
    // What `draw` draws. When the graphics card was reset meanwhile (its driver failed or was updated: everything on it
    // is gone, and a renderer left as it was showed nothing more), with a new OpenGL context, or else `onCpu`.
    template <class Draw, class OnCpu>
    auto drawn(Draw draw, OnCpu onCpu) -> decltype(onCpu());
    bool rebuild();
    FrameRenderer& cpu();

    std::unique_ptr<Impl> d; // (null: lost, and not made again yet)
    QOffscreenSurface* m_surface = nullptr;
    bool m_highQuality = false;
    std::map<QString, double>* m_trackTiming = nullptr;
    std::unique_ptr<FrameRenderer> m_cpu; // (stands in while the graphics card doesn't work)
};
