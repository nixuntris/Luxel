#version 460
out vec4 FragColor;

layout(std430, binding = 4) buffer GBufferDepth {
    int depth[];
};

uniform float renderPercentage;
uniform int frameIndex;
uniform int resX;
uniform int resY;

bool isDepthEdge(int x, int y)
{
    int w = int(float(resX) * renderPercentage);
    int h = int(float(resY) * renderPercentage);


    int i = y * resX + x;
    int depthCenter = depth[i];
    if (depthCenter>1000000000) return false;
    float threshold = max(2.5, float(depthCenter) * 0.03);

    int row = 2 * resX;
    int offsets[4] = int[4](1, row, row + 1, row - 1);

    for (int k = 0; k < 4; ++k) {
        int neighbourDepth = depth[i - offsets[k]];
        int neighbourDepthOpposite = depth[i + offsets[k]];

        if (neighbourDepth>1000000000 || neighbourDepthOpposite>1000000000) return true;

        if (float((neighbourDepth - depthCenter) + (neighbourDepthOpposite - depthCenter)) > threshold)
            return true;
    }
    return false;
}

void main()
{
    vec2 src = vec2(gl_FragCoord.x, float(resY) - gl_FragCoord.y) * renderPercentage;
    ivec2 base = ivec2(src);
    
    if ((base.y + frameIndex) % 2 == 0) base.y += 1;
    if (isDepthEdge(base.x, base.y)) {
        FragColor = vec4(1.0);
    }
    else {
        FragColor = vec4(0.0);
    }
    
}