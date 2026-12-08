#pragma once

#include <cstdint>
#include <string>
#include <vector>

// LaTeX typesetting via vendored MicroTeX (external/microtex), rendered with
// a dependency-free software backend (affine transforms + scanline path
// fill) into an RGBA buffer. The same surface feeds GUI textures and the
// headless CLI export; no FreeType/Qt/GTK anywhere.
namespace texmath
{

// Load fonts and initialize the MicroTeX context. fontsDir must contain
// the MicroTeX math font (latinmodern-math.*) and text font
// (texgyredejavu-math.*). Idempotent; returns false if fonts are missing.
bool init(const std::string &fontsDir);

bool available();

struct Image
{
    int width = 0;
    int height = 0;
    std::vector<uint8_t> rgba; // width*height*4, top-down, premultiplied not used
};

// Render one LaTeX formula (no $ delimiters). fontSizePx is the text size.
// color is 0xAARRGGBB. Returns an empty image on parse failure.
Image render(const std::string &latex, float fontSizePx, std::uint32_t color = 0xFFFFFFFFu);

} // namespace texmath
