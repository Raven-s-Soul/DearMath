#include "texmath.h"

#include "graphic/graphic.h"
#include "microtex.h"
#include "otf/otf.h"
#include "unimath/font_src.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <cstdio>
#include <unordered_map>

// ---------------------------------------------------------------------------
// Software Graphics2D: affine CTM, flattened paths, nonzero-winding scanline
// fill with 2x vertical supersampling. MicroTeX (GLYPH_RENDER_TYPE=PATH)
// emits glyph outlines as plain path commands, so no font engine is needed.
// ---------------------------------------------------------------------------
namespace
{

using microtex::color;
using microtex::Font;
using microtex::FontStyle;
using microtex::Graphics2D;
using microtex::Rect;
using microtex::sptr;
using microtex::Stroke;
using microtex::TextLayout;

constexpr float kPi = 3.14159265358979323846f;

struct Pt { float x, y; };
using Poly = std::vector<Pt>;

class SoftCanvas final : public Graphics2D
{
public:
    // CTM: device = M * local, M = [a c e; b d f]
    float a_ = 1, b_ = 0, c_ = 0, d_ = 1, e_ = 0, f_ = 0;

    color col_ = microtex::black;
    Stroke stroke_;
    std::vector<float> dash_;
    sptr<Font> font_;
    float fontSize_ = 1.f;

    std::vector<Poly> building_;                                   // raw cmds
    std::unordered_map<int, std::vector<Poly>> pathCache_;         // by path id

    // raster target (public entry via rasterize())
    std::vector<uint8_t> *dst_ = nullptr;
    int W_ = 0, H_ = 0;

    // ---- Graphics2D interface -------------------------------------------
    void setColor(color c) override { col_ = c; }
    color getColor() const override { return col_; }
    void setStroke(const Stroke &s) override { stroke_ = s; }
    const Stroke &getStroke() const override { return stroke_; }
    void setStrokeWidth(float w) override { stroke_.lineWidth = w; }
    void setDash(const std::vector<float> &dash) override { dash_ = dash; }
    std::vector<float> getDash() override { return dash_; }
    sptr<Font> getFont() const override { return font_; }
    void setFont(const sptr<Font> &font) override { font_ = font; }
    float getFontSize() const override { return fontSize_; }
    void setFontSize(float size) override { fontSize_ = size; }

    void translate(float dx, float dy) override
    {
        e_ += a_ * dx + c_ * dy;
        f_ += b_ * dx + d_ * dy;
    }
    void scale(float sx, float sy) override
    {
        a_ *= sx; b_ *= sx; c_ *= sy; d_ *= sy;
    }
    void rotate(float angle) override { rotateAt(angle, 0, 0); }
    void rotate(float angle, float px, float py) override { rotateAt(angle, px, py); }
    void reset() override { a_ = 1; b_ = 0; c_ = 0; d_ = 1; e_ = 0; f_ = 0; }
    float sx() const override { return a_; }
    float sy() const override { return d_; }

    void drawGlyph(std::uint16_t, float, float) override {} // PATH build

    bool beginPath(std::int32_t id) override
    {
        if (pathCache_.count(id))
            return true; // cached; fillPath will replay it
        building_.clear();
        return false;
    }
    void moveTo(float x, float y) override
    {
        building_.emplace_back();
        building_.back().push_back({x, y});
    }
    void lineTo(float x, float y) override
    {
        if (!building_.empty())
            building_.back().push_back({x, y});
    }
    void cubicTo(float x1, float y1, float x2, float y2, float x3, float y3) override
    {
        if (building_.empty()) return;
        Poly &p = building_.back();
        if (p.empty()) return;
        Pt p0 = p.back();
        const int N = 16;
        for (int i = 1; i <= N; ++i)
        {
            float t = float(i) / N, u = 1 - t;
            float x = u*u*u*p0.x + 3*u*u*t*x1 + 3*u*t*t*x2 + t*t*t*x3;
            float y = u*u*u*p0.y + 3*u*u*t*y1 + 3*u*t*t*y2 + t*t*t*y3;
            p.push_back({x, y});
        }
    }
    void quadTo(float x1, float y1, float x2, float y2) override
    {
        if (building_.empty()) return;
        Poly &p = building_.back();
        if (p.empty()) return;
        Pt p0 = p.back();
        const int N = 12;
        for (int i = 1; i <= N; ++i)
        {
            float t = float(i) / N, u = 1 - t;
            float x = u*u*p0.x + 2*u*t*x1 + t*t*x2;
            float y = u*u*p0.y + 2*u*t*y1 + t*t*y2;
            p.push_back({x, y});
        }
    }
    void closePath() override {} // fills close implicitly

