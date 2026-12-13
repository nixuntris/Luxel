#version 460
#extension GL_ARB_gpu_shader_int64 : require
#extension GL_NV_gpu_shader5 : enable
#extension GL_ARB_bindless_texture : require

layout (local_size_x = 16, local_size_y = 16, local_size_z = 1) in;

layout(std430, binding = 0) buffer GBufferFrame {
    uint frame[];
};
layout(std430, binding = 1) buffer GBufferPos {
    vec3 pos[];
};
layout(std430, binding = 4) buffer GBufferDepth {
    int depth[];
};

uint packRGBA8(vec4 color)
{
    vec4  c     = clamp(color, 0.0, 1.0);
    uvec4 bytes = uvec4(c * 255.0 + 0.5);
    return (bytes.r) | (bytes.g << 8) | (bytes.b << 16) | (bytes.a << 24);
}
uniform float renderPercentage;
uniform int renderWidth;
uniform int renderHeight;
vec4 unpackRGBA8(uint packedr)
{
    return vec4(
        float( packedr        & 0xFFu),
        float((packedr >>  8) & 0xFFu),
        float((packedr >> 16) & 0xFFu),
        float((packedr >> 24) & 0xFFu)
    ) * (1.0 / 255.0);
}
uniform vec3  camPos;
uniform vec3  camForward;
uniform mat4  matView;
uniform mat4  matProj;
uniform int   wx, wy, wz;
uniform int   frameIndex;

vec3 sunDir = normalize(vec3(0.0, 1.0, 0.0));


struct Region {
    uvec2 handle;
    uvec2 probeHandle;
    uvec2 fluidHandle;
    uvec2 emissiveHandle;
    int lod;
    int filled;
};
layout(std430, binding = 3) buffer BitHandles {
    Region handles[];
};

uint readVoxelData(ivec3 pos) {
    ivec3 chunk = pos/64;
    uvec2 handle = handles[chunk.y * (wx * wz) + chunk.z * wx + chunk.x].handle;
    if (handle != uvec2(0))
    {
        uimage3D fluidMap = uimage3D(handle);
        ivec3 lp = ivec3(mod(pos, 64.0));
        lp/=handles[chunk.y * (wx * wz) + chunk.z * wx + chunk.x].lod;
        return imageLoad(fluidMap,lp).x;
    }
    return 0;
}

bool inBounds(ivec3 p) {
    return (p.x < 0 || p.x >= wx *64||
        p.y < 0 || p.y >= wy*64 ||
        p.z < 0 || p.z >= wz*64);
}

vec3 getRayDirection(vec2 uv) {
    vec2 ndc = vec2(
        uv.x * 2.0 - 1.0,
        1.0 - uv.y * 2.0
    );
    vec4 viewPos = inverse(matProj) * vec4(ndc, -1.0, 1.0);
    viewPos /= viewPos.w;
    vec3 viewDir = normalize(viewPos.xyz);
    return normalize(
        (inverse(matView) * vec4(viewDir, 0.0)).xyz
    );
}

float hash3(vec3 p) {
    p = fract(p * vec3(0.1031, 0.1030, 0.0973));
    p += dot(p, p.yzx + 33.33);
    return fract((p.x + p.y) * p.z);
}

float noise3d(vec3 p) {
    vec3 i = floor(p), f = fract(p);
    vec3 u = f * f * (3.0 - 2.0 * f);
    return mix(mix(mix(hash3(i + vec3(0,0,0)), hash3(i + vec3(1,0,0)), u.x),
                   mix(hash3(i + vec3(0,1,0)), hash3(i + vec3(1,1,0)), u.x), u.y),
               mix(mix(hash3(i + vec3(0,0,1)), hash3(i + vec3(1,0,1)), u.x),
                   mix(hash3(i + vec3(0,1,1)), hash3(i + vec3(1,1,1)), u.x), u.y), u.z);
}

float fbm3(vec3 p) {
    float v = 0.0, a = 0.5;
    for (int i = 0; i < 5; i++) {
        v += a * noise3d(p);
        p *= 2.0;
        a *= 0.5;
    }
    return v;
}

