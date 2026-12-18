# bannergen

Builds the HOME Menu banner's 3D model, `meta/banner.cgfx`: icon cards orbiting the title
on their own tilted orbits, over a background. It starts from the one-card model bannertool makes from
`meta/banner.png`, and adds the bones, picture parts and a looping skeletal animation (`COMMON`, keyframed positions) from the
layout in `meta/banner3d.py`. The result is committed, so building the CIA doesn't need any of this.

Needs bannertool, Python 3, the .NET 8 SDK and [SPICA](https://github.com/gdkchan/SPICA) (public domain)
with `spica-align.patch`:

    git clone https://github.com/gdkchan/SPICA meta/bannergen/spica
    git -C meta/bannergen/spica checkout 82acbd63695e4ef8b95a92ce884f25ec1044788f
    git -C meta/bannergen/spica apply ../spica-align.patch
    meta/bannergen/make.sh                  # after python3 meta/make_art.py if the picture changed

The patch makes SPICA start every GPU buffer and texture in the file 128-byte aligned (as bannertool
does; SPICA packed them unaligned), fixes its writing of bone animations (an extra word shifted every
value), reads and writes animation group entries in the 12-word layout HOME Menu banners use (SPICA's
shorter one bound every animated bone to the root on the console), writes an animation's metadata as the
dictionary it is (count and pointer), and lets bannergen use its internal classes.
