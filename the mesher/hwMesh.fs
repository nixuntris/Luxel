#version 460
layout(early_fragment_tests) in;
 
flat in vec4 vColor;
flat in vec3 vVoxelPos;
flat in int  vVoxelDist;
 
layout(std430, binding = 0) buffer GBufferFrame { uint frame[]; };
layout(std430, binding = 1) buffer GBufferPos   { vec3 pos[];   };
layout(std430, binding = 4) buffer GBufferDepth { int depth[];  };
 
uniform int renderWidth;
uniform int frameIndex;
 
void main() {
    ivec2 px = ivec2(gl_FragCoord.xy);
    if ((px.y + frameIndex) % 2 == 0) return;
 
    int idx = px.y * renderWidth + px.x;
    if (vVoxelDist >= depth[idx]) return;
 
    if (atomicMin(depth[idx], vVoxelDist) > vVoxelDist) {
        frame[idx] = packUnorm4x8(vColor);
        pos[idx]   = vVoxelPos;
    }
}
 
