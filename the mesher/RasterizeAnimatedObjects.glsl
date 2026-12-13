#version 460
#extension GL_ARB_bindless_texture : require
#extension GL_ARB_shader_ballot : require
#extension GL_ARB_shader_group_vote : require

layout (local_size_x = 4, local_size_y = 4, local_size_z = 4) in;

layout(std430, binding = 0) buffer GBufferFrame {
    uint frame[];
};
layout(std430, binding = 1) buffer GBufferPos {
    vec3 pos[];
};
layout(std430, binding = 4) buffer GBufferDepth {
    int depth[];
};
uniform float renderPercentage;
uint packRGBA8(vec4 color)
{
   vec4 c = clamp(color, 0.0, 1.0);
   uvec4 bytes = uvec4(c * 255.0 + 0.5);

   return
        ( bytes.r        ) |
        ( bytes.g <<  8 ) |
        ( bytes.b << 16 ) |
        ( bytes.a << 24 );
}
uniform int renderWidth;
uniform int renderHeight;
float halfW = float(renderWidth)*renderPercentage / 2.0;
float halfH = float(renderHeight)*renderPercentage / 2.0;
float reprocOfhalfW = 1.0 / halfW;
float reprocOfhalfH = 1.0 / halfH;
uniform uvec2 handle;
uniform vec3 camPos;
uniform vec3 camForward;
uniform mat4 matView;
uniform mat4 matProj;
uniform int frameIndex;

bool GetWorldToScreenClipped(vec3 position, out vec2 outScreen) {
    vec4 clipPos = matProj * matView * vec4(position, 1.0);
    
    if (clipPos.w <= 0.0)
        return false;
    
    vec3 ndc = clipPos.xyz / clipPos.w;
    outScreen = vec2(
        (ndc.x + 1.0) * 0.5 * float(renderWidth)*renderPercentage,
        (1.0 - ndc.y) * 0.5 * float(renderHeight)*renderPercentage
    );
    
    return true;
}
float edge(vec2 a, vec2 b, vec2 p) {
    return (p.x - a.x) * (b.y - a.y) -
    (p.y - a.y) * (b.x - a.x);
}
bool isTopLeft(vec2 a, vec2 b) {
    vec2 e = b - a;
    return (e.y > 0.0) || (e.y == 0.0 && e.x < 0.0);
}

vec4 unpackRGBA8(uint packedr)
{
    return vec4(
        float( packedr        & 0xFFu),
        float((packedr >>  8) & 0xFFu),
        float((packedr >> 16) & 0xFFu),
        float((packedr >> 24) & 0xFFu)
    ) * (1.0 / 255.0);
}
vec3 unpack_vertex(uint packedr) {
    vec3 result;
    result.x = float(packedr & 0x3FFu);
    result.y = float((packedr >> 10u) & 0x3FFu);
    result.z = float((packedr >> 20u) & 0x3FFu);
    return result;
}
const vec3 verticesr[8] = vec3[8](
    vec3(0.0, 0.0, 0.0), // 0
    vec3(0.0, 0.0, 1.0), // 1
    vec3(0.0, 1.0, 0.0), // 2
    vec3(0.0, 1.0, 1.0), // 3
    vec3(1.0, 0.0, 0.0), // 4
    vec3(1.0, 0.0, 1.0), // 5
    vec3(1.0, 1.0, 0.0), // 6
    vec3(1.0, 1.0, 1.0)  // 7
);

const int tris[6][6] = int[6][6](
    int[6](2, 6, 0, 0, 6, 4), // Face 0
    int[6](7, 3, 5, 5, 3, 1), // Face 1
    int[6](3, 2, 1, 1, 2, 0), // Face 2 (Fixed layout)
    int[6](6, 7, 4, 4, 7, 5), // Face 3
    int[6](3, 7, 2, 2, 7, 6), // Face 4
    int[6](4, 5, 0, 0, 5, 1)  // Face 5
);

