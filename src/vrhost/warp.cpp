#include "warp.hpp"
#include <d3dcompiler.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <stdexcept>

namespace xi12::vrhost {
namespace {
constexpr char shader[] = R"(
cbuffer C : register(b0) {
    float4 sizes;        // the depth and motion's width and height, the pictures' width and height
    float4 projection;   // _11, _22, _31, _32
    float4 depth_map;    // _43, _34 * _33, _34, the world motion's step
    float4 to_shown[3];  // the eye's view space (game units) to the shown pose's
    float4 to_before[3]; // ... and to the frame before's
    float4 misc;         // the eye (slice), the sky's distance, the variant (check: 1 without the nearest surface),
                         // the names laid over (the warp), or the variant's sum (the check)
};
Texture2DArray<float4> colour : register(t0);
Texture2DArray<float> depth : register(t1);
Texture2DArray<float2> motion : register(t2);
Texture2DArray<float4> names : register(t3);   // the eyes' names, apart (premultiplied)
SamplerState lin : register(s0);

float4 vs_full(uint id : SV_VertexID) : SV_Position {
    const float2 p = float2((id << 1) & 2, id & 2);
    return float4(p * float2(2, -2) + float2(-1, 1), 0, 1);
}
// The point at `a` (pixels of the depth, y down) at depth `d`, in the eye's view space; the sky (depth 1) far away.
float3 view_at(float2 a, float d) {
    const float2 ndc = float2(2 * a.x / sizes.x - 1, 1 - 2 * a.y / sizes.y);
    const float w = d < 1 ? depth_map.x / (d - depth_map.y) : misc.y;
    const float z = depth_map.z * w;
    return float3((ndc.x * w - z * projection.z) / projection.x, (ndc.y * w - z * projection.w) / projection.y, z);
}
float3 moved(float4 m0, float4 m1, float4 m2, float3 v) { const float4 p = float4(v, 1); return float3(dot(m0, p), dot(m1, p), dot(m2, p)); }
// Where a view-space point is seen, in pixels of the depth; false behind the eye.
bool pixel_of(float3 v, out float2 at) {
    const float w = v.z * depth_map.z;
    const float2 ndc = float2(v.x * projection.x + v.z * projection.z, v.y * projection.y + v.z * projection.w) / max(w, 1e-4);
    at = float2((ndc.x + 1) * 0.5 * sizes.x, (1 - ndc.y) * 0.5 * sizes.y);
    return w > 1e-4;
}
// Where the point at `a` is shown, and how far away it is. Each place moves as the nearest surface around it (of its
// own and its four neighbours' depths): an outline's blended pixels, part character and part what is behind it, travel
// with the character, not as a fringe left between the two.
float2 shown_at(float2 a, out float distance) {
    const int2 last = int2(sizes.xy) - 1;
    const int2 at = clamp(int2(a), int2(0, 0), last);
    int2 t = at;
    float d = depth.Load(int4(t, misc.x, 0));
    [unroll] for (int k = 0; k < 4 && misc.z < 0.5; ++k) {
        const int2 n = clamp(at + int2(k == 0 ? -1 : k == 1 ? 1 : 0, k == 2 ? -1 : k == 3 ? 1 : 0), int2(0, 0), last);
        const float e = depth.Load(int4(n, misc.x, 0));
        if (e < d) { d = e; t = n; }
    }
    const float3 v = view_at(a, d);
    distance = d < 1 ? abs(v.z) : misc.y;
    float2 to;
    if (!pixel_of(moved(to_shown[0], to_shown[1], to_shown[2], v), to)) return a;
    float2 head;   // the motion the head's own move gave the point; the rest is the world's, carried on by the step
    if (depth_map.w != 0 && pixel_of(moved(to_before[0], to_before[1], to_before[2], v), head))
        to -= depth_map.w * (motion.Load(int4(t, misc.x, 0)) - (head - a));
    return to;
}
// Catmull-Rom from five bilinear reads: sharp, and the picture itself where nothing moved.
float3 sharp(float2 uv) {
    const float2 size = sizes.zw, p = uv * size, c = floor(p - 0.5) + 0.5, f = p - c;
    const float2 w0 = f * (-0.5 + f * (1 - 0.5 * f)), w1 = 1 + f * f * (-2.5 + 1.5 * f);
    const float2 w2 = f * (0.5 + f * (2 - 1.5 * f)), w3 = f * f * (-0.5 + 0.5 * f);
    const float2 w12 = w1 + w2, t0 = (c - 1) / size, t3 = (c + 2) / size, t12 = (c + w2 / w12) / size;
    const float e = misc.x;
    float3 r = colour.SampleLevel(lin, float3(t12.x, t0.y, e), 0).rgb * (w12.x * w0.y)
             + colour.SampleLevel(lin, float3(t0.x, t12.y, e), 0).rgb * (w0.x * w12.y)
             + colour.SampleLevel(lin, float3(t12.x, t12.y, e), 0).rgb * (w12.x * w12.y)
             + colour.SampleLevel(lin, float3(t3.x, t12.y, e), 0).rgb * (w3.x * w12.y)
             + colour.SampleLevel(lin, float3(t12.x, t3.y, e), 0).rgb * (w12.x * w3.y);
    return saturate(r / (w12.x * w0.y + w0.x * w12.y + w12.x * w12.y + w3.x * w12.y + w12.x * w3.y));
}
float4 ps_warp(float4 pos : SV_Position) : SV_Target {
    const float2 target = pos.xy * sizes.xy / sizes.zw;   // this pixel, in pixels of the depth
    float2 a = target, best = target, prev = target, last = target;
    float error = 1e30, far_prev = 0, far_last = 0;
    [unroll] for (int k = 0; k < 4; ++k) {   // the point shown here: shown_at(a) == target
        float distance;
        const float2 miss = target - shown_at(a, distance);
        const float e = dot(miss, miss);
        if (e < error) { error = e; best = a; }
        prev = last; far_prev = far_last; last = a; far_last = distance;
        a += miss;
    }
    // None lands here (uncovered by something that moved): the farther of the last two steps, the surface behind.
    if (error > 1) best = far_last >= far_prev ? last : prev;
    float3 c = sharp(best / sizes.xy);
    if (misc.w > 0.5) {   // the names over it, moved with the head's turn alone (each is still where the frame showed it)
        const float2 ndc = float2(2 * pos.x / sizes.z - 1, 1 - 2 * pos.y / sizes.w);
        const float z = depth_map.z;
        const float3 dir = float3((ndc.x - z * projection.z) / projection.x, (ndc.y - z * projection.w) / projection.y, z);
        float2 at;   // (the turn's transpose: the shown pose's view back into the frame's eye)
        if (pixel_of(to_shown[0].xyz * dir.x + to_shown[1].xyz * dir.y + to_shown[2].xyz * dir.z, at)) {
            const float4 n = names.SampleLevel(lin, float3(at / sizes.xy, misc.x), 0);
            c = c * (1 - n.a) + n.rgb;
        }
    }
    return float4(c, 1);
}

Texture2DArray<float4> warped : register(t0);
Texture2DArray<float4> newest : register(t1);
Texture2DArray<float4> before : register(t2);
RWByteAddressBuffer sums : register(u0);
groupshared uint shared_w[64], shared_p[64], shared_n[64];
[numthreads(8, 8, 1)]
void cs_check(uint3 id : SV_DispatchThreadID, uint index : SV_GroupIndex) {
    const int2 p = int2(id.xy) * 4 + 2, size = int2(sizes.zw), edge = int2(sizes.zw * 0.08);
    uint w = 0, q = 0, n = 0;
    if (all(p >= edge) && all(p < size - edge)) {
        const int4 at = int4(p, misc.x, 0);
        const float3 now = newest.Load(at).rgb;
        w = uint(dot(abs(warped.Load(at).rgb - now), 255.0 * 8 / 3) + 0.5);
        q = uint(dot(abs(before.Load(at).rgb - now), 255.0 * 8 / 3) + 0.5);
        n = 1;
    }
    shared_w[index] = w; shared_p[index] = q; shared_n[index] = n;
    GroupMemoryBarrierWithGroupSync();
    for (uint s = 32; s > 0; s >>= 1) {
        if (index < s) { shared_w[index] += shared_w[index + s]; shared_p[index] += shared_p[index + s]; shared_n[index] += shared_n[index + s]; }
        GroupMemoryBarrierWithGroupSync();
    }
    if (index == 0) {
        const uint base = uint(misc.x) * 16;
        if (misc.w > 0.5) sums.InterlockedAdd(base + 12, shared_w[0]);   // (the variant's)
        else {
            sums.InterlockedAdd(base, shared_w[0]);
            sums.InterlockedAdd(base + 4, shared_p[0]);
            sums.InterlockedAdd(base + 8, shared_n[0]);
        }
    }
}
)";
ComPtr<ID3DBlob> compile(const char *entry, const char *target) {
    ComPtr<ID3DBlob> code, errors;
    const HRESULT hr = D3DCompile(shader, sizeof shader - 1, "warp.hlsl", nullptr, nullptr, entry, target,
        D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &errors);
    if (FAILED(hr)) {
        if (errors) std::fprintf(stderr, "warp shader %s: %s\n", entry, static_cast<const char *>(errors->GetBufferPointer()));
        check(hr, "warp shader compile");
    }
    return code;
}
// A pose's turn as a matrix (column vectors: room = R * eye + position).
void turn(const vr::Pose &p, float (&r)[3][3]) {
    const float x = p.x, y = p.y, z = p.z, w = p.w;
    r[0][0] = 1 - 2 * (y * y + z * z); r[0][1] = 2 * (x * y - z * w);     r[0][2] = 2 * (x * z + y * w);
    r[1][0] = 2 * (x * y + z * w);     r[1][1] = 1 - 2 * (x * x + z * z); r[1][2] = 2 * (y * z - x * w);
    r[2][0] = 2 * (x * z - y * w);     r[2][1] = 2 * (y * z + x * w);     r[2][2] = 1 - 2 * (x * x + y * y);
}
// From one pose's view space to another's, both in game units (`flip`: the game's view looks along +z, so z is mirrored
// on both sides, as XIris mirrors the pose).
void between(const vr::Pose &from, const vr::Pose &to, float units_per_metre, bool flip, float (&m)[3][4]) {
    float a[3][3], b[3][3];
    turn(from, a); turn(to, b);
    const float d[3]{from.px - to.px, from.py - to.py, from.pz - to.pz};
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) {
            float s = 0;
            for (int k = 0; k < 3; ++k) s += b[k][i] * a[k][j];   // (b transposed) times a
            m[i][j] = s;
        }
        m[i][3] = units_per_metre * (b[0][i] * d[0] + b[1][i] * d[1] + b[2][i] * d[2]);
    }
    if (flip) for (int i = 0; i < 3; ++i) for (int j = 0; j < 4; ++j) if ((i == 2) != (j == 2) && j < 3) m[i][j] = -m[i][j];
    if (flip) m[2][3] = -m[2][3];
}
}

