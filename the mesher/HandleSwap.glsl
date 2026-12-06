#version 460
#extension GL_ARB_bindless_texture : require
#extension GL_ARB_shader_ballot : require
#extension GL_ARB_shader_group_vote : require
layout (local_size_x = 1, local_size_y = 1, local_size_z = 1) in;

const int chunkSize = 32;
uniform int waterResolution;
int cellsPerChunk = chunkSize / waterResolution;

layout(std430, binding = 10) buffer GPUBatch {
    int gpuBatch[1024*1024];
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
uniform vec3 camForward;
uniform int workGroupIDOffset;
uniform int wx;
uniform int wy;
uniform int wz;
void main() {
    ivec3 chunkPosition = ivec3(
        gpuBatch[gl_WorkGroupID.x * 3 + 0],
        gpuBatch[gl_WorkGroupID.x * 3 + 1],
        gpuBatch[gl_WorkGroupID.x * 3 + 2]
    );

    int index = chunkPosition.y * (wx * wz) +
                chunkPosition.z * wx +
                chunkPosition.x;

    uvec2 probeHandle = handles[index].probeHandle;
    handles[index].probeHandle = handles[index].probeHandleB;
    handles[index].probeHandleB = probeHandle;
    
}