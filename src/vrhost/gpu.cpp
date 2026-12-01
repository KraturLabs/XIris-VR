#include "gpu.hpp"
#include <wincodec.h>
#include <cstdio>
#include <stdexcept>
#include <vector>

namespace xi12::vrhost {
void check(HRESULT result, const char *operation) {
    if (FAILED(result)) {
        char message[256]; sprintf_s(message, "%s failed: 0x%08lX", operation, result);
        throw std::runtime_error(message);
    }
}
void barrier(ID3D12GraphicsCommandList *list, ID3D12Resource *resource, D3D12_RESOURCE_STATES before, D3D12_RESOURCE_STATES after) {
    if (before == after) return;
    D3D12_RESOURCE_BARRIER b{};
    b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition = {resource, D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES, before, after};
    list->ResourceBarrier(1, &b);
}
Gpu::~Gpu() {
    try { idle(); } catch (...) {}
    if (debug_) {
        const auto count = debug_->GetNumStoredMessages();
        for (UINT64 i = 0; i < count; ++i) {
            SIZE_T size = 0; debug_->GetMessage(i, nullptr, &size);
            std::vector<uint8_t> bytes(size);
            auto *message = reinterpret_cast<D3D12_MESSAGE *>(bytes.data());
            if (SUCCEEDED(debug_->GetMessage(i, message, &size)) && message->Severity <= D3D12_MESSAGE_SEVERITY_WARNING)
                std::fprintf(stderr, "D3D12 %u: %s\n", message->Severity, message->pDescription);
        }
    }
    if (event_) CloseHandle(event_);
}
void Gpu::initialize(const LUID *required, D3D_FEATURE_LEVEL minimum, bool debug) {
    if (debug) {
        ComPtr<ID3D12Debug> layer;
        check(D3D12GetDebugInterface(IID_PPV_ARGS(&layer)), "D3D12 debug layer");
        layer->EnableDebugLayer();
    }
    ComPtr<IDXGIFactory6> factory;
    check(CreateDXGIFactory2(0, IID_PPV_ARGS(&factory)), "DXGI factory");
    ComPtr<IDXGIAdapter1> adapter;
    if (required) check(factory->EnumAdapterByLuid(*required, IID_PPV_ARGS(&adapter)), "OpenXR adapter");
    else check(factory->EnumAdapterByGpuPreference(0, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE, IID_PPV_ARGS(&adapter)), "GPU adapter");
    DXGI_ADAPTER_DESC1 desc{}; adapter->GetDesc1(&desc); luid_ = desc.AdapterLuid;
    check(D3D12CreateDevice(adapter.Get(), minimum, IID_PPV_ARGS(&device_)), "D3D12 device");
    if (debug) device_.As(&debug_);
    D3D12_COMMAND_QUEUE_DESC queue{};
    check(device_->CreateCommandQueue(&queue, IID_PPV_ARGS(&queue_)), "D3D12 queue");
    check(device_->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&completion_)), "completion fence");
    event_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!event_) check(HRESULT_FROM_WIN32(GetLastError()), "fence event");
    std::printf("D3D12 presenter adapter: %ls\n", desc.Description);
}
void Gpu::wait(uint64_t value) {
    if (!value || completion_->GetCompletedValue() >= value) return;
    check(completion_->SetEventOnCompletion(value, event_), "fence completion event");
    if (WaitForSingleObject(event_, 10000) != WAIT_OBJECT_0) throw std::runtime_error("presenter GPU completion timed out");
    check(device_->GetDeviceRemovedReason(), "GPU device status");
}
void Gpu::idle() {
    if (!queue_ || !completion_) return;
    const auto value = next_++;
    check(queue_->Signal(completion_.Get(), value), "idle signal"); wait(value);
}
void Gpu::begin(Command &command) {
    if (!command.allocator) {
        check(device_->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&command.allocator)), "command allocator");
        check(device_->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, command.allocator.Get(), nullptr, IID_PPV_ARGS(&command.list)), "command list");
    } else {
        wait(command.done);
        check(command.allocator->Reset(), "allocator reset");
        check(command.list->Reset(command.allocator.Get(), nullptr), "command list reset");
    }
}
void Gpu::execute(Command &command) {
    check(command.list->Close(), "command list close");
    ID3D12CommandList *lists[] = {command.list.Get()};
    queue_->ExecuteCommandLists(1, lists);
    command.done = next_++;
    check(queue_->Signal(completion_.Get(), command.done), "completion signal");
}
template<class T> static void open_named(ID3D12Device *device, const vr::ProducerState &producer, const wchar_t *kind, uint32_t slot, ComPtr<T> &object) {
    wchar_t name[128]; vr::resource_name(name, producer.pid, producer.generation, kind, slot);
    HANDLE handle = nullptr;
    check(device->OpenSharedHandleByName(name, GENERIC_ALL, &handle), "named GPU handle");
    const HRESULT result = device->OpenSharedHandle(handle, IID_PPV_ARGS(&object));
    CloseHandle(handle); check(result, "shared GPU object");
}
static ComPtr<ID3D12Resource> copy_target(ID3D12Device *device, ID3D12Resource *source) {
    auto desc = source->GetDesc(); desc.Flags = D3D12_RESOURCE_FLAG_NONE;
    D3D12_HEAP_PROPERTIES heap{}; heap.Type = D3D12_HEAP_TYPE_DEFAULT;
    ComPtr<ID3D12Resource> result;
    check(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&result)), "presenter image");
    return result;
}
void Gpu::connect(const vr::ProducerState &producer) {
    disconnect(); producer_ = producer;
    open_named(device_.Get(), producer, L"ready", 0, ready_);
    for (uint32_t i = 0; i < vr::slot_count; ++i) {
        open_named(device_.Get(), producer, L"eyes", i, shared_[i]);
        const auto d = shared_[i]->GetDesc();
        if (d.Width != producer.width || d.Height != producer.height || d.DepthOrArraySize != 2 || d.MipLevels != 1 ||
            d.SampleDesc.Count != 1 || d.Format != static_cast<DXGI_FORMAT>(producer.format))
            throw std::runtime_error("producer eye resource does not match the negotiated image contract");
        if (producer.ui_width && producer.ui_height) open_named(device_.Get(), producer, L"ui", i, shared_ui_[i]);
        if (producer.motion_width && producer.motion_height) {
            open_named(device_.Get(), producer, L"depth", i, shared_depth_[i]);
            open_named(device_.Get(), producer, L"motion", i, shared_motion_[i]);
            open_named(device_.Get(), producer, L"names", i, shared_names_[i]);
            for (auto *r : {shared_depth_[i].Get(), shared_motion_[i].Get()}) {
                const auto m = r->GetDesc();
                if (m.Width != producer.motion_width || m.Height != producer.motion_height || m.DepthOrArraySize != 2 || m.MipLevels != 1)
                    throw std::runtime_error("producer depth or motion resource does not match the negotiated contract");
            }
        }
    }
    make_latest();
    std::printf("producer pid=%u generation=%u, eyes=%ux%u, format=%u, UI=%ux%u, spacewarp=%u depth and motion %ux%u\n", producer.pid,
        producer.generation, producer.width, producer.height, producer.format, producer.ui_width, producer.ui_height, producer.warp,
        producer.motion_width, producer.motion_height);
}
void Gpu::make_latest() {
    for (unsigned s = 0; s < 2; ++s) {
        colour_[s] = copy_target(device_.Get(), shared_[0].Get()); colour_state_[s] = D3D12_RESOURCE_STATE_COPY_DEST;
        if (shared_depth_[0]) {
            depth_[s] = copy_target(device_.Get(), shared_depth_[0].Get()); depth_state_[s] = D3D12_RESOURCE_STATE_COPY_DEST;
            motion_[s] = copy_target(device_.Get(), shared_motion_[0].Get()); motion_state_[s] = D3D12_RESOURCE_STATE_COPY_DEST;
            names_[s] = copy_target(device_.Get(), shared_names_[0].Get()); names_state_[s] = D3D12_RESOURCE_STATE_COPY_DEST;
        }
    }
    if (shared_ui_[0]) { latest_ui_ = copy_target(device_.Get(), shared_ui_[0].Get()); ui_state_ = D3D12_RESOURCE_STATE_COPY_DEST; }
    ++sets_serial;
}
void Gpu::disconnect() {
    idle();
    for (auto *list : {&shared_, &shared_ui_, &shared_depth_, &shared_motion_, &shared_names_}) for (auto &resource : *list) resource.Reset();
    for (unsigned s = 0; s < 2; ++s) { colour_[s].Reset(); depth_[s].Reset(); motion_[s].Reset(); names_[s].Reset(); frames_[s] = {}; }
    ready_.Reset(); latest_ui_.Reset(); held_.fill(false);
    have_frame_ = have_ui_ = have_previous_ = false; producer_ = {};
}
void Gpu::release_completed(vr::Header &header) {
    const auto done = completion_->GetCompletedValue();
    for (uint32_t i = 0; i < vr::slot_count; ++i) if (held_[i] && copies_[i].done <= done) {
        InterlockedExchange(&header.slots[i].state, vr::Free); held_[i] = false;
    }
}
void Gpu::consume(vr::Header &header, uint32_t space_generation) {
    if (!ready_) return;
    int selected = -1; uint32_t newest = 0;
    for (uint32_t i = 0; i < vr::slot_count; ++i) {
        auto &slot = header.slots[i];
        if (InterlockedCompareExchange(&slot.state, vr::Reading, vr::Ready) != vr::Ready) continue;
        if (slot.space_generation != space_generation) { InterlockedExchange(&slot.state, vr::Free); ++dropped; continue; }
        if (selected < 0 || static_cast<int32_t>(slot.frame_id - newest) > 0) {
            if (selected >= 0) { InterlockedExchange(&header.slots[selected].state, vr::Free); ++dropped; }
            selected = static_cast<int>(i); newest = slot.frame_id;
        } else { InterlockedExchange(&slot.state, vr::Free); ++dropped; }
    }
    if (selected < 0) return;
    auto &slot = header.slots[selected]; auto &command = copies_[selected];
    begin(command);
    check(queue_->Wait(ready_.Get(), slot.ready_value), "producer completion wait");
    auto *list = command.list.Get();
    // The newest frame goes into the other set; the one before stays as it was (spacewarp's check). (One queue: the
    // set's earlier reads come first.)
    const unsigned set = have_frame_ ? current_ ^ 1 : current_;
    const auto take = [&](ID3D12Resource *from, ID3D12Resource *to, D3D12_RESOURCE_STATES &state) {
        barrier(list, from, D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_COPY_SOURCE);
        barrier(list, to, state, D3D12_RESOURCE_STATE_COPY_DEST);
        list->CopyResource(to, from);
        barrier(list, from, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_COMMON);
        barrier(list, to, D3D12_RESOURCE_STATE_COPY_DEST, readable);
        state = readable;
    };
    take(shared_[selected].Get(), colour_[set].Get(), colour_state_[set]);
    const bool pictures = shared_depth_[selected] && (slot.warp & vr::WarpPictures);
    if (pictures) {
        take(shared_depth_[selected].Get(), depth_[set].Get(), depth_state_[set]);
        take(shared_motion_[selected].Get(), motion_[set].Get(), motion_state_[set]);
        if (slot.warp & vr::NamesApart) take(shared_names_[selected].Get(), names_[set].Get(), names_state_[set]);
    }
    have_ui_ = slot.has_ui && latest_ui_;
    if (have_ui_) {
        barrier(list, shared_ui_[selected].Get(), D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_COPY_SOURCE);
        barrier(list, latest_ui_.Get(), ui_state_, D3D12_RESOURCE_STATE_COPY_DEST);
        list->CopyResource(latest_ui_.Get(), shared_ui_[selected].Get());
        barrier(list, shared_ui_[selected].Get(), D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_COMMON);
        barrier(list, latest_ui_.Get(), D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_COPY_SOURCE);
        ui_state_ = D3D12_RESOURCE_STATE_COPY_SOURCE;
    }
    execute(command); held_[selected] = true;
    std::memcpy(&frames_[set], &slot, sizeof frames_[set]);
    if (!pictures) frames_[set].warp = 0;
    have_previous_ = have_frame_; current_ = set;
    have_frame_ = true; consumed_slot_ = selected; ++copied;
}

