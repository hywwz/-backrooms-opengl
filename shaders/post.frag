#version 330 core
in vec2 vUV;
uniform sampler2D uScene;
uniform float uTime;
uniform vec2 uRes;
out vec4 FragColor;

float hash(vec2 p) {
    return fract(sin(dot(p, vec2(12.9898, 78.233))) * 43758.5453);
}

void main() {
    vec3 c = texture(uScene, vUV).rgb;

    // 轻微色偏：往黄绿抬一点，压蓝
    c = c * vec3(1.03, 1.01, 0.94) + vec3(0.010, 0.011, 0.004);
    // 轻对比
    c = (c - 0.5) * 1.06 + 0.5;
    // 暗角
    float d = distance(vUV, vec2(0.5));
    c *= 1.0 - 0.34 * smoothstep(0.38, 0.92, d);
    // 胶片颗粒（随时间动）
    float g = hash(vUV * uRes + vec2(uTime * 61.7, uTime * 43.1));
    c += (g - 0.5) * 0.045;

    FragColor = vec4(clamp(c, 0.0, 1.0), 1.0);
}