void Warp::initialize(Gpu &gpu, uint32_t width, uint32_t height, DXGI_FORMAT format) {
    auto *device = gpu.device();
    width_ = width; height_ = height;
    D3D12_DESCRIPTOR_RANGE srvs{D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 4, 0, 0, 0};
    D3D12_DESCRIPTOR_RANGE uav{D3D12_DESCRIPTOR_RANGE_TYPE_UAV, 1, 0, 0, 0};
    D3D12_ROOT_PARAMETER params[3]{};
    params[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS; params[0].Constants = {0, 0, sizeof(Constants) / 4};
    params[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE; params[1].DescriptorTable = {1, &srvs};
    params[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE; params[2].DescriptorTable = {1, &uav};
    D3D12_STATIC_SAMPLER_DESC sampler{};
    sampler.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
    sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    sampler.MaxLOD = D3D12_FLOAT32_MAX; sampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
    D3D12_ROOT_SIGNATURE_DESC desc{3, params, 1, &sampler, D3D12_ROOT_SIGNATURE_FLAG_NONE};
    ComPtr<ID3DBlob> blob, errors;
    check(D3D12SerializeRootSignature(&desc, D3D_ROOT_SIGNATURE_VERSION_1, &blob, &errors), "warp root signature");
    check(device->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&root_)), "warp root signature");
    const auto vs = compile("vs_full", "vs_5_0"), ps = compile("ps_warp", "ps_5_0"), cs = compile("cs_check", "cs_5_0");
    D3D12_GRAPHICS_PIPELINE_STATE_DESC g{};
    g.pRootSignature = root_.Get();
    g.VS = {vs->GetBufferPointer(), vs->GetBufferSize()}; g.PS = {ps->GetBufferPointer(), ps->GetBufferSize()};
    g.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    g.SampleMask = UINT_MAX;
    g.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID; g.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    g.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    g.NumRenderTargets = 1; g.RTVFormats[0] = format; g.SampleDesc.Count = 1;
    check(device->CreateGraphicsPipelineState(&g, IID_PPV_ARGS(&pso_)), "warp pipeline");
    D3D12_COMPUTE_PIPELINE_STATE_DESC c{};
    c.pRootSignature = root_.Get(); c.CS = {cs->GetBufferPointer(), cs->GetBufferSize()};
    check(device->CreateComputePipelineState(&c, IID_PPV_ARGS(&check_pso_)), "warp check pipeline");

    D3D12_DESCRIPTOR_HEAP_DESC h{D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, 18, D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE, 0};
    check(device->CreateDescriptorHeap(&h, IID_PPV_ARGS(&heap_)), "warp views");
    h = {D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 2, D3D12_DESCRIPTOR_HEAP_FLAG_NONE, 0};
    check(device->CreateDescriptorHeap(&h, IID_PPV_ARGS(&rtv_)), "warp targets");
    increment_ = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);

    D3D12_RESOURCE_DESC t{};
    t.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; t.Width = width; t.Height = height; t.DepthOrArraySize = 2; t.MipLevels = 1;
    t.Format = format; t.SampleDesc.Count = 1; t.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
    D3D12_HEAP_PROPERTIES heap{}; heap.Type = D3D12_HEAP_TYPE_DEFAULT;
    check(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &t, readable, nullptr, IID_PPV_ARGS(&output_)), "warp pictures");
    output_state_ = readable;
    for (UINT i = 0; i < 2; ++i) {
        D3D12_RENDER_TARGET_VIEW_DESC r{};
        r.Format = format; r.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2DARRAY;
        r.Texture2DArray.FirstArraySlice = i; r.Texture2DArray.ArraySize = 1;
        auto at = rtv_->GetCPUDescriptorHandleForHeapStart();
        at.ptr += SIZE_T(i) * device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
        device->CreateRenderTargetView(output_.Get(), &r, at);
    }
    D3D12_RESOURCE_DESC b{};
    b.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER; b.Width = 256; b.Height = b.DepthOrArraySize = b.MipLevels = 1;
    b.SampleDesc.Count = 1; b.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR; b.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
    check(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &b, D3D12_RESOURCE_STATE_COMMON, nullptr, IID_PPV_ARGS(&sums_)), "warp check sums");   // (a buffer: COMMON, taken as a copy target by the first copy)
    b.Flags = D3D12_RESOURCE_FLAG_NONE;
    D3D12_HEAP_PROPERTIES upload{}; upload.Type = D3D12_HEAP_TYPE_UPLOAD;
    check(device->CreateCommittedResource(&upload, D3D12_HEAP_FLAG_NONE, &b, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&zeros_)), "warp zeros");
    void *z = nullptr; check(zeros_->Map(0, nullptr, &z), "warp zeros"); std::memset(z, 0, 256); zeros_->Unmap(0, nullptr);
    D3D12_HEAP_PROPERTIES back{}; back.Type = D3D12_HEAP_TYPE_READBACK;
    for (auto &p : pending_)
        check(device->CreateCommittedResource(&back, D3D12_HEAP_FLAG_NONE, &b, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&p.readback)), "warp readback");
    D3D12_QUERY_HEAP_DESC q{D3D12_QUERY_HEAP_TYPE_TIMESTAMP, ring * 2, 0};
    check(device->CreateQueryHeap(&q, IID_PPV_ARGS(&times_)), "warp timer");
    UINT64 frequency = 0; check(gpu.queue()->GetTimestampFrequency(&frequency), "GPU timer frequency");
    tick_ms_ = 1000.0 / double(frequency);
    serial_ = 0;
}