    void fillPath(std::int32_t id) override
    {
        const std::vector<Poly> *polys = nullptr;
        auto it = pathCache_.find(id);
        if (it != pathCache_.end())
            polys = &it->second;
        else
        {
            auto &entry = pathCache_[id];
            entry = std::move(building_);
            building_.clear();
            polys = &entry;
        }
        std::vector<Poly> dev;
        dev.reserve(polys->size());
        for (const Poly &p : *polys)
        {
            Poly q;
            q.reserve(p.size());
            for (const Pt &pt : p)
                q.push_back(xform(pt));
            dev.push_back(std::move(q));
        }
        fillPolys(dev);
    }

    void drawLine(float x1, float y1, float x2, float y2) override
    {
        Pt A{x1, y1}, B{x2, y2};
        Pt ax = xform(A), bx = xform(B);
        float dx = bx.x - ax.x, dy = bx.y - ax.y;
        float len = std::hypot(dx, dy);
        if (len < 1e-6f)
            return;
        // Stroke width is given in user (font) units; convert to device px and
        // never go below half a pixel, otherwise thin math rules (fraction bar,
        // sqrt vinculum) fall between scanlines and vanish.
        float sc = std::hypot(a_, b_);
        float hw = std::max(stroke_.lineWidth * sc * 0.5f, 0.5f);
        float nx = -dy / len * hw, ny = dx / len * hw;
        Poly strip = {
            {ax.x + nx, ax.y + ny}, {bx.x + nx, bx.y + ny},
            {bx.x - nx, bx.y - ny}, {ax.x - nx, ax.y - ny},
        };
        fillPolys({strip});
    }
    void drawRect(float x, float y, float w, float h) override
    {
        drawLine(x, y, x + w, y);
        drawLine(x + w, y, x + w, y + h);
        drawLine(x + w, y + h, x, y + h);
        drawLine(x, y + h, x, y);
    }
    void fillRect(float x, float y, float w, float h) override
    {
        Poly r = {xform({x, y}), xform({x + w, y}),
                  xform({x + w, y + h}), xform({x, y + h})};
        fillPolys({r});
    }
    void drawRoundRect(float x, float y, float w, float h, float rx, float ry) override
    {
        fillPolys({roundRectPoly(x, y, w, h, rx, ry)});
    }
    void fillRoundRect(float x, float y, float w, float h, float rx, float ry) override
    {
        fillPolys({roundRectPoly(x, y, w, h, rx, ry)});
    }

    void rasterInto(std::vector<uint8_t> &dst, int W, int H, float ox, float oy)
    {
        dst_ = &dst; W_ = W; H_ = H; ox_ = ox; oy_ = oy;
    }

private:
    float ox_ = 0, oy_ = 0; // unused padding offset (kept for future)

    Pt xform(const Pt &p) const { return {a_*p.x + c_*p.y + e_, b_*p.x + d_*p.y + f_}; }

    void rotateAt(float angle, float px, float py)
    {
        translate(px, py);
        float s = std::sin(angle), co = std::cos(angle);
        float na = a_*co + c_*s, nb = b_*co + d_*s;
        float nc = a_*-s + c_*co, nd = b_*-s + d_*co;
        a_ = na; b_ = nb; c_ = nc; d_ = nd;
        translate(-px, -py);
    }

    Poly roundRectPoly(float x, float y, float w, float h, float rx, float ry)
    {
        Poly p;
        const int N = 8;
        auto arc = [&](float cx, float cy, float a0)
        {
            for (int i = 0; i <= N; ++i)
            {
                float t = a0 + float(i) / N * kPi / 2;
                p.push_back(xform({cx + rx * std::cos(t), cy + ry * std::sin(t)}));
            }
        };
        arc(x + w - rx, y + ry, 0);
        arc(x + w - rx, y + h - ry, kPi / 2);
        arc(x + rx, y + h - ry, kPi);
        arc(x + rx, y + ry, kPi * 3 / 2);
        return p;
    }