const float MAX_STEPS = 96.0;
const float CLOUD_BOTTOM  = 990.0 * 2.0;
const float CLOUD_TOP     = 1400.0 * 2.0;
const float DENSITY_SCALE = 0.35;
const float MAX_DIST      = 16000.0;

float sampleCloud(vec3 p, float time, float lod) {
    float hf = (p.y - CLOUD_BOTTOM) / (CLOUD_TOP - CLOUD_BOTTOM);
    if (hf < 0.0 || hf > 1.0) return 0.0;
    float heightMask = smoothstep(0.0, 0.15, hf) * smoothstep(1.0, 0.55, hf);
    vec3 wind = vec3(time * 1.5, 0.0, time * 0.6);
    float n = fbm3(p * 0.008 + wind);
    float detail = fbm3(p * 0.06 + wind * 2.0);
    n -= detail * 0.25 * (1.0 - hf);
    float density = smoothstep(0.45, 0.75, n) * heightMask;
    return density * DENSITY_SCALE;
}
const float VOXEL_SIZE      = 16.0;
const int   MAX_VOXEL_STEPS = 256;
const float EXTINCTION      = 0.3;

float fbm3_lo(vec3 p) {
    float v = 0.0, a = 0.5;
    for (int i = 0; i < 3; i++) { v += a * noise3d(p); p *= 2.0; a *= 0.5; }
    return v;
}

float voxelDensity(ivec3 cell, float time) {
    vec3 c = (vec3(cell) + 0.5) * VOXEL_SIZE;

    float hf = (c.y - CLOUD_BOTTOM) / (CLOUD_TOP - CLOUD_BOTTOM);
    if (hf <= 0.0 || hf >= 1.0) return 0.0;

    vec3 wind = vec3(time * 1.5, 0.0, time * 0.6);

    // per-column height profile (same value for every cell in a column -> stepped tops/bottoms)
    vec3 colP  = vec3(c.x, 0.0, c.z);
    float colA = fbm3_lo(colP * 0.006 + wind + 17.0);
    float colB = fbm3_lo(colP * 0.010 + wind + 53.0);
    float top  = mix(0.25, 1.0, smoothstep(0.30, 0.70, colA));   // how tall this column is
    float base = 0.30 * (1.0 - smoothstep(0.30, 0.70, colB));    // how high its bottom sits

    if (hf < base || hf > top) return 0.0;

    // soft fade near the column's own bottom and top
    float heightMask = smoothstep(base, base + 0.12, hf)
                     * (1.0 - smoothstep(top - 0.25, top, hf));

    // stronger vertical noise frequency so the shape varies with y too
    float n = fbm3_lo(c * vec3(0.008, 0.02, 0.008) + wind);

    float threshold = 0.48 + (1.0 - heightMask) * 0.25;
    float d = smoothstep(threshold, threshold + 0.25, n);
    if (d <= 0.0) return 0.0;

    d = floor(d * 4.0 + 0.5) / 4.0;
    return d * DENSITY_SCALE * mix(0.85, 1.15, hash3(vec3(cell)));
}
float voxelDensityAt(vec3 p, float time) {
    return voxelDensity(ivec3(floor(p / VOXEL_SIZE)), time);
}

float lightMarch(vec3 p, vec3 sunDir, float time) {
    float tau = 0.0;
    for (int i = 1; i <= 6; ++i) {
        vec3 sp = p + sunDir * float(i) * VOXEL_SIZE;
        tau += voxelDensityAt(sp, time) * VOXEL_SIZE;
    }
    return max(exp(-tau * 0.1), 0.5 * exp(-tau * 0.025));
}

float hgPhase(float cosTheta, float g) {
    float g2 = g * g;
    return (1.0 - g2) / (4.0 * 3.14159265 * pow(1.0 + g2 - 2.0*g*cosTheta, 1.5));
}

float sampleCloudCoarse(vec3 p, float time)
{
    float hf = (p.y - CLOUD_BOTTOM) / (CLOUD_TOP - CLOUD_BOTTOM);
    if (hf <= 0.0 || hf >= 1.0) return 0.0;

    float heightMask = smoothstep(0.0, 0.15, hf)
                     * smoothstep(1.0, 0.55, hf);

    vec3 wind = vec3(time * 1.5, 0.0, time * 0.6);
    float n = noise3d(p * 0.008 + wind);

    return smoothstep(0.45, 0.75, n) * heightMask;
}
uniform float timeSpeed;

