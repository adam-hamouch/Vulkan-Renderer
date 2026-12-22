#version 450

// ─── ATTENTION : ALIGNEMENT MEMOIRE (std140) ────────────────────────────────
// Le C++ envoie des octets bruts : le GPU ne connait pas les noms des champs,
// il lit a des positions fixes. L'ordre et la taille des champs doivent donc
// etre IDENTIQUES dans Scene.h, shader.vert et shader.frag.
//
// En std140, un vec3 commence toujours a un multiple de 16 octets, alors qu'en
// C++ un Vector3D (12 octets) se colle juste apres le champ precedent.
//
// Regle : toujours faire suivre un vec3 d'un float (utile ou padding) pour
// former des blocs de 16 octets :
//   octet 0  : | color.r | color.g | color.b | intensity |
//   octet 16 : | dir.x   | dir.y   | dir.z   | padding   |
//
// Si on se trompe : aucune erreur, juste de mauvaises valeurs a l'ecran.
// ────────────────────────────────────────────────────────────────────────────
struct DirectionalLight
{
    vec3  color;
    float intensity;
    vec3  direction;
    float padding;
};
        
layout(binding = 0) uniform UniformBufferObject {
    mat4 view;
    mat4 proj;
    DirectionalLight directionalLight;
} ubo;

layout(binding = 1) uniform sampler2D texSampler;

layout(location = 0) in vec3 fragColor;
layout(location = 1) in vec2 fragTexCoord;
layout(location = 2) in vec3 normal;
layout(location = 3) in vec3 fragPosition;

layout(location = 0) out vec4 outColor;

void main() 
{
    vec3 lightColor = ubo.directionalLight.color * ubo.directionalLight.intensity;

    float ambientStrength = 0.1;
    vec3 ambient = ambientStrength * ubo.directionalLight.color;
    
    vec3 norm = normalize(normal);
    vec3 direction = normalize(-ubo.directionalLight.direction);
    
    float diff = max(dot(norm, direction), 0.0);
    vec3 diffuse = diff * lightColor;
    
    vec4 tex = texture(texSampler, fragTexCoord);
    outColor = vec4((ambient + diffuse) * tex.rgb, tex.a);
}