void write_png(const std::wstring &path, const uint8_t *pixels, UINT width, UINT height, UINT pitch, bool bgra) {
    ComPtr<IWICImagingFactory> factory; ComPtr<IWICStream> stream; ComPtr<IWICBitmapEncoder> encoder;
    ComPtr<IWICBitmapFrameEncode> frame; ComPtr<IPropertyBag2> props;
    check(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory)), "WIC factory");
    check(factory->CreateStream(&stream), "PNG stream"); check(stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE), "PNG file");
    check(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder), "PNG encoder");
    check(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache), "PNG initialize");
    check(encoder->CreateNewFrame(&frame, &props), "PNG frame"); check(frame->Initialize(props.Get()), "PNG frame initialize");
    check(frame->SetSize(width, height), "PNG size");
    WICPixelFormatGUID format = bgra ? GUID_WICPixelFormat32bppBGRA : GUID_WICPixelFormat32bppRGBA;
    check(frame->SetPixelFormat(&format), "PNG format");
    check(frame->WritePixels(height, pitch, pitch * height, const_cast<BYTE *>(pixels)), "PNG pixels");
    check(frame->Commit(), "PNG frame commit"); check(encoder->Commit(), "PNG commit");
}
void Gpu::capture(const std::wstring &prefix, int set) {
    if (!have_frame_) throw std::runtime_error("capture requested without a received eye image");
    const unsigned chosen = set < 0 ? current_ : unsigned(set) & 1;
    const auto &frame_ = frames_[chosen];
    const auto &latest_ = colour_[chosen];
    std::printf("capture frame=%u slot=%d producer_generation=%u ready=%llu space=%u UI=%u\n",
        frame_.frame_id, consumed_slot_, producer_.generation, frame_.ready_value, frame_.space_generation, unsigned(have_ui_));
    const auto desc = latest_->GetDesc();
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT layouts[3]{}; UINT64 total = 0;
    device_->GetCopyableFootprints(&desc, 0, 2, 0, layouts, nullptr, nullptr, &total);
    const UINT images = have_ui_ ? 3u : 2u;
    if (have_ui_) {
        const auto ui_desc = latest_ui_->GetDesc(); UINT64 bytes = 0;
        device_->GetCopyableFootprints(&ui_desc, 0, 1, 0, layouts + 2, nullptr, nullptr, &bytes);
        const UINT64 offset = (total + D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT - 1) & ~(UINT64(D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT) - 1);
        layouts[2].Offset += offset; total = offset + bytes;
    }
    D3D12_RESOURCE_DESC buffer{}; buffer.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER; buffer.Width = total;
    buffer.Height = 1; buffer.DepthOrArraySize = buffer.MipLevels = 1; buffer.SampleDesc.Count = 1; buffer.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    D3D12_HEAP_PROPERTIES heap{}; heap.Type = D3D12_HEAP_TYPE_READBACK;
    ComPtr<ID3D12Resource> readback;
    check(device_->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &buffer, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&readback)), "capture readback");
    Command command; begin(command);
    for (UINT eye = 0; eye < images; ++eye) {
        D3D12_TEXTURE_COPY_LOCATION dst{}; dst.pResource = readback.Get(); dst.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT; dst.PlacedFootprint = layouts[eye];
        D3D12_TEXTURE_COPY_LOCATION src{}; src.pResource = eye < 2 ? latest_.Get() : latest_ui_.Get(); src.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX; src.SubresourceIndex = eye < 2 ? eye : 0;
        command.list->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
    }
    execute(command); wait(command.done);
    void *mapped = nullptr; const D3D12_RANGE range{0, static_cast<SIZE_T>(total)};
    check(readback->Map(0, &range, &mapped), "capture map");
    const wchar_t *names[]{L"-left.png", L"-right.png", L"-ui.png"};
    for (UINT eye = 0; eye < images; ++eye) {
        const auto &footprint = layouts[eye].Footprint;
        write_png(prefix + names[eye], static_cast<uint8_t *>(mapped) + layouts[eye].Offset,
            footprint.Width, footprint.Height, footprint.RowPitch,
            footprint.Format == DXGI_FORMAT_B8G8R8A8_UNORM || footprint.Format == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB);
    }
    const D3D12_RANGE none{}; readback->Unmap(0, &none);
}
}