const vec3 DAY_ZENITH   = vec3(0.529, 0.808, 0.922);
const vec3 DAY_HORIZON  = vec3(0.780, 0.900, 0.960);
const vec3 ORANGE       = vec3(1.000, 0.550, 0.200);
const vec3 DEEP_ORANGE  = vec3(0.600, 0.180, 0.080);
const vec3 NIGHT        = vec3(0.0);

const float DAY_LENGTH  = 120.0;
const float ATMOS_SCALE = 500.0;
const vec2 RESOLUTION   = vec2(3840.0, 2160.0);
const float FOV_Y       = 1.0471976;

vec3 sunDirection(float totalTime)
{
    float p = fract(totalTime / DAY_LENGTH);
    float a = 6.2831853 * (p - 0.2);
    return normalize(vec3(sin(a), cos(a), 0.3));
}

float calculateLightStrength(int frameIndex)
{
    float totalTime = float(frameIndex) / 60.0;
    
    vec3 sun = sunDirection(totalTime);
    float sunY = sun.y;
    float daylight = smoothstep(-0.15, 0.15, sunY);
    float twilight = smoothstep(-0.25, 0.0, sunY) * (1.0 - smoothstep(0.0, 0.35, sunY));
    
    float lightStrength = clamp(daylight + twilight * 0.35, 0.0, 1.0);
    
    return lightStrength;
}void marchVoxels(vec3 ro, vec3 rd, float t0, float t1, float time, float phase,
                 inout vec3 scatteredLight, inout float transmittance)
{
    const vec3 sunColor = vec3(3.0);
    const vec3 skyColor = vec3(0.55, 0.7, 1.0);

    float t = t0 + 1e-3;
    vec3 p = ro + rd * t;

    ivec3 cell  = ivec3(floor(p / VOXEL_SIZE));
    ivec3 stepI = ivec3(rd.x >= 0.0 ? 1 : -1, rd.y >= 0.0 ? 1 : -1, rd.z >= 0.0 ? 1 : -1);
    vec3 invRd  = vec3(abs(rd.x) < 1e-6 ? 1e6 * float(stepI.x) : 1.0 / rd.x,
                       abs(rd.y) < 1e-6 ? 1e6 * float(stepI.y) : 1.0 / rd.y,
                       abs(rd.z) < 1e-6 ? 1e6 * float(stepI.z) : 1.0 / rd.z);

    vec3 nextB  = (vec3(cell) + max(vec3(stepI), 0.0)) * VOXEL_SIZE;
    vec3 tMax   = t + (nextB - p) * invRd;
    vec3 tDelta = abs(VOXEL_SIZE * invRd);

    vec3 normal = vec3(0.0, rd.y > 0.0 ? -1.0 : 1.0, 0.0); // entry face of the slab

    for (int i = 0; i < MAX_VOXEL_STEPS && t < t1; ++i)
    {
        float tExit = min(min(tMax.x, tMax.y), tMax.z);
        float seg   = min(tExit, t1) - t;

        float dens = voxelDensity(cell, time);
        if (dens > 0.001)
        {
            vec3 c = (vec3(cell) + 0.5) * VOXEL_SIZE;
            float lightT = lightMarch(c, sunDir, time);

            // per-face shading -> makes the cubes readable
            float faceShade = mix(0.55, 1.0, clamp(dot(normal, sunDir) * 0.5 + 0.5, 0.0, 1.0));
            faceShade *= (normal.y > 0.5) ? 1.1 : 1.0; // tops a bit brighter

            vec3 lum = (sunColor * lightT * phase + skyColor * 0.25) * faceShade;

            float sampleTrans = exp(-dens * seg * 0.25);   // 0.25 = block opacity, tune
            scatteredLight += transmittance * (1.0 - sampleTrans) * lum;
            transmittance  *= sampleTrans;
            if (transmittance < 0.01) break;
        }

        // advance to the next cell along the axis we hit first
        t = tExit;
        if (tMax.x <= tMax.y && tMax.x <= tMax.z) {
            cell.x += stepI.x; tMax.x += tDelta.x; normal = vec3(-float(stepI.x), 0.0, 0.0);
        } else if (tMax.y <= tMax.z) {
            cell.y += stepI.y; tMax.y += tDelta.y; normal = vec3(0.0, -float(stepI.y), 0.0);
        } else {
            cell.z += stepI.z; tMax.z += tDelta.z; normal = vec3(0.0, 0.0, -float(stepI.z));
        }
    }
}
uniform vec2 jitter;
void main() {
    ivec2 gid = ivec2(gl_GlobalInvocationID.xy);
    int idx = gid.y * renderWidth+ gid.x;
    vec3 ro = camPos;
    if (pos[(gid.y*2+1) * renderWidth+ gid.x*2] != vec3(-1000000.0) ||
    pos[(gid.y*2+1) * renderWidth+ gid.x*2+1] != vec3(-1000000.0) ||
    pos[(gid.y*2) * renderWidth+ gid.x*2+1] != vec3(-1000000.0) ||
    pos[(gid.y*2) * renderWidth+ gid.x*2] != vec3(-1000000.0)) {
       return;
    }
    vec2 halfSize = vec2(renderWidth, renderHeight) * renderPercentage / 2.0;
    vec2 uv = (vec2(gid) + 0.5 + jitter) / halfSize;
    vec3 rd = getRayDirection(uv);
    float t0, t1;
    if (abs(rd.y) < 1e-4) {
         if (ro.y < CLOUD_BOTTOM || ro.y > CLOUD_TOP) return;
         t0 = 0.0; t1 = MAX_DIST;
    } else {
         float ta = (CLOUD_BOTTOM - ro.y) / rd.y;
         float tb = (CLOUD_TOP    - ro.y) / rd.y;
         t0 = min(ta, tb);
         t1 = max(ta, tb);
         t0 = max(t0, 0.0);
         t1 = min(t1, MAX_DIST);
    }
    if (t1 <= t0) return;

    float dt = (t1 - t0) / MAX_STEPS;
    vec3  scatteredLight = vec3(0.0);
    float transmittance  = 1.0;

    float cosTheta = dot(rd, sunDir);
    float phase = mix(hgPhase(cosTheta, 0.3), hgPhase(cosTheta, -0.2), 0.3) * 4.0 * 3.14159265;
    phase = clamp(phase, 0.8, 2.0);
    float time = float(frameIndex) * timeSpeed;

    marchVoxels(ro, rd, t0, t1, time, phase, scatteredLight, transmittance);
    if (transmittance < 0.999) {
        vec3 strength = vec3(calculateLightStrength(frameIndex));
      
        if ((gid.y*2 + frameIndex) % 2 != 0) frame[(gid.y*2) * renderWidth+ gid.x*2] = packRGBA8(vec4((scatteredLight*strength + unpackRGBA8(frame[(gid.y*2) * renderWidth + gid.x*2]).rgb * transmittance*strength), 1.0));
        if ((gid.y*2+1 + frameIndex) % 2 != 0) frame[(gid.y*2+1) * renderWidth+ gid.x*2] = packRGBA8(vec4((scatteredLight*strength + unpackRGBA8(frame[(gid.y*2+1) * renderWidth+ gid.x*2]).rgb * transmittance*strength), 1.0));
        if ((gid.y*2+1 + frameIndex) % 2 != 0) frame[(gid.y*2+1) * renderWidth+ gid.x*2+1] = packRGBA8(vec4((scatteredLight*strength + unpackRGBA8(frame[(gid.y*2+1) * renderWidth+ gid.x*2+1]).rgb * transmittance*strength), 1.0));
        if ((gid.y*2 + frameIndex) % 2 != 0) frame[(gid.y*2) * renderWidth + gid.x*2+1] = packRGBA8(vec4((scatteredLight*strength + unpackRGBA8(frame[(gid.y*2) * renderWidth+ gid.x*2+1]).rgb * transmittance*strength), 1.0));
    }
}