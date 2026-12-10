#version 460
#extension GL_ARB_bindless_texture : require
#extension GL_ARB_shader_ballot : require
#extension GL_ARB_shader_group_vote : require
const int groupSizeX = 8;
const int groupSizeY = 8;
const int groupSizeZ = 8;
layout (local_size_x = (32/groupSizeX), local_size_y = (32/groupSizeY), local_size_z = (32/groupSizeZ)) in;

const int chunkSize = 32;
uniform int waterResolution;
int cellsPerChunk = chunkSize / waterResolution;

layout(std430, binding = 0) buffer GBufferFrame {
    uint frame[];
};
layout(std430, binding = 1) buffer GBufferPos {
    vec3 pos[];
};
layout(std430, binding = 4) buffer GBufferDepth {
    int depth[];
};

layout(std430, binding = 11) buffer FluidSimulationData {
    int containsFluids[];
};


struct Region {
    uvec2 handle;
    uvec2 probeHandle;
    uvec2 fluidHandle;
    uvec2 emissiveHandle;
    uvec2 probeHandleB;
    int lod;
    int filled;
};

layout(std430, binding = 3) buffer BitHandles {
    Region handles[];
};
layout(std430, binding = 10) buffer GPUBatch {
    int gpuBatch[1024*1024];
};

uniform vec3 camForward;
uniform int wx;
uniform int wy;
uniform int wz;
uniform int renderWidth;
uniform int renderHeight;
uniform vec3 camPos;
uniform mat4 matView;
uniform mat4 matProj;
uniform int frameIndex;
uniform vec3 cameraOffset;
uniform int workGroupIDOffset;
uniform float diffusion;
uniform float decay;

bool cellInBounds(ivec3 cellPos) {
    return !(any(lessThan(cellPos, ivec3(0))) ||
             cellPos.x >= wx * cellsPerChunk ||
             cellPos.y >= wy * cellsPerChunk ||
             cellPos.z >= wz * cellsPerChunk);
}

int chunkIndexOfCell(ivec3 cellPos) {
    ivec3 chunk = cellPos / cellsPerChunk;
    return chunk.y * (wx * wz) + chunk.z * wx + chunk.x;
}


uint readSolidData(ivec3 pos) {
    if (any(lessThan(pos, ivec3(0))) ||
        pos.x >= wx * chunkSize ||
        pos.y >= wy * chunkSize ||
        pos.z >= wz * chunkSize)
        return 0u;

    ivec3 chunk = pos / chunkSize;
    int index = chunk.y * (wx * wz) + chunk.z * wx + chunk.x;
    int regionLod = handles[index].lod;

    if (regionLod == 32)
        return uint(handles[index].filled);
    if (regionLod == 0 || regionLod == 3000)
        return 0u;

    uvec2 handle = handles[index].handle;
    if (handle == uvec2(0))
        return 0u;

    ivec3 lp = (pos & (chunkSize - 1)) / regionLod;
    uint r = 0u;
    bool pending = true;
    while (anyInvocationARB(pending)) {
        if (pending) {
            uvec2 cur = uvec2(
                readFirstInvocationARB(handle.x),
                readFirstInvocationARB(handle.y)
            );
            if (handle == cur) {
                r = imageLoad(uimage3D(cur), lp).x;
                pending = false;
            }
        }
    }
    return r;
}

uint readCellSolid(ivec3 cellPos) {
    if (!cellInBounds(cellPos))
        return 1u;
    return readSolidData(cellPos * waterResolution);
}

uint readProbeData(uvec2 handle, ivec3 lp) {
    if (handle == uvec2(0))
        return 0u;

    uint r = 0u;
    bool pending = true;

    while (anyInvocationARB(pending)) {
        if (pending) {
            uvec2 cur = uvec2(
                readFirstInvocationARB(handle.x),
                readFirstInvocationARB(handle.y)
            );

            if (handle == cur) {
                r = imageLoad(uimage3D(cur), lp).x;
                pending = false;
            }
        }
    }

    return r;
}

