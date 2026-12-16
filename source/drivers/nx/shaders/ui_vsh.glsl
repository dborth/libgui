#version 460

// One vertex shader for every UI draw. Positions are in normalized device coordinates
// (origin top left, y down, as deko3d's default), placed by xf: position = in * scale + offset.
layout (location = 0) in vec2 inPos;
layout (location = 1) in vec2 inUv;
layout (location = 2) in vec4 inColor;

layout (std140, binding = 0) uniform Placement
{
	vec4 xf; // offset.xy, scale.xy
};

layout (location = 0) out vec2 vUv;
layout (location = 1) out vec4 vColor;

void main()
{
	gl_Position = vec4(inPos * xf.zw + xf.xy, 0.0, 1.0);
	vUv = inUv;
	vColor = inColor;
}
