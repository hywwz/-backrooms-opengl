#version 330 core
in vec3 vPos;
in vec3 vNormal;
in vec2 vUV;
flat in int vMat;
flat in int vLightIdx;

uniform sampler2D uTex0; // 墙纸
uniform sampler2D uTex1; // 地毯
uniform sampler2D uTex2; // 天花板
uniform sampler2D uTex3; // 灯板
uniform sampler2D uTex4; // 深色木

uniform vec3 uLightPos[8];
uniform vec3 uLightColor[8];
uniform float uLightIntensity[8];
uniform int uNumLights;
uniform float uPanelGain[32];

uniform vec3 uViewPos;
uniform vec3 uFogColor;
uniform float uFogDensity;

out vec4 FragColor;

void main() {
    vec3 albedo;
    if (vMat == 0)      albedo = texture(uTex0, vUV).rgb;
    else if (vMat == 1) albedo = texture(uTex1, vUV).rgb;
    else if (vMat == 2) albedo = texture(uTex2, vUV).rgb;
    else if (vMat == 3) albedo = texture(uTex3, vUV).rgb;
    else                albedo = texture(uTex4, vUV).rgb;

    vec3 color;
    if (vMat == 3) {
        // 灯板自发光，亮度跟随对应光源（闪烁/渐暗时灯板同步变暗）
        float g = (vLightIdx >= 0 && vLightIdx < 32) ? uPanelGain[vLightIdx] : 1.0;
        color = albedo * 1.7 * g;
    } else {
        vec3 N = normalize(vNormal);
        color = albedo * vec3(0.08, 0.076, 0.06); // 微弱环境光
        for (int i = 0; i < 8; i++) {
            if (i >= uNumLights) break;
            vec3 L = uLightPos[i] - vPos;
            float d = length(L);
            L /= d;
            float att = 1.0 / (1.0 + 0.35 * d + 0.12 * d * d); // 距离衰减
            float diff = max(dot(N, L), 0.0);
            color += albedo * uLightColor[i] * diff * att * uLightIntensity[i];
        }
    }

    // 指数雾
    float dist = length(uViewPos - vPos);
    float f = 1.0 - exp(-uFogDensity * uFogDensity * dist * dist);
    color = mix(color, uFogColor, clamp(f, 0.0, 1.0));

    color = pow(color, vec3(0.4545)); // gamma
    FragColor = vec4(color, 1.0);
}