void Warp::views(Gpu &gpu) {
    if (serial_ == gpu.sets_serial) return;
    serial_ = gpu.sets_serial;
    auto *device = gpu.device();
    const auto at = [&](UINT i) { auto h = heap_->GetCPUDescriptorHandleForHeapStart(); h.ptr += SIZE_T(i) * increment_; return h; };
    const auto srv = [&](ID3D12Resource *r, DXGI_FORMAT format, UINT slot) {
        D3D12_SHADER_RESOURCE_VIEW_DESC v{};
        v.Format = r ? r->GetDesc().Format : format; v.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2DARRAY;
        v.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        v.Texture2DArray.MipLevels = 1; v.Texture2DArray.ArraySize = 2;
        device->CreateShaderResourceView(r, &v, at(slot));
    };
    const DXGI_FORMAT colour = output_->GetDesc().Format;
    // Each set's colour, depth, motion and names (4 s); the check's for each set newest (8 + 5 s: the warped pair, the
    // newest, the one before, none, and the sums).
    for (unsigned s = 0; s < 2; ++s) {
        srv(gpu.colour(s), colour, 4 * s);
        srv(gpu.depth(s), DXGI_FORMAT_R32_FLOAT, 4 * s + 1);
        srv(gpu.motion(s), DXGI_FORMAT_R16G16_FLOAT, 4 * s + 2);
        srv(gpu.names(s), colour, 4 * s + 3);
        srv(output_.Get(), colour, 8 + 5 * s);
        srv(gpu.colour(s), colour, 9 + 5 * s);
        srv(gpu.colour(s ^ 1), colour, 10 + 5 * s);
        srv(nullptr, colour, 11 + 5 * s);
        D3D12_UNORDERED_ACCESS_VIEW_DESC u{};
        u.Format = DXGI_FORMAT_R32_TYPELESS; u.ViewDimension = D3D12_UAV_DIMENSION_BUFFER;
        u.Buffer.NumElements = 64; u.Buffer.Flags = D3D12_BUFFER_UAV_FLAG_RAW;
        device->CreateUnorderedAccessView(sums_.Get(), nullptr, &u, at(12 + 5 * s));
    }
}

