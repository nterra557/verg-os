#version 440

// Tile.qml: a picture filling its tile with the corners cut round, drawn in
// one go without a layer for every tile.

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float ratio;
    float radius;
    vec2 itemSize;
    // Of the picture, for leaving off evenly what sticks out.
    vec2 pictureSize;
};
layout(binding = 1) uniform sampler2D source;

void main()
{
    vec2 place = qt_TexCoord0 * itemSize;
    vec2 halfSize = itemSize / 2.0;
    vec2 q = abs(place - halfSize) - halfSize + radius;
    float edge = min(max(q.x, q.y), 0.0) + length(max(q, vec2(0.0))) - radius;
    vec2 fill = itemSize / max(pictureSize, vec2(1.0));
    vec2 part = fill / max(fill.x, fill.y);
    fragColor = texture(source, (qt_TexCoord0 - 0.5) * part + 0.5) * clamp(0.5 - edge * ratio, 0.0, 1.0) * qt_Opacity;
}
