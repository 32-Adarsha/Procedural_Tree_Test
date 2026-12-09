#pragma once

// Shaders for the viewer. The vertex shader only applies the model rotation
// (no camera), and the fragment shader uses a few brightness steps instead
// of smooth lighting, which gives the tree a cartoon look.
// (#version must be the very first thing in a shader source.)

inline constexpr const char *kTreeVertexShader = R"(#version 330 core
layout (location = 0) in vec3 aPos;
layout (location = 1) in vec3 aColor;
layout (location = 2) in vec3 aNormal;
uniform mat4 model;
out vec3 FragPos;
out vec3 Normal;
out vec3 Color;
void main()
{
   gl_Position = model * vec4(aPos, 1.0);
   FragPos = vec3(model * vec4(aPos, 1.0));
   Normal = mat3(transpose(inverse(model))) * aNormal;
   Color = aColor;
}
)";

inline constexpr const char *kTreeFragmentShader = R"(#version 330 core
out vec4 FragColor;
in vec3 FragPos;
in vec3 Normal;
in vec3 Color;
uniform vec3 lightPos;
void main()
{
   vec3 norm = normalize(Normal);
   vec3 lightDir = normalize(lightPos - FragPos);
   float diff = max(dot(norm, lightDir), 0.0);
   float intensity;
   if (diff > 0.95) intensity = 1.0;
   else if (diff > 0.5) intensity = 0.7;
   else if (diff > 0.25) intensity = 0.4;
   else intensity = 0.2;
   FragColor = vec4(intensity * Color, 1.0);
}
)";
