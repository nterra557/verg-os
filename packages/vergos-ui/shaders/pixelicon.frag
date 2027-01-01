#version 440

// ThemeIcon's picture, drawn at the size it is shown. At 125% or 150%
// most icons sit part of the way between two of the screen's pixels, and
// blending across them blurs every edge. At its own size each pixel of the
// picture goes to one pixel of the screen; while it grows or shrinks it is
// blended as usual.

layout(location = 0) in vec2 place;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    vec2 pictureSize;
    float qt_Opacity;
};
layout(binding = 1) uniform sampler2D picture;

void main()
{
    vec2 across = dFdx(place);
    vec2 down = dFdy(place);
    vec2 at = place;
    if (abs(abs(across.x) - 1.0) < 0.002 && abs(abs(down.y) - 1.0) < 0.002
        && abs(across.y) + abs(down.x) < 0.002) {
        // A little over, so an icon exactly half way always goes the same way.
        at = floor(place + 0.02) + 0.5;
    }
    fragColor = texture(picture, at / pictureSize) * qt_Opacity;
}