bool Warp::eye_constants(const vr::FrameSlot &f, unsigned eye, const vr::Pose &to, float step, float units_per_metre, Constants &c) const {
    const float *p = f.projection[eye];
    for (int i = 0; i < 7; ++i) if (!std::isfinite(p[i])) return false;
    if (p[0] == 0 || p[1] == 0 || p[5] == 0 || p[6] == 0 || !std::isfinite(step) || !(units_per_metre > 0)) return false;
    const auto &d = gpu_size_;
    c = {};
    c.sizes[0] = float(d[0]); c.sizes[1] = float(d[1]); c.sizes[2] = float(width_); c.sizes[3] = float(height_);
    c.projection[0] = p[0]; c.projection[1] = p[1]; c.projection[2] = p[2]; c.projection[3] = p[3];
    c.depth_map[0] = p[6]; c.depth_map[1] = p[5] * p[4]; c.depth_map[2] = p[5];
    c.depth_map[3] = (f.warp & (eye ? vr::RightMotion : vr::LeftMotion)) ? step : 0.f;
    const bool flip = p[5] > 0;
    between(f.eyes[eye].pose, to, units_per_metre, flip, c.to_shown);
    between(f.eyes[eye].pose, f.previous[eye], units_per_metre, flip, c.to_before);
    c.misc[0] = float(eye); c.misc[1] = 100000.f;
    return true;
}

