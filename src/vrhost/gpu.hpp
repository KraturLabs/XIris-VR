#pragma once
#include <d3d12.h>
#include <d3d12sdklayers.h>
#include <dxgi1_6.h>
#include <wrl/client.h>
#include <array>
#include <string>
#include "../../xiris/src/vr/transport.hpp"

namespace xi12::vrhost {
using Microsoft::WRL::ComPtr;
struct Command {
    ComPtr<ID3D12CommandAllocator> allocator;
    ComPtr<ID3D12GraphicsCommandList> list;
    uint64_t done = 0;
};
void check(HRESULT result, const char *operation);
void barrier(ID3D12GraphicsCommandList *, ID3D12Resource *, D3D12_RESOURCE_STATES, D3D12_RESOURCE_STATES);
void write_png(const std::wstring &path, const uint8_t *pixels, UINT width, UINT height, UINT pitch, bool bgra);
// What the received pictures are left in: copied from (to the headset, a capture) and read by the warp.
constexpr D3D12_RESOURCE_STATES readable = D3D12_RESOURCE_STATE_COPY_SOURCE | D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE |
    D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
class Gpu {
public:
    ~Gpu();
    void initialize(const LUID *adapter, D3D_FEATURE_LEVEL minimum, bool debug);
    void begin(Command &);
    void execute(Command &);
    void wait(uint64_t);
    void idle();
    uint64_t completed() const { return completion_->GetCompletedValue(); }
    void connect(const vr::ProducerState &);
    void disconnect();
    void consume(vr::Header &, uint32_t space_generation);
    void release_completed(vr::Header &);
    void capture(const std::wstring &prefix, int set = -1);   // (-1: the newest)
    ID3D12Device *device() const { return device_.Get(); }
    ID3D12CommandQueue *queue() const { return queue_.Get(); }
    ID3D12Resource *eyes() const { return colour_[current_].Get(); }
    ID3D12Resource *ui() const { return have_ui_ ? latest_ui_.Get() : nullptr; }
    LUID luid() const { return luid_; }
    const vr::FrameSlot &frame() const { return frames_[current_]; }
    bool have_frame() const { return have_frame_; }
    void invalidate_frame() { have_frame_ = have_previous_ = false; }
    // Spacewarp: the two newest frames are kept (sets 0 and 1, `current()` the newest), each with its eyes' depth and
    // motion when the game sent them (`warp_pictures`). `sets_serial` changes when the sets are made anew (connect).
    unsigned current() const { return current_; }
    bool warp_pictures(unsigned set) const { return depth_[set] && (frames_[set].warp & vr::WarpPictures); }
    bool have_previous() const { return have_previous_; }
    const vr::FrameSlot &frame(unsigned set) const { return frames_[set]; }
    ID3D12Resource *colour(unsigned set) const { return colour_[set].Get(); }
    ID3D12Resource *depth(unsigned set) const { return depth_[set].Get(); }
    ID3D12Resource *motion(unsigned set) const { return motion_[set].Get(); }
    ID3D12Resource *names(unsigned set) const { return names_[set].Get(); }   // (its eyes' names, when apart: vr::NamesApart)
    const vr::ProducerState &producer() const { return producer_; }
    uint32_t sets_serial = 0;
    uint64_t copied = 0, dropped = 0;
private:
    void make_latest();
    ComPtr<ID3D12Device> device_;
    ComPtr<ID3D12CommandQueue> queue_;
    ComPtr<ID3D12Fence> completion_, ready_;
    ComPtr<ID3D12InfoQueue> debug_;
    HANDLE event_ = nullptr;
    uint64_t next_ = 1;
    LUID luid_{};
    vr::ProducerState producer_{};
    std::array<ComPtr<ID3D12Resource>, vr::slot_count> shared_, shared_ui_, shared_depth_, shared_motion_, shared_names_;
    std::array<Command, vr::slot_count> copies_;
    std::array<bool, vr::slot_count> held_{};
    ComPtr<ID3D12Resource> colour_[2], depth_[2], motion_[2], names_[2], latest_ui_;
    D3D12_RESOURCE_STATES colour_state_[2]{}, depth_state_[2]{}, motion_state_[2]{}, names_state_[2]{};
    D3D12_RESOURCE_STATES ui_state_ = D3D12_RESOURCE_STATE_COPY_DEST;
    vr::FrameSlot frames_[2]{};
    int consumed_slot_ = -1;
    unsigned current_ = 0;
    bool have_frame_ = false, have_ui_ = false, have_previous_ = false;
};
}