uniform uint packedColors[1024];
uint hashVec3(vec3 v) {
    uint x = uint(v.x);
    uint y = uint(v.y);
    uint z = uint(v.z);
    uint h = x * 374761393u + y * 668265263u + z * 1274126177u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

void DrawQuadSoftwareCS(
    vec2 v0,
    vec2 v1,
    vec2 v2,
    vec2 v3,
    uint color,
    int quadDepth,
    vec3 quadPos,
    int id
) {
    float minXf = floor(min(min(v0.x, v1.x), min(v2.x, v3.x)));
    float maxXf = ceil (max(max(v0.x, v1.x), max(v2.x, v3.x)));
    float minYf = floor(min(min(v0.y, v1.y), min(v2.y, v3.y)));
    float maxYf = ceil (max(max(v0.y, v1.y), max(v2.y, v3.y)));

    int minX = clamp(int(minXf), 0, int(float(renderWidth )*renderPercentage)- 1);
    int maxX = clamp(int(maxXf), 0, int(float(renderWidth )*renderPercentage)- 1);
    int minY = clamp(int(minYf), 0, int(float(renderHeight)*renderPercentage)- 1);
    int maxY = clamp(int(maxYf), 0, int(float(renderHeight)*renderPercentage)- 1);
    float area = edge(v0, v1, v2) + edge(v0, v2, v3);
    bool ccw = area > 0.0;

    bool tl0 = isTopLeft(v1, v0);
    bool tl1 = isTopLeft(v2, v1);
    bool tl2 = isTopLeft(v3, v2);
    bool tl3 = isTopLeft(v0, v3);

    for (int y = minY; y <= maxY; y++) {
        if ((y + frameIndex) % 2 == 0) continue;

        for (int x = minX; x <= maxX; x++) {
        
            //if ((x + frameIndex) % 2 == 0) continue;

            vec2 p = vec2(float(x) + 0.5, float(y) + 0.5);

            float w0 = edge(v0, v1, p);
            float w1 = edge(v1, v2, p);
            float w2 = edge(v2, v3, p);
            float w3 = edge(v3, v0, p);

            if (ccw) {
                if (w0 < 0.0 || (w0 == 0.0 && !tl0)) continue;
                if (w1 < 0.0 || (w1 == 0.0 && !tl1)) continue;
                if (w2 < 0.0 || (w2 == 0.0 && !tl2)) continue;
                if (w3 < 0.0 || (w3 == 0.0 && !tl3)) continue;
            } else {
                if (w0 > 0.0 || (w0 == 0.0 && !tl0)) continue;
                if (w1 > 0.0 || (w1 == 0.0 && !tl1)) continue;
                if (w2 > 0.0 || (w2 == 0.0 && !tl2)) continue;
                if (w3 > 0.0 || (w3 == 0.0 && !tl3)) continue;
            }

            int idx = y * renderWidth + x;

            uint prevDepth = depth[idx]; 
            
            if (uint(quadDepth) >= prevDepth) continue;
            uint actualOldDepth = atomicMin(depth[idx], int(quadDepth));
            if (actualOldDepth > uint(quadDepth)) {
                frame[idx] = color;
                pos[idx]   = quadPos;
            }
        }
    }
}
const ivec3 faceN[6] = ivec3[6](
    ivec3( 0, 0,-1),
    ivec3( 0, 0, 1),
    ivec3(-1, 0, 0),
    ivec3( 1, 0, 0),
    ivec3( 0, 1, 0),
    ivec3( 0,-1, 0) 
);
uniform int batchChangeGetter;
uniform int variantWorkSize; //data->map.size.x / 4, data->map.size.y / 4,data->map.size.z / 4
const int batchSize = 128;
uniform vec3 renderRotation[batchSize];
uniform vec3 renderPosition[batchSize];
//assuming each one is the same model, ideally it should take a uniform of ivec3 positions to render multiple models at once instead of only one per draw call
mat3 rotationMatrix(vec3 a)
{
    vec3 s = sin(a);
    vec3 c = cos(a);
    mat3 rx = mat3(1.0, 0.0, 0.0,   0.0, c.x, s.x,   0.0, -s.x, c.x);
    mat3 ry = mat3(c.y, 0.0, -s.y,  0.0, 1.0, 0.0,   s.y, 0.0, c.y);
    mat3 rz = mat3(c.z, s.z, 0.0,   -s.z, c.z, 0.0,  0.0, 0.0, 1.0);
    return rz * ry * rx;
}
uniform vec2 jitter;
void main()
{
    vec2 SCREEN_MIN = vec2(0.0, 0.0);
    vec2 SCREEN_MAX = vec2(float(renderWidth)*renderPercentage, float(renderHeight)*renderPercentage);

    ivec3 voxelId = ivec3(gl_GlobalInvocationID.xyz);
    int batchId = int(gl_GlobalInvocationID.x) / variantWorkSize;
    voxelId.x = int(gl_GlobalInvocationID.x) % variantWorkSize;

    if (handle == uvec2(0)) return;

    uint r = 0;
    uint visibleFaces = 0u;
    ivec3 modelSize = ivec3(0);
    bool pending = true;
    while (anyInvocationARB(pending)) {
        if (pending) {
            uvec2 cur = uvec2(readFirstInvocationARB(handle.x), readFirstInvocationARB(handle.y));
            if (handle == cur) {
                uimage3D fluidMap = uimage3D(cur);
                r = imageLoad(fluidMap, voxelId).x;
                if (r != 0) {
                    modelSize = imageSize(fluidMap);
                    for (int i = 0; i < 6; i++) {
                        if (imageLoad(fluidMap, voxelId + faceN[i]).x == 0)
                            visibleFaces |= 1u << i;
                    }
                }
                pending = false;
            }
        }
    }
    if (r == 0 || visibleFaces == 0u) return;

    mat3 rot = rotationMatrix(renderRotation[batchId]);
    vec3 pivot = vec3(modelSize) * 0.5;
    vec3 baseP = renderPosition[batchId] + pivot + rot * (vec3(voxelId) - pivot);
    vec3 centerP = baseP + rot * vec3(0.5);

    int distance = int(dot(centerP - camPos, camForward));

    uint hash = hashVec3(vec3(voxelId));
    r -= 1;
    uint color = packedColors[r];
    if (hash % 2 == 0) {
        vec4 hr = unpackRGBA8(color);
        hr.rgb *= 0.95;
        color = packRGBA8(hr);
    }
    else if (hash % 3 == 0) {
        vec4 hr = unpackRGBA8(color);
        hr.rgb *= 1.05;
        color = packRGBA8(hr);
    }

    for (int i = 0; i < 6; i++) {
        if ((visibleFaces & (1u << i)) == 0u) continue;

        vec3 v1 = baseP + rot * verticesr[tris[i][0]];
        vec3 v2 = baseP + rot * verticesr[tris[i][1]];
        vec3 v3 = baseP + rot * verticesr[tris[i][2]];
        vec3 v6 = baseP + rot * verticesr[tris[i][5]];

        vec3 c = (v1 + v2 + v3 + v6) / 4.0;
        vec3 faceNormal = normalize(cross(v2 - v1, v3 - v1));
        if (dot(faceNormal, camPos - c) <= 0.0)
            continue;

        float z1 = dot(v1 - camPos, camForward);
        float z2 = dot(v2 - camPos, camForward);
        float z3 = dot(v3 - camPos, camForward);
        float z6 = dot(v6 - camPos, camForward);
        if (z1 <= 0 && z2 <= 0 && z3 <= 0 && z6 <= 0)
            continue;

        vec2 p1, p2, p3, p6;
        if (!GetWorldToScreenClipped(v1, p1) ||
            !GetWorldToScreenClipped(v2, p2) ||
            !GetWorldToScreenClipped(v3, p3) ||
            !GetWorldToScreenClipped(v6, p6))
            continue;
        
        p1 -= jitter;
        p2 -= jitter;
        p3 -= jitter;
        p6 -= jitter;

        vec2 lo = min(min(p1, p2), min(p3, p6));
        vec2 hi = max(max(p1, p2), max(p3, p6));
        if (any(lessThan(hi, SCREEN_MIN)) || any(greaterThanEqual(lo, SCREEN_MAX)))
            continue;

        DrawQuadSoftwareCS(p1, p2, p6, p3, color, distance, baseP, 1);
    }
}