    // Nonzero-winding scanline fill, supersampled vertically, partial
    // horizontal coverage at span edges. SS=4 keeps thin math stems sharp.
    void fillPolys(const std::vector<Poly> &polys)
    {
        if (!dst_ || polys.empty())
            return;
        const int SS = 4;
        std::vector<float> cov; // per-pixel accumulation for this fill
        cov.assign((size_t)W_ * H_, 0.f);

        // collect per-subrow crossings across all polys (nonzero winding)
        float minY = 1e9f, maxY = -1e9f;
        for (const Poly &p : polys)
            for (const Pt &q : p)
            {
                minY = std::min(minY, q.y);
                maxY = std::max(maxY, q.y);
            }
        int r0 = std::max(0, (int)std::floor(minY * SS));
        int r1 = std::min(H_ * SS - 1, (int)std::ceil(maxY * SS));
        std::vector<std::pair<float, int>> xs;
        for (int r = r0; r <= r1; ++r)
        {
            float y = (r + 0.5f) / SS;
            xs.clear();
            for (const Poly &p : polys)
            {
                size_t n = p.size();
                // treat every subpath as closed (closing edge last->first)
                for (size_t i = 0; i < n; ++i)
                {
                    const Pt &q0 = p[i], &q1 = p[(i + 1) % n];
                    if ((q0.y <= y && q1.y > y) || (q1.y <= y && q0.y > y))
                    {
                        float t = (y - q0.y) / (q1.y - q0.y);
                        xs.push_back({q0.x + t * (q1.x - q0.x), q1.y > q0.y ? 1 : -1});
                    }
                }
            }
            if (xs.empty())
                continue;
            std::sort(xs.begin(), xs.end());
            int wind = 0;
            for (size_t i = 0; i + 1 < xs.size(); ++i)
            {
                wind += xs[i].second;
                if (wind == 0)
                    continue;
                float x0 = xs[i].first, x1 = xs[i + 1].first;
                if (x1 <= x0)
                    continue;
                int p0 = (int)std::floor(x0), p1 = (int)std::ceil(x1);
                for (int px = std::max(0, p0); px <= std::min(W_ - 1, p1); ++px)
                {
                    float left = std::max(x0, (float)px);
                    float right = std::min(x1, (float)(px + 1));
                    if (right > left)
                        cov[(size_t)px + (size_t)(r / SS) * W_] += (right - left) / SS;
                }
            }
        }

        std::uint8_t A = (col_ >> 24) & 0xFF, R = (col_ >> 16) & 0xFF,
                     G = (col_ >> 8) & 0xFF, B = col_ & 0xFF;
        auto &dst = *dst_;
        for (size_t i = 0; i < cov.size(); ++i)
        {
            float k = std::min(1.f, cov[i]);
            if (k <= 0.f)
                continue;
            size_t o = i * 4;
            std::uint8_t na = (std::uint8_t)(k * A);
            dst[o + 0] = (std::uint8_t)(R * na / 255 + dst[o + 0] * (255 - na) / 255);
            dst[o + 1] = (std::uint8_t)(G * na / 255 + dst[o + 1] * (255 - na) / 255);
            dst[o + 2] = (std::uint8_t)(B * na / 255 + dst[o + 2] * (255 - na) / 255);
            dst[o + 3] = (std::uint8_t)(na + dst[o + 3] * (255 - na) / 255);
        }
    }
};

// ---------------------------------------------------------------------------
// Platform factory: Font is a name wrapper (metrics live inside MicroTeX);
// TextLayout typesets \text runs with our main text font's clm metrics.
// ---------------------------------------------------------------------------
class SoftFont final : public Font
{
public:
    std::string name_;
    explicit SoftFont(std::string n) : name_(std::move(n)) {}
    bool operator==(const Font &f) const override
    {
        auto *o = dynamic_cast<const SoftFont*>(&f);
        return o && o->name_ == name_;
    }
};

class SoftTextLayout final : public TextLayout
{
public:
    SoftTextLayout(const std::string &src, const microtex::Otf &otf, float size)
        : otf_(otf), size_(size)
    {
        // UTF-8 decode to code points.
        const unsigned char *s = (const unsigned char*)src.c_str();
        while (*s)
        {
            c32_t cp = 0;
            if (*s < 0x80) { cp = *s++; }
            else if ((*s >> 5) == 0x6) { cp = (*s++ & 0x1F) << 6; cp |= *s++ & 0x3F; }
            else if ((*s >> 4) == 0xE) { cp = (*s++ & 0x0F) << 12; cp |= (*s++ & 0x3F) << 6; cp |= *s++ & 0x3F; }
            else if ((*s >> 3) == 0x1E) { cp = (*s++ & 0x07) << 18; cp |= (*s++ & 0x3F) << 12; cp |= (*s++ & 0x3F) << 6; cp |= *s++ & 0x3F; }
            else { s++; continue; }
            cps_.push_back(cp);
        }
        em_ = (float)otf_.em();
        adv_ = 0.f;
        for (c32_t cp : cps_)
        {
            const microtex::Glyph *g = otf_.glyphOfUnicode(cp);
            if (g)
                adv_ += (float)g->metrics().width() * size_ / em_;
        }
    }