void Warp::record(Gpu &gpu, ID3D12GraphicsCommandList *list, unsigned set, const vr::Eye (&to)[2], float step, float units_per_metre, float variant, bool names) {
    const auto &f = gpu.frame(set);
    Constants c[2]{};
    bool ok[2];
    for (unsigned e = 0; e < 2; ++e) { ok[e] = eye_constants(f, e, to[e].pose, step, units_per_metre, c[e]); c[e].misc[2] = variant; }
    barrier(list, output_.Get(), output_state_, D3D12_RESOURCE_STATE_RENDER_TARGET);
    output_state_ = D3D12_RESOURCE_STATE_RENDER_TARGET;
    ID3D12DescriptorHeap *heaps[] = {heap_.Get()};
    list->SetDescriptorHeaps(1, heaps);
    list->SetGraphicsRootSignature(root_.Get());
    list->SetPipelineState(pso_.Get());
    auto table = heap_->GetGPUDescriptorHandleForHeapStart(); table.ptr += UINT64(4 * set) * increment_;
    list->SetGraphicsRootDescriptorTable(1, table);
    const D3D12_VIEWPORT viewport{0, 0, float(width_), float(height_), 0, 1};
    const D3D12_RECT scissor{0, 0, LONG(width_), LONG(height_)};
    list->RSSetViewports(1, &viewport); list->RSSetScissorRects(1, &scissor);
    list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    for (unsigned e = 0; e < 2; ++e) {
        if (!ok[e]) {   // (no usable projection: the picture unmoved, an identity with a plain projection)
            c[e] = {};
            between(f.eyes[e].pose, f.eyes[e].pose, 1, false, c[e].to_shown);
            std::memcpy(c[e].to_before, c[e].to_shown, sizeof c[e].to_before);
            c[e].projection[0] = c[e].projection[1] = 1; c[e].depth_map[0] = 1; c[e].depth_map[2] = -1;
            c[e].sizes[0] = float(gpu_size_[0]); c[e].sizes[1] = float(gpu_size_[1]); c[e].sizes[2] = float(width_); c[e].sizes[3] = float(height_);
            c[e].misc[0] = float(e); c[e].misc[1] = 100000.f;
        }
        c[e].misc[3] = names && (f.warp & vr::NamesApart) ? 1.f : 0.f;
        auto target = rtv_->GetCPUDescriptorHandleForHeapStart();
        target.ptr += SIZE_T(e) * gpu.device()->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
        list->OMSetRenderTargets(1, &target, FALSE, nullptr);
        list->SetGraphicsRoot32BitConstants(0, sizeof(Constants) / 4, &c[e], 0);
        list->DrawInstanced(3, 1, 0, 0);
    }
    barrier(list, output_.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, readable);
    output_state_ = readable;
}

