#pragma once

#include <functional>
#include <string>
#include <vector>

// Dependency-free plot export: samples a function on [xmin, xmax], draws
// axes + curve into an RGB8 buffer, and writes a real PNG (stored-block
// deflate, hand-rolled CRC32/Adler32). Used by the CLI (--plot file.png,
// no display needed) and by the GUI export button.

namespace plot
{

struct Range
{
    double xmin = -10.0, xmax = 10.0;
    int width = 960, height = 640;
    bool trig = false; // vertical grid at multiples of pi (sin/cos/tan plots)
};

// Fills an RGB8 row-major buffer (size width*height*3). Colors: dark panel,
// light grid, orange curve; NaN/inf samples lift the pen (no connectors
// across breaks). Returns false + error on bad parameters.
bool renderCurve(const std::vector<double> &ys, // sampled on Range, inclusive ends
                 const Range &r,
                 std::vector<unsigned char> &rgb,
                 std::string &error);

// Writes the RGB8 buffer as a PNG file at `path`.
bool writePng(const std::string &path,
              const std::vector<unsigned char> &rgb,
              int width, int height,
              std::string &error);

// Convenience: sample f over the range, render, and save. `f` must tolerate
// any x (return NaN outside its domain).
bool saveCurvePng(const std::string &path,
                  const std::function<double(double)> &f,
                  const Range &r,
                  std::string &error);

} // namespace plot
