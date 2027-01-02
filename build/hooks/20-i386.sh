# wine32 and other 32-bit packages need the i386 architecture on the
# installed system, not only while the image is being built.
dpkg --add-architecture i386