void Warp::draw(Gpu &gpu, unsigned set, const vr::Eye (&to)[2], float step, float units_per_metre) {
    views(gpu);
    const auto d = gpu.depth(set)->GetDesc(); gpu_size_[0] = uint32_t(d.Width); gpu_size_[1] = d.Height;
    const unsigned slot = next_++ % ring;
    auto &command = commands_[slot];
    gpu.begin(command);
    collect(gpu);
    auto *list = command.list.Get();
    list->EndQuery(times_.Get(), D3D12_QUERY_TYPE_TIMESTAMP, slot * 2);
    record(gpu, list, set, to, step, units_per_metre, 0, true);
    list->EndQuery(times_.Get(), D3D12_QUERY_TYPE_TIMESTAMP, slot * 2 + 1);
    list->ResolveQueryData(times_.Get(), D3D12_QUERY_TYPE_TIMESTAMP, slot * 2, 2, pending_[slot].readback.Get(), 0);
    gpu.execute(command);
    pending_[slot].done = command.done; pending_[slot].timed = true;
    ++draws;
}

bool Warp::self_check(Gpu &gpu, float units_per_metre) {
    const unsigned now = gpu.current(), was = now ^ 1;
    if (!gpu.have_previous() || !gpu.warp_pictures(now) || !gpu.warp_pictures(was)) return false;
    const auto &n = gpu.frame(now), &m = gpu.frame(was);
    const double step = double(m.render_qpc - m.previous_qpc);
    if (n.previous_qpc != m.render_qpc || !(step > 0) || !m.previous_qpc) return false;   // (only a frame and the one right after it)
    views(gpu);
    const auto d = gpu.depth(was)->GetDesc(); gpu_size_[0] = uint32_t(d.Width); gpu_size_[1] = d.Height;
    const unsigned slot = next_++ % ring;
    auto &command = commands_[slot];
    gpu.begin(command);
    collect(gpu);
    auto *list = command.list.Get();
    const vr::Eye to[2]{n.eyes[0], n.eyes[1]};
    const float frames = float(double(n.render_qpc - m.render_qpc) / step);
    barrier(list, sums_.Get(), D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_COPY_DEST);
    list->CopyBufferRegion(sums_.Get(), 0, zeros_.Get(), 0, 256);
    barrier(list, sums_.Get(), D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    // The variant first (its difference summed apart: a paired comparison on the same frames), then spacewarp as it is,
    // which stays in the pictures (capture).
    for (const float variant : {1.f, 0.f}) {
        record(gpu, list, was, to, frames, units_per_metre, variant);
        list->SetComputeRootSignature(root_.Get());
        list->SetPipelineState(check_pso_.Get());
        auto table = heap_->GetGPUDescriptorHandleForHeapStart(); table.ptr += UINT64(8 + 5 * now) * increment_;
        list->SetComputeRootDescriptorTable(1, table);
        table.ptr += UINT64(4) * increment_;
        list->SetComputeRootDescriptorTable(2, table);
        for (unsigned e = 0; e < 2; ++e) {
            Constants c{};
            c.sizes[2] = float(width_); c.sizes[3] = float(height_); c.misc[0] = float(e); c.misc[3] = variant;
            list->SetComputeRoot32BitConstants(0, sizeof(Constants) / 4, &c, 0);
            list->Dispatch((width_ / 4 + 7) / 8, (height_ / 4 + 7) / 8, 1);
        }
    }
    barrier(list, sums_.Get(), D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_COPY_SOURCE);
    list->CopyBufferRegion(pending_[slot].readback.Get(), 64, sums_.Get(), 0, 32);
    barrier(list, sums_.Get(), D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_COPY_DEST);
    gpu.execute(command);
    pending_[slot].done = command.done; pending_[slot].checked = true;
    ++checks;
    return true;
}

void Warp::collect(Gpu &gpu) {
    const uint64_t done = gpu.completed();
    for (auto &p : pending_) {
        if ((!p.timed && !p.checked) || p.done > done) continue;
        const D3D12_RANGE range{0, 96};
        uint8_t *data = nullptr;
        if (SUCCEEDED(p.readback->Map(0, &range, reinterpret_cast<void **>(&data)))) {
            if (p.timed) {
                uint64_t t[2]; std::memcpy(t, data, sizeof t);
                if (t[1] > t[0]) times_ms_.push_back(float(double(t[1] - t[0]) * tick_ms_));
            }
            if (p.checked) {
                uint32_t s[8]; std::memcpy(s, data + 64, sizeof s);
                for (unsigned e = 0; e < 2; ++e) if (s[4 * e + 2]) {
                    error_warped_[e] += double(s[4 * e]) / 8 / s[4 * e + 2];
                    error_plain_[e] += double(s[4 * e + 1]) / 8 / s[4 * e + 2];
                    error_variant_[e] += double(s[4 * e + 3]) / 8 / s[4 * e + 2];
                }
                ++error_samples_;
            }
            const D3D12_RANGE none{};
            p.readback->Unmap(0, &none);
        }
        p.timed = p.checked = false;
    }
}

void Warp::report(bool final) {
    if (!times_ms_.empty()) {
        auto sorted = times_ms_;
        std::sort(sorted.begin(), sorted.end());
        double sum = 0; for (float t : sorted) sum += t;
        std::printf("spacewarp%s: %llu warps, GPU %.3f ms mean, %.3f ms at the 95th, %.3f ms most\n", final ? " (end)" : "",
            static_cast<unsigned long long>(draws), sum / sorted.size(), sorted[sorted.size() * 95 / 100], sorted.back());
    }
    if (error_samples_)
        std::printf("spacewarp check over %llu frame pairs: left %.3f warped (%.3f by the variant) against %.3f unwarped, right %.3f (%.3f) against %.3f (mean of 0 to 255)\n",
            static_cast<unsigned long long>(error_samples_), error_warped_[0] / error_samples_, error_variant_[0] / error_samples_, error_plain_[0] / error_samples_,
            error_warped_[1] / error_samples_, error_variant_[1] / error_samples_, error_plain_[1] / error_samples_);
    if (!final) { times_ms_.clear(); for (unsigned e = 0; e < 2; ++e) error_warped_[e] = error_plain_[e] = error_variant_[e] = 0; error_samples_ = 0; }
}

void Warp::capture(Gpu &gpu, const std::wstring &prefix) {
    const auto desc = output_->GetDesc();
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT layouts[2]{}; UINT64 total = 0;
    gpu.device()->GetCopyableFootprints(&desc, 0, 2, 0, layouts, nullptr, nullptr, &total);
    D3D12_RESOURCE_DESC buffer{}; buffer.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER; buffer.Width = total;
    buffer.Height = 1; buffer.DepthOrArraySize = buffer.MipLevels = 1; buffer.SampleDesc.Count = 1; buffer.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    D3D12_HEAP_PROPERTIES heap{}; heap.Type = D3D12_HEAP_TYPE_READBACK;
    ComPtr<ID3D12Resource> readback;
    check(gpu.device()->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &buffer, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&readback)), "warp capture readback");
    Command command; gpu.begin(command);
    for (UINT eye = 0; eye < 2; ++eye) {
        D3D12_TEXTURE_COPY_LOCATION dst{}; dst.pResource = readback.Get(); dst.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT; dst.PlacedFootprint = layouts[eye];
        D3D12_TEXTURE_COPY_LOCATION src{}; src.pResource = output_.Get(); src.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX; src.SubresourceIndex = eye;
        command.list->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
    }
    gpu.execute(command); gpu.wait(command.done);
    void *mapped = nullptr; const D3D12_RANGE range{0, static_cast<SIZE_T>(total)};
    check(readback->Map(0, &range, &mapped), "warp capture map");
    const wchar_t *names[]{L"-warp-left.png", L"-warp-right.png"};
    for (UINT eye = 0; eye < 2; ++eye) {
        const auto &footprint = layouts[eye].Footprint;
        write_png(prefix + names[eye], static_cast<uint8_t *>(mapped) + layouts[eye].Offset, footprint.Width, footprint.Height, footprint.RowPitch,
            footprint.Format == DXGI_FORMAT_B8G8R8A8_UNORM || footprint.Format == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB);
    }
    const D3D12_RANGE none{}; readback->Unmap(0, &none);
}
}
