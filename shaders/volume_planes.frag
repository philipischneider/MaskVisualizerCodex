#version 330 core
in vec2 vUV;
flat in int vLayer;

uniform sampler2DArray uColorTex;
uniform sampler2DArray uMaskTex;
uniform bool uUseMask;
uniform float uMaskOpacity;

out vec4 FragColor;

float bayer4x4(vec2 p) {
    ivec2 ip = ivec2(mod(floor(p), 4.0));
    int idx = ip.x + ip.y * 4;

    float m[16] = float[](
        0.0, 8.0, 2.0, 10.0,
        12.0, 4.0, 14.0, 6.0,
        3.0, 11.0, 1.0, 9.0,
        15.0, 7.0, 13.0, 5.0
    );
    return (m[idx] + 0.5) / 16.0;
}

void main() {
    vec3 texCoord = vec3(vUV, float(vLayer));
    vec3 rgb = texture(uColorTex, texCoord).rgb;

    float alpha = 1.0;
    if (uUseMask) {
        alpha = texture(uMaskTex, texCoord).r * uMaskOpacity;
    }

    float threshold = bayer4x4(gl_FragCoord.xy);
    if (alpha <= threshold) {
        discard;
    }

    FragColor = vec4(rgb, 1.0);
}
