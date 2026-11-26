#version 450

layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUV;

layout(location = 0) out vec3 worldPosition;
layout(location = 1) out vec3 worldNormal;
layout(location = 2) out vec2 textureUV;
layout(location = 3) out vec4 lightClipPosition;

layout(set = 0, binding = 0, std140) uniform SceneUniforms {
    mat4 model;
    mat4 viewProjection;
    mat4 normalMatrix;
    vec4 cameraPosition;
    vec4 lightDirection;
    vec4 lightColorIntensity;
    vec4 ambientColorIntensity;
    vec4 specularShininess;
    mat4 lightViewProjection;
    vec4 albedoOverride;
} scene;

void main()
{
    vec4 position = scene.model * vec4(inPosition, 1.0);
    worldPosition = position.xyz;
    worldNormal = mat3(scene.normalMatrix) * inNormal;
    textureUV = inUV;
    lightClipPosition = scene.lightViewProjection * position;
    gl_Position = scene.viewProjection * position;
}
