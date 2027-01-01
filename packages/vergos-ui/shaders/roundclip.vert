#version 440

// Card.qml: puts the card's picture on whole screen pixels. The picture is
// drawn one to one, so anywhere else it would be blurred, and at 125% or 150%
// most cards sit part of the way between two pixels. Text outside a card is
// moved the same way by Qt itself.

layout(location = 0) in vec4 qt_Vertex;
layout(location = 1) in vec2 qt_MultiTexCoord0;
layout(location = 0) out vec2 qt_TexCoord0;
layout(location = 1) out vec2 place;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    // Real pixels in one of the window's.
    float ratio;
    float radius;
    vec2 itemSize;
    // The picture, a little larger than the card so it is a whole number of
    // real pixels.
    vec2 pictureSize;
    vec2 windowSize;
};

void main()
{
    qt_TexCoord0 = qt_MultiTexCoord0;
    vec2 at = qt_Vertex.xy * pictureSize / max(itemSize, vec2(1.0));
    place = at;
    vec4 position = qt_Matrix * vec4(at, 0.0, 1.0);

    // Only straight onto the window at its own size: not while a dialog
    // grows, and not inside another picture.
    vec2 stretch = vec2(qt_Matrix[0][0], -qt_Matrix[1][1]) * windowSize / 2.0;
    if (abs(stretch.x - 1.0) < 0.001 && abs(stretch.y - 1.0) < 0.001
        && abs(qt_Matrix[0][1]) + abs(qt_Matrix[1][0]) < 0.000001 && position.w == 1.0) {
        vec2 pixel = vec2(position.x + 1.0, 1.0 - position.y) / 2.0 * windowSize * ratio;
        pixel = floor(pixel + 0.5) / ratio / windowSize * 2.0;
        position.xy = vec2(pixel.x - 1.0, 1.0 - pixel.y);
    }
    gl_Position = position;
}
