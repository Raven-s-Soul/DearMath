#include "plotpng.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <limits>

namespace plot
{

namespace
{

constexpr unsigned char BG_R = 16, BG_G = 20, BG_B = 24;
constexpr unsigned char GRID_R = 42, GRID_G = 48, GRID_B = 56;
constexpr unsigned char AXIS_R = 96, AXIS_G = 104, AXIS_B = 116;
constexpr unsigned char CURVE_R = 255, CURVE_G = 150, CURVE_B = 60;

void putPixel(std::vector<unsigned char> &rgb, int w, int h, int x, int y,
              unsigned char r, unsigned char g, unsigned char b)
{
    if (x < 0 || y < 0 || x >= w || y >= h)
        return;
    size_t i = (size_t)y * w * 3 + (size_t)x * 3;
    rgb[i] = r;
    rgb[i + 1] = g;
    rgb[i + 2] = b;
}

// Thick-ish segment between two pixel points (one point per column, so a
// simple vertical walk between neighbouring columns is enough).
void drawSegment(std::vector<unsigned char> &rgb, int w, int h,
                 double x0, double y0, double x1, double y1)
{
    // Steps follow the longer axis so steep (near-vertical) spans stay solid.
    const int steps = (int)std::max(1.0, std::max(std::abs(x1 - x0), std::abs(y1 - y0)));
    for (int s = 0; s <= steps; ++s)
    {
        double t = double(s) / steps;
        int px = int(std::llround(x0 + (x1 - x0) * t));
        int py = int(std::llround(y0 + (y1 - y0) * t));
        putPixel(rgb, w, h, px, py, CURVE_R, CURVE_G, CURVE_B);
        putPixel(rgb, w, h, px, py + 1, CURVE_R, CURVE_G, CURVE_B);
    }
}

// "Nice" grid step: 1/2/5 * 10^k near span/target.
double niceStep(double span, int target)
{
    if (span <= 0.0)
        return 1.0;
    double raw = span / double(target);
    double pow10 = std::pow(10.0, std::floor(std::log10(raw)));
    double m = raw / pow10;
    double nice = (m >= 5.0) ? 5.0 : (m >= 2.0) ? 2.0 : 1.0;
    return nice * pow10;
}

// ------------------------------------------------------------- PNG output

void appendBE32(std::vector<unsigned char> &v, unsigned x)
{
    v.push_back(static_cast<unsigned char>(x >> 24));
    v.push_back(static_cast<unsigned char>(x >> 16));
    v.push_back(static_cast<unsigned char>(x >> 8));
    v.push_back(static_cast<unsigned char>(x));
}

unsigned char *crcTable()
{
    static unsigned char table[256 * 4];
    static bool built = false;
    if (!built)
    {
        for (int n = 0; n < 256; ++n)
        {
            unsigned c = unsigned(n);
            for (int k = 0; k < 8; ++k)
                c = (c & 1) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
            std::memcpy(table + n * 4, &c, 4);
        }
        built = true;
    }
    return table;
}

unsigned crc32Of(const unsigned char *data, size_t len)
{
    const unsigned char *table = crcTable();
    unsigned c = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; ++i)
    {
        unsigned idx = (c ^ data[i]) & 0xFFu;
        unsigned t;
        std::memcpy(&t, table + idx * 4, 4);
        c = (c >> 8) ^ t;
    }
    return c ^ 0xFFFFFFFFu;
}

void writeChunk(std::ofstream &out, const char *type,
                const std::vector<unsigned char> &data)
{
    unsigned len = unsigned(data.size());
    char lenBuf[4] = {char(len >> 24), char(len >> 16), char(len >> 8), char(len)};
    out.write(lenBuf, 4);
    out.write(type, 4);
    if (!data.empty())
        out.write(reinterpret_cast<const char *>(data.data()), std::streamsize(data.size()));
    std::vector<unsigned char> crcIn(type, type + 4);
    crcIn.insert(crcIn.end(), data.begin(), data.end());
    unsigned crc = crc32Of(crcIn.data(), crcIn.size());
    char crcBuf[4] = {char(crc >> 24), char(crc >> 16), char(crc >> 8), char(crc)};
    out.write(crcBuf, 4);
}

// zlib stream of "stored" (uncompressed) deflate blocks: portable, larger
// files, zero dependencies.
std::vector<unsigned char> zlibStored(const std::vector<unsigned char> &raw)
{
    std::vector<unsigned char> out;
    out.push_back(0x78); // CMF: deflate, 32K window
    out.push_back(0x01); // FLG: no preset dict, fastest
    size_t pos = 0;
    while (pos < raw.size() || pos == 0)
    {
        size_t n = raw.size() - pos;
        bool last = n >= 65535 ? false : true;
        if (n > 65535)
            n = 65535;
        out.push_back(last ? 1 : 0);
        unsigned short n16 = static_cast<unsigned short>(n);
        unsigned short inv = static_cast<unsigned short>(~n16);
        out.push_back(static_cast<unsigned char>(n16));
        out.push_back(static_cast<unsigned char>(n16 >> 8));
        out.push_back(static_cast<unsigned char>(inv));
        out.push_back(static_cast<unsigned char>(inv >> 8));
        out.insert(out.end(), raw.begin() + pos, raw.begin() + pos + n);
        pos += n;
        if (pos >= raw.size())
            break;
    }
    // Adler-32 over the raw data (big-endian).
    unsigned a = 1, b = 0;
    for (unsigned char x : raw)
    {
        a = (a + x) % 65521;
        b = (b + a) % 65521;
    }
    appendBE32(out, (b << 16) | a);
    return out;
}

} // namespace

