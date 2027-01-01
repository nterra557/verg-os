#version 440

// Card.qml: the card's picture with its corners cut round.

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 1) in vec2 place;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float ratio;
    float radius;
    vec2 itemSize;
    vec2 pictureSize;
    vec2 windowSize;
};
layout(binding = 1) uniform sampler2D source;

void main()
{
    vec2 halfSize = itemSize / 2.0;
    vec2 q = abs(place - halfSize) - halfSize + radius;
    float edge = min(max(q.x, q.y), 0.0) + length(max(q, vec2(0.0))) - radius;
    fragColor = texture(source, qt_TexCoord0) * clamp(0.5 - edge * ratio, 0.0, 1.0) * qt_Opacity;
}
