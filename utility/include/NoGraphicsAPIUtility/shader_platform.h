#pragma once

#if defined(__SLANG__)

#if defined(NGA_VULKAN)

// Push data holds the root structure directly. C layout keeps every field at its C++ offset.
#define NGA_ROOT(type, name) [[vk::push_constant]] ConstantBuffer<type> name

#define GPU_PTR(T) T*

#elif defined(NGA_D3D12)

#ifdef NGA_D3D12_TABLES
ByteAddressBuffer nga_uploads[] : register(t0, space0);
RWByteAddressBuffer nga_buffers[] : register(u0, space0);
#define NGA_RW_BUFFER nga_buffers
#define NGA_ROOT_VECTORS 15
#else
#define NGA_RW_BUFFER ResourceDescriptorHeap
#define NGA_ROOT_VECTORS 16
#endif

// Root constants arrive as raw words because HLSL constant-buffer packing places matrices and
// vectors at different offsets than C. Unpacking the words keeps one root ABI across backends.
#define NGA_ROOT(type, name)                                                                                                                                   \
    cbuffer NgaRootConstants : register(b0)                                                                                                                    \
    {                                                                                                                                                          \
        uint4 nga_root_words[NGA_ROOT_VECTORS];                                                                                                                              \
    }                                                                                                                                                          \
    property type name                                                                                                                                         \
    {                                                                                                                                                          \
        get                                                                                                                                                    \
        {                                                                                                                                                      \
            return reinterpret<type>(nga_root_words);                                                                                                          \
        }                                                                                                                                                      \
    }

// Encoded address: [63] upload flag for descriptor tables, [62:40] one-based heap id, [39:0] byte offset.
// Each heap reserves an adjacent descriptor pair above the application descriptors:
// the first is its ByteAddressBuffer SRV, the second its RWByteAddressBuffer UAV.
// The backend places those descriptors at the same index this arithmetic produces.
static const uint nga_internal_descriptor_base = 32768;

struct GpuPtr<T, let heapKind : int = 0>
{
#ifdef NGA_D3D12_TABLES
    uint2 address;

    uint descriptor_index()
    {
        return nga_internal_descriptor_base + (((address.y & 0x7fffffffu) >> 8) - 1) * 2;
    }
    uint byte_offset()
    {
        return address.x;
    }

    U read<U>(uint offset)
    {
        uint slot = descriptor_index();
        if (heapKind == 1)
        {
            return nga_uploads[slot].Load<U>(offset);
        }
        if (heapKind == 2)
        {
            return nga_buffers[slot + 1].Load<U>(offset);
        }
        if ((address.y & 0x80000000u) != 0)
        {
            return nga_uploads[NonUniformResourceIndex(slot)].Load<U>(offset);
        }
        return nga_buffers[NonUniformResourceIndex(slot + 1)].Load<U>(offset);
    }
#else
    uint64_t address;

    uint descriptor_index()
    {
        return nga_internal_descriptor_base + (uint(address >> 40) - 1) * 2;
    }
    uint byte_offset()
    {
        return uint(address & 0xffffffffffull);
    }

    U read<U>(uint offset)
    {
        ByteAddressBuffer buffer = ResourceDescriptorHeap[NonUniformResourceIndex(descriptor_index())];
        return buffer.Load<U>(offset);
    }
#endif

    uint load_word(uint offset)
    {
        return read<uint>(byte_offset() + offset);
    }
    void store_word(uint offset, uint value)
    {
        RWByteAddressBuffer buffer = NGA_RW_BUFFER[NonUniformResourceIndex(descriptor_index() + 1)];
        buffer.Store<uint>(byte_offset() + offset, value);
    }
    void add_word(uint offset, uint value)
    {
        RWByteAddressBuffer buffer = NGA_RW_BUFFER[NonUniformResourceIndex(descriptor_index() + 1)];
        buffer.InterlockedAdd(byte_offset() + offset, value);
    }

    __subscript(uint index)->T
    {
        get
        {
            return read<T>(byte_offset() + index * uint(sizeof(T)));
        }
        [nonmutating] set {
            RWByteAddressBuffer buffer = NGA_RW_BUFFER[NonUniformResourceIndex(descriptor_index() + 1)];
            buffer.Store<T>(byte_offset() + index * uint(sizeof(T)), newValue);
        }
    }
}

#define GPU_PTR(T) GpuPtr<T>

#else

#error NoGraphicsAPI shader backend not defined

#endif

#else

#define GPU_PTR(T) T*

#endif

// Use only when the heap is uniform across a wave and its memory type is known.
#ifdef NGA_D3D12_TABLES
#define GPU_UPLOAD_PTR(T) GpuPtr<T, 1>
#define GPU_LOCAL_PTR(T) GpuPtr<T, 2>
#else
#define GPU_UPLOAD_PTR(T) GPU_PTR(T)
#define GPU_LOCAL_PTR(T) GPU_PTR(T)
#endif