bool renderCurve(const std::vector<double> &ys, const Range &r,
                 std::vector<unsigned char> &rgb, std::string &error)
{
    if (r.width < 8 || r.height < 8 || r.xmax <= r.xmin)
    {
        error = "plot range/size too small";
        return false;
    }
    if ((int)ys.size() != r.width)
    {
        error = "expected one sample per pixel column";
        return false;
    }

    // Robust y-window: finite samples only, then clamp outliers with the
    // interquartile-ish trick so a single spike cannot flatten everything.
    std::vector<double> finite;
    for (double y : ys)
        if (std::isfinite(y))
            finite.push_back(y);
    if (finite.empty())
    {
        error = "no finite samples in range";
        return false;
    }
    std::sort(finite.begin(), finite.end());
    double lo = finite.front(), hi = finite.back();
    double q1 = finite[finite.size() / 4];
    double q3 = finite[(finite.size() * 3) / 4];
    double spread = hi - lo;
    double iqr = q3 - q1;
    if (iqr > 0.0 && spread > 40.0 * iqr) // heavy outlier population:
    {                                     // window on [q1-4iqr, q3+4iqr]
        double lo2 = q1 - 4.0 * iqr;
        double hi2 = q3 + 4.0 * iqr;
        size_t i0 = size_t(std::lower_bound(finite.begin(), finite.end(), lo2) - finite.begin());
        size_t i1 = size_t(std::upper_bound(finite.begin(), finite.end(), hi2) - finite.begin());
        if (i1 > i0)
        {
            lo = finite[i0];
            hi = std::min(hi, hi2);
        }
    }
    if (hi - lo < 1e-12)
    {
        lo -= 1.0;
        hi += 1.0;
    }
    double pad = 0.08 * (hi - lo);
    lo -= pad;
    hi += pad;

    const int w = r.width, h = r.height;
    rgb.assign(size_t(w) * h * 3, 0);
    for (size_t i = 0; i < rgb.size(); i += 3)
    {
        rgb[i] = BG_R;
        rgb[i + 1] = BG_G;
        rgb[i + 2] = BG_B;
    }

    auto toPxX = [&](double x) { return (x - r.xmin) / (r.xmax - r.xmin) * (w - 1); };
    auto toPxY = [&](double y) { return (h - 1) - (y - lo) / (hi - lo) * (h - 1); };

    // Grid: vertical lines at nice x steps, horizontal at nice y steps.
    // Trig range: use the pi family so gridlines land on exact multiples.
    double xstep = niceStep(r.xmax - r.xmin, 10);
    if (r.trig)
    {
        static const double fam[] = {1.0 / 12, 1.0 / 6, 1.0 / 4, 1.0 / 3, 1.0 / 2, 1.0,
                                     2.0, 4.0, 8.0, 16.0, 32.0, 64.0};
        const double want = (r.xmax - r.xmin) / 10.0 / 3.14159265358979323846;
        double best = fam[0], err = 1e30;
        for (double m : fam)
        {
            double e = std::fabs(std::log(m / want));
            if (e < err) { err = e; best = m; }
        }
        xstep = 3.14159265358979323846 * best;
    }
    for (double gx = std::ceil(r.xmin / xstep) * xstep; gx <= r.xmax; gx += xstep)
    {
        bool axis = std::abs(gx) < xstep * 0.01;
        int px = int(std::llround(toPxX(gx)));
        unsigned char cr = axis ? AXIS_R : GRID_R, cg = axis ? AXIS_G : GRID_G, cb = axis ? AXIS_B : GRID_B;
        for (int y = 0; y < h; ++y)
            putPixel(rgb, w, h, px, y, cr, cg, cb);
    }
    double ystep = niceStep(hi - lo, 8);
    for (double gy = std::ceil(lo / ystep) * ystep; gy <= hi; gy += ystep)
    {
        bool axis = std::abs(gy) < ystep * 0.01;
        int py = int(std::llround(toPxY(gy)));
        unsigned char cr = axis ? AXIS_R : GRID_R, cg = axis ? AXIS_G : GRID_G, cb = axis ? AXIS_B : GRID_B;
        for (int x = 0; x < w; ++x)
            putPixel(rgb, w, h, x, py, cr, cg, cb);
    }

    // Curve with pen lifts: NaN/inf or jumps past 3 full panels break the
    // line (asymptotes never get a vertical connector).
    double jumpLimit = 3.0 * (hi - lo);
    bool pen = false;
    double pxPrev = 0, pyPrev = 0;
    for (int i = 0; i < w; ++i)
    {
        double y = ys[size_t(i)];
        if (!std::isfinite(y))
        {
            pen = false;
            continue;
        }
        double px = toPxX(r.xmin + (r.xmax - r.xmin) * double(i) / double(w - 1));
        double py = toPxY(y);
        if (pen && std::abs(py - pyPrev) > jumpLimit / (hi - lo) * (h - 1))
            pen = false; // asymptote jump in pixel space
        if (pen)
            drawSegment(rgb, w, h, pxPrev, pyPrev, px, py);
        pxPrev = px;
        pyPrev = py;
        pen = true;
    }
    return true;
}

