#version 330
// Instanced vertex shader reusing world.fs so GPU-instanced scenery (grass,
// tufts, clutter) receives the exact same directional light, 12 dynamic point
// lights, fog, wetness, and contact AO in a single DrawMeshInstanced call.
in vec3 vertexPosition;
in vec2 vertexTexCoord;
in vec3 vertexNormal;
in vec4 vertexColor;
in mat4 instanceTransform;

uniform mat4 mvp;

out vec2 fragTexCoord;
out vec4 fragColor;
out vec3 fragNormal;
out vec3 fragPosW;
out vec4 fragPosLightSpace;

void main() {
    mat4 mvpi = mvp * instanceTransform;
    fragTexCoord      = vertexTexCoord;
    fragColor         = vertexColor;
    fragNormal        = normalize(mat3(instanceTransform) * vertexNormal);
    fragPosW          = vec3(instanceTransform * vec4(vertexPosition, 1.0));
    fragPosLightSpace = vec4(0.0, 0.0, 0.0, 1.0);
    gl_Position       = mvpi * vec4(vertexPosition, 1.0);
}
