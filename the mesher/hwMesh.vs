#version 460

layout(std430, binding = 2) readonly buffer VerticesBuffer { 
    uint vertices[];
};
layout(std430, binding = 25) readonly buffer BoolBufferHw {
    int triangleAtomicHW;
    int triangleActiveHW[];
};
layout(std430, binding = 6) readonly buffer Colors { 
    uint colors[]; 
};
layout(std430, binding = 7) readonly buffer AABBBuffer { 
    float AABBCorners[]; 
};

uniform mat4 matView;
uniform mat4 matProj;
uniform vec3 camPos;
uniform vec3 camForward;
uniform uint packedColors[1024];

flat out vec4 vColor;
flat out vec3 vVoxelPos;
flat out int  vVoxelDist;

const int tris[36] = int[36](
    2, 6, 0, 0, 6, 4,   // -Z
    7, 3, 5, 5, 3, 1,   // +Z
    3, 2, 1, 1, 2, 0,   // -X
    6, 7, 4, 4, 7, 5,   // +X
    3, 7, 2, 2, 7, 6,   // +Y
    4, 5, 0, 0, 5, 1    // -Y
);

const vec3 faceN[6] = vec3[6](
    vec3( 0, 0,-1), vec3( 0, 0, 1),
    vec3(-1, 0, 0), vec3( 1, 0, 0),
    vec3( 0, 1, 0), vec3( 0,-1, 0)
);

uint hashVec3(vec3 v) {
    uvec3 u = uvec3(v);
    uint h = u.x * 374761393u + u.y * 668265263u + u.z * 1274126177u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}
uniform uvec2 jitter;

void main() {
    int meshletId = triangleActiveHW[gl_InstanceID];
    if (meshletId < 0) { gl_Position = vec4(0.0); return; }

    int voxel  = meshletId * 64 + gl_VertexID / 36;
    int face   = (gl_VertexID / 6) % 6;

    uint meta = colors[voxel];
    uint mask = meta & 0x3Fu;
    if ((mask & (1u << face)) == 0u) { gl_Position = vec4(0.0); return; }

    float size = float((meta >> 6) & 0x3Fu);
    uint  type = (meta >> 12) & 0xFFFFu;

    uint p = vertices[voxel];
    vec3 meshletPos = vec3(AABBCorners[meshletId * 6],
                           AABBCorners[meshletId * 6 + 1],
                           AABBCorners[meshletId * 6 + 2]);
    vec3 baseP = vec3(p & 0x3FFu, (p >> 10) & 0x3FFu, (p >> 20) & 0x3FFu) + meshletPos;

    vec3 faceCenter = baseP + (0.5 + 0.5 * faceN[face]) * size;
    if (dot(faceN[face], camPos - faceCenter) <= 0.0) { gl_Position = vec4(0.0); return; }

    int c = tris[face * 6 + gl_VertexID % 6];
    vec3 corner = vec3((c >> 2) & 1, (c >> 1) & 1, c & 1);
    gl_Position = matProj * matView * vec4(baseP + corner * size, 1.0);
    gl_Position.xy -= jitter;
    uint color = packedColors[type];
    uint hash = hashVec3(baseP);
    if (hash % 2u == 0u || hash % 3u == 0u) {
        uvec3 rgb = uvec3(color, color >> 8, color >> 16) & 0xFFu;
        rgb = rgb * 95u / 100u;
        color = (color & 0xFF000000u) | rgb.r | (rgb.g << 8) | (rgb.b << 16);
    }

    vColor     = unpackUnorm4x8(color);
    vVoxelPos  = baseP;
    vVoxelDist = max(int(dot(baseP - camPos, camForward)), 0);
}