bool writePng(const std::string &path, const std::vector<unsigned char> &rgb,
              int width, int height, std::string &error)
{
    if (width <= 0 || height <= 0 || rgb.size() != size_t(width) * height * 3)
    {
        error = "bad image buffer";
        return false;
    }
    std::ofstream out(path, std::ios::binary);
    if (!out)
    {
        error = "cannot open '" + path + "' for writing";
        return false;
    }
    out.write("\x89PNG\r\n\x1a\n", 8);

    std::vector<unsigned char> ihdr;
    appendBE32(ihdr, unsigned(width));
    appendBE32(ihdr, unsigned(height));
    ihdr.push_back(8);  // bit depth
    ihdr.push_back(2);  // color type: truecolor RGB
    ihdr.push_back(0);  // compression
    ihdr.push_back(0);  // filter
    ihdr.push_back(0);  // interlace
    writeChunk(out, "IHDR", ihdr);

    // Scanlines with filter byte 0 (None).
    std::vector<unsigned char> raw;
    raw.reserve(size_t(height) * (1 + size_t(width) * 3));
    for (int y = 0; y < height; ++y)
    {
        raw.push_back(0);
        const unsigned char *row = rgb.data() + size_t(y) * width * 3;
        raw.insert(raw.end(), row, row + size_t(width) * 3);
    }
    std::vector<unsigned char> idat = zlibStored(raw);
    writeChunk(out, "IDAT", idat);
    writeChunk(out, "IEND", {});
    if (!out)
    {
        error = "write failed";
        return false;
    }
    return true;
}

bool saveCurvePng(const std::string &path, const std::function<double(double)> &f,
                  const Range &r, std::string &error)
{
    std::vector<double> ys(size_t(r.width));
    for (int i = 0; i < r.width; ++i)
        ys[size_t(i)] = f(r.xmin + (r.xmax - r.xmin) * double(i) / double(r.width - 1));
    std::vector<unsigned char> rgb;
    if (!renderCurve(ys, r, rgb, error))
        return false;
    return writePng(path, rgb, r.width, r.height, error);
}

} // namespace plot