    void getBounds(Rect &bounds) override
    {
        float asc = (float)otf_.ascent() * size_ / em_;
        float desc = (float)otf_.descent() * size_ / em_;
        bounds = Rect(0, -asc, adv_, asc + desc);
    }

    void draw(Graphics2D &g2, float x, float y) override
    {
        float adv = 0.f;
        for (c32_t cp : cps_)
        {
            const microtex::Glyph *g = otf_.glyphOfUnicode(cp);
            if (!g)
                continue;
            float cell = (float)g->metrics().width() * size_ / em_;
            g2.translate(x + adv, y);
            g->path().draw(g2);
            g2.translate(-(x + adv), -y);
            adv += cell;
        }
    }

private:
    using c32_t = unsigned;
    const microtex::Otf &otf_;
    float size_, em_, adv_ = 0.f;
    std::vector<c32_t> cps_;
};

microtex::Otf *g_mainFont = nullptr; // text (non-math) font for TextLayout

class SoftFactory final : public microtex::PlatformFactory
{
public:
    sptr<Font> createFont(const std::string &file) override
    {
        return std::make_shared<SoftFont>(file);
    }
    sptr<TextLayout> createTextLayout(const std::string &src, FontStyle, float size) override
    {
        if (!g_mainFont)
            g_mainFont = microtex::Otf::fromFile(g_textFontPath.c_str());
        return std::make_shared<SoftTextLayout>(src, *g_mainFont, size);
    }
    std::string g_textFontPath;
};

} // anonymous namespace

// ---------------------------------------------------------------------------
// Public surface
// ---------------------------------------------------------------------------
namespace texmath
{

bool init(const std::string &fontsDir)
{
    static bool done = false;
    if (done)
        return true;
    // MicroTeX loads compiled "clm" files; .clm2 additionally carries the
    // glyph outline paths our software backend fills (PATH render mode).
    std::string mathFont = fontsDir + "/latinmodern-math.clm2";
    std::string textFont = fontsDir + "/texgyredejavu-math.clm2";
    {
        FILE *f = fopen(mathFont.c_str(), "rb");
        if (!f)
            return false;
        fclose(f);
        f = fopen(textFont.c_str(), "rb");
        if (!f)
            return false;
        fclose(f);
    }
    // Heap-allocated on purpose: microtex takes ownership (unique_ptr) and
    // frees it in its static teardown; a static object would be double-destroyed.
    static SoftFactory *heapFactory = nullptr;
    if (!heapFactory)
    {
        heapFactory = new SoftFactory();
        heapFactory->g_textFontPath = textFont;
        microtex::PlatformFactory::registerFactory("dearmath",
            std::unique_ptr<microtex::PlatformFactory>(heapFactory));
    }
    microtex::PlatformFactory::activate("dearmath");
    try
    {
        microtex::MicroTeX::init(microtex::FontSrcFile(mathFont));
        microtex::MicroTeX::addFont(microtex::FontSrcFile(textFont));
        microtex::MicroTeX::setRenderGlyphUsePath(true);
    }
    catch (...)
    {
        return false;
    }
    done = true;
    return true;
}

bool available() { return microtex::MicroTeX::isInited(); }

Image render(const std::string &latex, float fontSizePx, std::uint32_t color, float ss)
{
    Image img;
    if (!available())
        return img;
    if (ss < 1.f)
        ss = 1.f;
    const float renderPx = fontSizePx * ss;
    microtex::Render *r = nullptr;
    try
    {
        r = microtex::MicroTeX::parse(latex, 0, renderPx, 0,
                                      (color)/*ARGB passed through*/, true);
    }
    catch (...)
    {
        return img;
    }
    if (!r)
        return img;
    const int pad = (int)(6 * ss);
    int w = r->getWidth() + 2 * pad;
    int hAsc = r->getHeight();          // above baseline (incl. ratio)
    int hDep = r->getDepth();
    int h = hAsc + hDep + 2 * pad;
    if (w <= 0 || h <= 0 || w > 8000 || h > 8000)
    {
        delete r;
        return img;
    }
    img.width = w;
    img.height = h;
    img.displayScale = ss;
    img.rgba.assign((size_t)w * h * 4, 0);
    SoftCanvas canvas;
    canvas.rasterInto(img.rgba, w, h, 0, 0);
    try
    {
        // Render::draw places the box origin (top of ascent) at (x, y).
        r->draw(canvas, pad, pad);
    }
    catch (...)
    {
        delete r;
        img = Image();
        return img;
    }
    delete r;
    return img;
}

} // namespace texmath
