#version 460
#extension GL_ARB_bindless_texture : require
#extension GL_ARB_shader_ballot : require
#extension GL_ARB_shader_group_vote : require

const int groupSize = 8;
const int chunkSize = 32;
const int perThread = chunkSize / groupSize;
const int threadCount = groupSize * groupSize * groupSize;

layout (local_size_x = groupSize, local_size_y = groupSize, local_size_z = groupSize) in;

uniform int wx;
uniform int wy;
uniform int wz;

layout(std430, binding = 6) buffer Colors {
    uint colors[];
};

layout(std430, binding = 2) buffer VerticesBuffer {
    uint vertices[];
};

layout(std430, binding = 9) buffer MeshletCounter {
    int meshletCounter;
    int chunkBeginning[1024*1024];
    int chunkEnd[1024*1024];
};

layout(std430, binding = 7) buffer AABBBuffer {
    float AABBCorners[];
};

struct Region {
    uvec2 handle;
    uvec2 probeHandle;
    uvec2 fluidHandle;
    uvec2 emissiveHandle;
    uvec2 accelerationHandle;
    int lod;
    int filled;
};

layout(std430, binding = 3) buffer BitHandles {
    Region handles[];
};

const ivec3 faceOffsets[6] = ivec3[6](
    ivec3( 0,  0, -1),
    ivec3( 0,  0,  1),
    ivec3(-1,  0,  0),
    ivec3( 1,  0,  0),
    ivec3( 0,  1,  0),
    ivec3( 0, -1,  0)
);

shared uint sScan[threadCount];
shared int sMin[threadCount * 3];
shared int sMax[threadCount * 3];
shared int sBegin;


uint readVoxelData(ivec3 pos) {
    if (any(lessThan(pos, ivec3(0))) ||
        pos.x >= wx * chunkSize ||
        pos.y >= wy * chunkSize ||
        pos.z >= wz * chunkSize)
        return 0u;   
    ivec3 chunk = pos / chunkSize;
    int index = chunk.y * (wx * wz) + chunk.z * wx + chunk.x;
    int regionLod = handles[index].lod;
    if (regionLod == 3000) return 1u;
    if (regionLod==32) return handles[index].filled;
    uvec2 handle = handles[index].handle;
    if (handle != uvec2(0)) {
        uimage3D fluidMap = uimage3D(handle);
        ivec3 lp = (pos & (chunkSize - 1)) / regionLod;
        uint r = 0u;
        bool pending = true;
        while (anyInvocationARB(pending)) {
            if (pending) {
                uvec2 cur = uvec2(readFirstInvocationARB(handle.x), readFirstInvocationARB(handle.y));
                if (handle == cur) {
                    r = imageLoad(uimage3D(cur), lp).x;
                    pending = false;
                }
            }
        }
        if (r==255 || r==254) return 0;
        return r;
    }
    return 0u;
}
uint PackMetaData(uint mask, uint lod, uint type)
{
    return (mask & 0x3Fu)
         | ((lod  & 0x3Fu) << 6)
         | ((type & 0xFFFFu) << 12);
    //so this is a 32 bit value, which leaves 26 bits for me to cache the data
}

