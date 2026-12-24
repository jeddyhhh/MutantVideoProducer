#pragma once

#include <QString>
#include <atomic>

struct AVBufferRef;

// GPU / hardware acceleration switches and shared devices.
namespace hw {

struct Settings {
    std::atomic<bool> hardwareDecoding{true};  // D3D11VA / VAAPI / ... video decoding
    std::atomic<bool> gpuCompositing{true};    // OpenGL renderer for preview and export
    std::atomic<int> decodeMemoryMb{4096};     // GPU memory the hardware decoders' frames may take (more: on the CPU; 0: no limit)
};
Settings& settings();

// Shared hardware device used by all video decoders (created on first use).
// Returns null when no hardware decoder device is available. After the graphics driver reset, a new device: whatever
// holds frames or decoders of the last one compares and starts again (VideoDecoder, GpuCompositor).
AVBufferRef* decodeDevice(int* deviceType = nullptr);
// Lets the device go, so the next decodeDevice makes a new one (tests: what a driver reset does).
void dropDecodeDevice();
// e.g. "D3D11VA", or empty when none.
QString decodeDeviceName();

// True if the encoder can actually be opened on this machine (hardware
// encoders such as NVENC, AMF or Quick Sync need the matching GPU/driver).
bool encoderUsable(const QString& name);
bool isHardwareEncoder(const QString& name);

} // namespace hw
