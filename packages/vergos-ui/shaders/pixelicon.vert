#version 440

layout(location = 0) in vec4 vertex;
layout(location = 1) in vec2 texCoord;
layout(location = 0) out vec2 place;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    vec2 pictureSize;
    float qt_Opacity;
};

out gl_PerVertex { vec4 gl_Position; };

void main()
{
    place = texCoord * pictureSize;
    gl_Position = qt_Matrix * vertex;
}
