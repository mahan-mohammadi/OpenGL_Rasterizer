#version 330 core

layout (location = 0) in vec3 aPosition;
layout (location = 1) in vec3 aNormal;
layout (location = 2) in vec2 aTexCoords;
layout (location = 3) in vec3 aTangent;
layout (location = 4) in vec3 aBitangent;

out vec3 FragPos;
out vec3 Normal;
out vec2 TexCoords;
out vec4 FragPosLightSpace;

out vec3 Tangent;
out vec3 Bitangent;

uniform mat4 uModel;
uniform mat4 uView;
uniform mat4 uProjection;
uniform mat4 uLightSpace;

void main()
{
    vec4 worldPosition = uModel * vec4(aPosition, 1.0);

    mat3 normalMatrix = mat3(transpose(inverse(uModel)));

    vec3 worldNormal = normalize(normalMatrix * aNormal);

    // Transform tangent directions into world space.
    vec3 worldTangent = mat3(uModel) * aTangent;
    vec3 worldBitangent = mat3(uModel) * aBitangent;

    // Gram-Schmidt orthogonalization.
    worldTangent = worldTangent -
                   dot(worldTangent, worldNormal) * worldNormal;

    // Fallback tangent for meshes without tangent data.
    if (dot(worldTangent, worldTangent) < 0.00001)
    {
        vec3 helper = abs(worldNormal.y) < 0.999
            ? vec3(0.0, 1.0, 0.0)
            : vec3(1.0, 0.0, 0.0);

        worldTangent = normalize(cross(helper, worldNormal));
        worldBitangent = cross(worldNormal, worldTangent);
    }
    else
    {
        worldTangent = normalize(worldTangent);

        float handedness =
            dot(cross(worldNormal, worldTangent), worldBitangent) < 0.0
            ? -1.0
            : 1.0;

        worldBitangent =
            normalize(cross(worldNormal, worldTangent)) * handedness;
    }

    FragPos = worldPosition.xyz;
    Normal = worldNormal;
    TexCoords = aTexCoords;
    FragPosLightSpace = uLightSpace * worldPosition;

    Tangent = worldTangent;
    Bitangent = worldBitangent;

    gl_Position = uProjection * uView * worldPosition;
}
