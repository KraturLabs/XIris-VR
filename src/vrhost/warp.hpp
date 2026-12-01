#pragma once
#include "gpu.hpp"
#include <vector>

namespace xi12::vrhost {
// Spacewarp: each eye of a received frame moved to the head pose and the moment it is shown at, from the frame's depth and
// motion. Every point is rebuilt from its depth in the frame's eye, seen from the pose it is shown at, and carried on along
// its own motion in the world (its motion less the share the head's own move gave it) by `step` frames. Each pixel of the
// result finds the point that lands on it by a few fixed-point steps; where none does (a moving thing uncovered what
// was behind it) the farther surface is taken. Drawn into the warp's own pair of pictures, which then go to the headset.
class Warp {
public:
    void initialize(Gpu &, uint32_t width, uint32_t height, DXGI_FORMAT format);
    // Set `set` of `gpu` moved to `to` (each eye's pose), by `step` frames of its world motion (0: the head alone).
    // `units_per_metre`: the game's units in a metre (its eyes' view space).
    void draw(Gpu &gpu, unsigned set, const vr::Eye (&to)[2], float step, float units_per_metre);
    // The self-check: the frame before (the other set) warped to the newest frame's poses and time, against the newest
    // and against the frame before unwarped. Each eye's mean difference, 0 to 255, over every sixteenth pixel.
    // False: no such pair now. After it the warp's pictures hold the frame before warped (capture: the check's own).
    bool self_check(Gpu &gpu, float units_per_metre);
    ID3D12Resource *output() const { return output_.Get(); }   // the pair, ready to copy from after draw
    void capture(Gpu &gpu, const std::wstring &prefix);
    // Read back what finished: the warp's GPU time and the check's differences (printed by report).
    void collect(Gpu &gpu);
    void report(bool final);
    uint64_t draws = 0, checks = 0;
private:
    struct Constants {
        float sizes[4];        // the depth and motion's width and height, the pictures' width and height
        float projection[4];   // _11, _22, _31, _32
        float depth_map[4];    // _43, _34 * _33, _34, the world motion's step
        float to_shown[3][4];  // the eye's view space (game units) to the shown pose's
        float to_before[3][4]; // ... and to the frame before's (the head's share of the motion)
        float misc[4];         // the eye (slice), the sky's distance, unused, unused
    };
    static_assert(sizeof(Constants) == 40 * 4);
    bool eye_constants(const vr::FrameSlot &, unsigned eye, const vr::Pose &to, float step, float units_per_metre, Constants &) const;
    void views(Gpu &);
    void record(Gpu &, ID3D12GraphicsCommandList *, unsigned set, const vr::Eye (&to)[2], float step, float units_per_metre, float variant = 0, bool names = false);
    ComPtr<ID3D12RootSignature> root_;
    ComPtr<ID3D12PipelineState> pso_, check_pso_;
    ComPtr<ID3D12DescriptorHeap> heap_, rtv_;
    ComPtr<ID3D12Resource> output_, sums_, zeros_;
    D3D12_RESOURCE_STATES output_state_ = D3D12_RESOURCE_STATE_COPY_SOURCE;
    ComPtr<ID3D12QueryHeap> times_;
    static constexpr unsigned ring = 8;
    struct Pending { ComPtr<ID3D12Resource> readback; uint64_t done = 0; bool timed = false, checked = false; };
    std::array<Pending, ring> pending_;
    std::array<Command, ring> commands_;
    unsigned next_ = 0;
    UINT increment_ = 0;
    uint32_t width_ = 0, height_ = 0, serial_ = 0, gpu_size_[2]{};   // (the pictures' size; the depth and motion's)
    double tick_ms_ = 0;
    std::vector<float> times_ms_;
    double error_warped_[2]{}, error_plain_[2]{}, error_variant_[2]{};
    uint64_t error_samples_ = 0;
};
}
