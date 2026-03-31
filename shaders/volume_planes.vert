#version 330 core
layout (location = 0) in vec2 aPos;
layout (location = 1) in vec2 aUV;

uniform mat4 uViewProj;
uniform vec2 uPlaneSize;
uniform float uVoxelZ;
uniform int uSliceCount;

out vec2 vUV;
flat out int vLayer;

void main() {
    float centeredIndex = 0.5 * float(uSliceCount - 1) - float(gl_InstanceID);
    // Planes lie on XY and are stacked along Z (vertical axis).
    vec3 worldPos = vec3(aPos * uPlaneSize, centeredIndex * uVoxelZ);

    vUV = aUV;
    vLayer = gl_InstanceID;
    gl_Position = uViewProj * vec4(worldPos, 1.0);
}