void writeProbeData(uvec2 handle, ivec3 lp, uint value) {
    if (handle == uvec2(0))
        return;

    bool pending = true;

    while (anyInvocationARB(pending)) {
        if (pending) {
            uvec2 cur = uvec2(
                readFirstInvocationARB(handle.x),
                readFirstInvocationARB(handle.y)
            );

            if (handle == cur) {
                imageStore(uimage3D(cur), lp, uvec4(value, 0, 0, 0));
                pending = false;
            }
        }
    }
}

uint readNeighborProbe(ivec3 chunk, ivec3 lp) {
    if (any(lessThan(chunk, ivec3(0))) ||
        chunk.x >= wx || chunk.y >= wy || chunk.z >= wz)
        return 0u;

    int nid = chunk.y * (wx * wz) + chunk.z * wx + chunk.x;

    return readProbeData(handles[nid].probeHandle, lp);
}
void main() {
    ivec3 chunkPosition = ivec3(
        gpuBatch[gl_WorkGroupID.x * 3 + 0],
        gpuBatch[gl_WorkGroupID.x * 3 + 1],
        gpuBatch[gl_WorkGroupID.x * 3 + 2]
    );

    int index = chunkPosition.y * (wx * wz) +
                chunkPosition.z * wx +
                chunkPosition.x;

    int lod = handles[index].lod;

    if (lod != 1 && lod != 32)
        return;

    uvec2 probeHandle = handles[index].probeHandle;
    uvec2 probeHandleB = handles[index].probeHandleB;
    uvec2 emissiveHandle = handles[index].emissiveHandle;

    if (probeHandleB == uvec2(0))
        return;

    ivec3 threadID = ivec3(gl_LocalInvocationID);

    for (int lx = threadID.x; lx < chunkSize; lx += int(gl_WorkGroupSize.x)) {
        for (int ly = threadID.y; ly < chunkSize; ly += int(gl_WorkGroupSize.y)) {
            for (int lz = threadID.z; lz < chunkSize; lz += int(gl_WorkGroupSize.z)) {

                ivec3 lp = ivec3(lx, ly, lz);

                // Skip solid voxels.
                if (lod == 1) {
                    ivec3 worldPos = chunkPosition * chunkSize + lp;

                    if (readSolidData(worldPos) != 0u) {
                        writeProbeData(probeHandleB, lp, 0u);
                        continue;
                    }
                    
                }

                uint sum = 0u;

                for (int dx = -1; dx <= 1; dx++) {
                    for (int dy = -1; dy <= 1; dy++) {
                        for (int dz = -1; dz <= 1; dz++) {

                            if (dx == 0 && dy == 0 && dz == 0)
                                continue;

                            ivec3 np = lp + ivec3(dx, dy, dz);
                            ivec3 nc = chunkPosition;

                            if (np.x < 0) {
                                nc.x--;
                                np.x += chunkSize;
                            }
                            else if (np.x >= chunkSize) {
                                nc.x++;
                                np.x -= chunkSize;
                            }

                            if (np.y < 0) {
                                nc.y--;
                                np.y += chunkSize;
                            }
                            else if (np.y >= chunkSize) {
                                nc.y++;
                                np.y -= chunkSize;
                            }

                            if (np.z < 0) {
                                nc.z--;
                                np.z += chunkSize;
                            }
                            else if (np.z >= chunkSize) {
                                nc.z++;
                                np.z -= chunkSize;
                            }

                            if (any(lessThan(nc, ivec3(0))) ||
                                nc.x >= wx || nc.y >= wy || nc.z >= wz)
                                continue;

                            int nid = nc.y * (wx * wz) + nc.z * wx + nc.x;

                            if (handles[nid].lod == 1) {
                                ivec3 worldPos = nc * chunkSize + np;

                                if (readSolidData(worldPos) != 0u)
                                    continue;
                            }

                            sum += readNeighborProbe(nc, np);
                        }
                    }
                }

                uint emissive = readProbeData(emissiveHandle, lp);

                float value = float(sum) * diffusion * decay;
                if (emissive > 0u) {
                    value = max(value, float(emissive)); 
                }
                uint result = uint(clamp(
                    floor(value + 0.5),
                    0.0,
                    255.0
                ));

                writeProbeData(probeHandleB, lp, result);
            }
        }
    }
}