layout(std430, binding = 10) buffer GPUBatch {
    int gpuBatch[1024*1024* 3];
};
void main()
{
    uint tid = gl_LocalInvocationIndex;
    int batchId = int(gl_WorkGroupID.x);

    ivec3 chunk = ivec3(
        gpuBatch[batchId * 3 + 0],
        gpuBatch[batchId * 3 + 1],
        gpuBatch[batchId * 3 + 2]
    );

    int chunkIndex = chunk.y * (wx * wz) + chunk.z * wx + chunk.x;
    int lod = handles[chunkIndex].lod;
    if (lod == 0) {
        if (tid == 0u) {
            chunkBeginning[batchId] = 0;
            chunkEnd[batchId] = 0;
        }
        return;
    }

    for (int c = 0; c < 3; c++) {
        sMin[tid * 3u + uint(c)] = 1 << 30;
        sMax[tid * 3u + uint(c)] = -1;
    }

    ivec3 base = ivec3(gl_LocalInvocationID) * perThread;
    ivec3 chunkOrigin = chunk * chunkSize;

    uint cachePos[perThread * perThread * perThread];
    uint cacheVal[perThread * perThread * perThread];
    uint myCount = 0u;

    for (int x = 0; x < perThread; x += lod) {
        for (int y = 0; y < perThread; y += lod) {
            for (int z = 0; z < perThread; z += lod) {
                ivec3 lp = base + ivec3(x, y, z);
                ivec3 p = chunkOrigin + lp;

                uint value = readVoxelData(p);

                if (value == 0u)
                    continue;

                uint mask = 0u;

                for (int f = 0; f < 6; f++) {
                    ivec3 neighborPos = p + faceOffsets[f] * lod;
                    
                    if (readVoxelData(neighborPos) == 0u) mask |= 1u << f;
                }

                if (mask == 0u) continue;

                cachePos[myCount] =
                    uint(lp.x) |
                    (uint(lp.y) << 5) |
                    (uint(lp.z) << 10) |
                    (mask << 15);

                cacheVal[myCount] = value - 1u;
                myCount++;
            }
        }
    }

    sScan[tid] = myCount;
    barrier();

    for (uint offset = 1u; offset < uint(threadCount); offset <<= 1) {
        uint v = sScan[tid];

        if (tid >= offset)
            v += sScan[tid - offset];

        barrier();
        sScan[tid] = v;
        barrier();
    }

    uint total = sScan[threadCount - 1];

    if (total == 0u) {
        if (tid == 0u) {
            chunkBeginning[batchId] = 0;
            chunkEnd[batchId] = 0;
        }
        return;
    }

    uint exclusive = sScan[tid] - myCount;
    uint meshletCount = (total + 63u) / 64u;

    if (tid == 0u)
        sBegin = atomicAdd(meshletCounter, int(meshletCount));

    barrier();

    int beginningId = sBegin;

    for (uint i = 0u; i < myCount; i++) {
        uint packed = cachePos[i];

        ivec3 lp = ivec3(
            int(packed & 31u),
            int((packed >> 5) & 31u),
            int((packed >> 10) & 31u)
        );

        uint m = (exclusive + i) >> 6;

        atomicMin(sMin[m * 3u], lp.x);
        atomicMin(sMin[m * 3u + 1u], lp.y);
        atomicMin(sMin[m * 3u + 2u], lp.z);

        atomicMax(sMax[m * 3u], lp.x);
        atomicMax(sMax[m * 3u + 1u], lp.y);
        atomicMax(sMax[m * 3u + 2u], lp.z);
    }

    barrier();

    if (tid == 0u) {
        chunkBeginning[batchId] = beginningId * 64;
        chunkEnd[batchId] = (beginningId + int(meshletCount)) * 64;
    }

    if (tid < meshletCount) {
        int aabbBase = (beginningId + int(tid)) * 6;
        AABBCorners[aabbBase] = float(sMin[tid * 3u] + chunkOrigin.x); //should be min
        AABBCorners[aabbBase + 1] = float(sMin[tid * 3u + 1u] + chunkOrigin.y);
        AABBCorners[aabbBase + 2] = float(sMin[tid * 3u + 2u] + chunkOrigin.z);
        AABBCorners[aabbBase + 3] = float(sMax[tid * 3u] + chunkOrigin.x + lod); //should be max
        AABBCorners[aabbBase + 4] = float(sMax[tid * 3u + 1u] + chunkOrigin.y + lod);
        AABBCorners[aabbBase + 5] = float(sMax[tid * 3u + 2u] + chunkOrigin.z + lod);
    }

    uint outBase = uint(beginningId) * 64u;

    for (uint i = 0u; i < myCount; i++) {
        uint packed = cachePos[i];

        ivec3 lp = ivec3(int(packed & 31u),int((packed >> 5) & 31u),int((packed >> 10) & 31u));

        uint mask = (packed >> 15) & 0x3Fu;
        uint idx = exclusive + i;
        uint m = idx >> 6;

        ivec3 minXYZ = ivec3(sMin[m * 3u],sMin[m * 3u + 1u],sMin[m * 3u + 2u]);

        ivec3 local = lp - minXYZ;

        uint packedVertex =
           (uint(local.x) & 0x3FFu) |
            ((uint(local.y) & 0x3FFu) << 10) |
            ((uint(local.z) & 0x3FFu) << 20);

        uint outIndex = outBase + idx;

        colors[outIndex] = PackMetaData(mask, uint(lod), cacheVal[i]);
        vertices[outIndex] = packedVertex;
    }
}