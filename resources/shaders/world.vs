#version 330
// Pass world-space normal and position to the fragment shader. Without these,
// directional light and distance fog do not work — this was missing for the 3D
// scene to feel volumetric.
in vec3 vertexPosition;
in vec2 vertexTexCoord;
in vec3 vertexNormal;
in vec4 vertexColor;

uniform mat4 mvp;
uniform mat4 matModel;
uniform mat4 matNormal;
uniform mat4 lightSpaceMatrix;

out vec2 fragTexCoord;
out vec4 fragColor;
out vec3 fragNormal;
out vec3 fragPosW;
out vec4 fragPosLightSpace;

void main() {
    fragTexCoord      = vertexTexCoord;
    fragColor         = vertexColor;
    fragNormal        = normalize(vec3(matNormal * vec4(vertexNormal, 0.0)));
    vec4 wp           = matModel * vec4(vertexPosition, 1.0);
    fragPosW          = wp.xyz;
    fragPosLightSpace = lightSpaceMatrix * wp;
    gl_Position       = mvp * vec4(vertexPosition, 1.0);
}
