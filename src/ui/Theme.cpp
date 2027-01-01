#include "Theme.hpp"
#include "logo.hpp"

#include <FL/Fl.H>
#include <FL/Fl_Graphics_Driver.H>
#include <FL/Fl_PNG_Image.H>
#include <FL/Fl_Widget.H>
#include <FL/fl_draw.H>
#include <FL/platform.H>

#include <algorithm>
#include <cmath>

namespace theme {
namespace {

bool keyboardUsed = false;

int trackKeyboard(int event, Fl_Window* window)
{
    const bool before = keyboardUsed;
    if (event == FL_KEYBOARD) {
        const int key = Fl::event_key();
        if (key == FL_Tab || (key >= FL_Left && key <= FL_Down)) keyboardUsed = true;
    } else if (event == FL_PUSH) {
        keyboardUsed = false;
    }
    if (before != keyboardUsed && Fl::focus()) Fl::focus()->redraw();
    return Fl::handle_(event, window);
}

double scale() { return fl_graphics_driver->scale(); }
int device(int v) { return static_cast<int>(std::floor(v * scale() + 1e-6)); }  // the way FLTK rounds

struct Premultiplied {
    double r, g, b, a;  ///< 0..1
};

Premultiplied premultiply(Fl_Color color, double alpha)
{
    uchar r, g, b;
    Fl::get_color(color, r, g, b);
    return {r / 255.0 * alpha, g / 255.0 * alpha, b / 255.0 * alpha, alpha};
}

Premultiplied mix(const Premultiplied& a, const Premultiplied& b, double t)
{
    return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t};
}

/// Blends a rectangle of device pixels over the current drawing surface. GDI has no antialiasing and FLTK
/// rounds GDI+ vertices to whole units, so shapes are computed per pixel from their distance function.
template <class PixelAt>
void blend(int x, int y, int w, int h, PixelAt pixelAt)
{
    if (w <= 0 || h <= 0) return;
    const HDC target = fl_win32_gc();
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = w;
    info.bmiHeader.biHeight = -h;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    const HBITMAP bitmap = CreateDIBSection(target, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!bitmap) return;

    auto* out = static_cast<std::uint32_t*>(bits);
    const auto byte = [](double v) { return static_cast<std::uint32_t>(std::clamp(v, 0.0, 1.0) * 255 + 0.5); };
    for (int row = 0; row < h; ++row)
        for (int col = 0; col < w; ++col) {
            const Premultiplied p = pixelAt(x + col + 0.5, y + row + 0.5);
            *out++ = byte(p.a) << 24 | byte(p.r) << 16 | byte(p.g) << 8 | byte(p.b);
        }

    const HDC source = CreateCompatibleDC(target);
    const HGDIOBJ previous = SelectObject(source, bitmap);
    GdiAlphaBlend(target, x, y, w, h, source, 0, 0, w, h, BLENDFUNCTION{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA});
    SelectObject(source, previous);
    DeleteDC(source);
    DeleteObject(bitmap);
}

/// Signed distance to a rounded rectangle, in device pixels.
struct RoundedShape {
    RoundedShape(int x, int y, int w, int h, double r)
        : left(device(x)), top(device(y)), width(device(x + w) - left), height(device(y + h) - top),
          radius(std::min({r * scale(), width / 2.0, height / 2.0}))
    {}
    double distance(double px, double py) const
    {
        const double qx = std::abs(px - left - width / 2.0) - width / 2.0 + radius;
        const double qy = std::abs(py - top - height / 2.0) - height / 2.0 + radius;
        return std::hypot(std::max(qx, 0.0), std::max(qy, 0.0)) + std::min(std::max(qx, qy), 0.0) - radius;
    }
    int left, top, width, height;
    double radius;
};

double coverage(double distance) { return std::clamp(0.5 - distance, 0.0, 1.0); }

template <class Distance>
void strokeCircle(double cx, double cy, double radius, double thickness, Distance colorAt)
{
    const double s = scale(), x = cx * s, y = cy * s, r = radius * s, half = thickness * s / 2;
    const int left = static_cast<int>(std::floor(x - r - half - 1)), top = static_cast<int>(std::floor(y - r - half - 1));
    const int size = static_cast<int>(std::ceil(2 * (r + half + 1))) + 1;
    blend(left, top, size, size, [&](double px, double py) {
        const double dx = px - x, dy = py - y;
        return colorAt(coverage(std::abs(std::hypot(dx, dy) - r) - half), std::atan2(dy, dx));
    });
}

std::size_t utf8Before(const std::string& s, std::size_t at)
{
    while (at > 0 && at < s.size() && (s[at] & 0xC0) == 0x80) --at;
    return at;
}
std::size_t utf8After(const std::string& s, std::size_t at)
{
    while (at < s.size() && (s[at] & 0xC0) == 0x80) ++at;
    return at;
}

/// The logo reduced to the wanted number of device pixels by averaging, which stays smooth at any ratio.
class LogoImage {
public:
    LogoImage()
    {
        const Picture png = getLogo();
        const Fl_PNG_Image image(nullptr, png.pointer, static_cast<int>(png.size));
        if (image.fail() || image.d() != 4) return;
        width_ = image.data_w();
        height_ = image.data_h();
        const auto* data = reinterpret_cast<const uchar*>(image.data()[0]);
        const int stride = image.ld() ? image.ld() : width_ * 4;
        for (int y = 0; y < height_; ++y)
            for (int x = 0; x < width_; ++x) {
                const uchar* p = data + y * stride + x * 4;
                const double a = p[3] / 255.0;
                pixels_.push_back({p[0] / 255.0 * a, p[1] / 255.0 * a, p[2] / 255.0 * a, a});
            }
    }

    const std::vector<Premultiplied>& scaled(int size)
    {
        if (size == size_) return scaled_;
        size_ = size;
        scaled_.assign(static_cast<std::size_t>(size) * size, {});
        if (pixels_.empty()) return scaled_;
        for (int y = 0; y < size; ++y)
            for (int x = 0; x < size; ++x) scaled_[y * size + x] = average(x, y);
        return scaled_;
    }

private:
    Premultiplied average(int x, int y) const
    {
        const double stepX = double(width_) / size_, stepY = double(height_) / size_;
        const double x0 = x * stepX, x1 = x0 + stepX, y0 = y * stepY, y1 = y0 + stepY;
        Premultiplied sum{};
        double total = 0;
        for (int sy = int(y0); sy < std::min<double>(height_, y1); ++sy)
            for (int sx = int(x0); sx < std::min<double>(width_, x1); ++sx) {
                const double weight = (std::min(x1, sx + 1.0) - std::max(x0, double(sx))) *
                                      (std::min(y1, sy + 1.0) - std::max(y0, double(sy)));
                const auto& p = pixels_[sy * width_ + sx];
                sum = {sum.r + p.r * weight, sum.g + p.g * weight, sum.b + p.b * weight, sum.a + p.a * weight};
                total += weight;
            }
        return {sum.r / total, sum.g / total, sum.b / total, sum.a / total};
    }

    int width_ = 0, height_ = 0, size_ = 0;
    std::vector<Premultiplied> pixels_, scaled_;
};

}  // namespace

void initialise()
{
    Fl::set_font(FL_HELVETICA, " Segoe UI");
    Fl::set_font(FL_HELVETICA_BOLD, "BSegoe UI");
    Fl::background(255, 255, 255);
    Fl::background2(255, 255, 255);
    Fl::set_color(FL_SELECTION_COLOR, 0x4F, 0x4B, 0x9E);
    Fl::keyboard_screen_scaling(0);
    Fl::event_dispatch(trackKeyboard);
}

bool focusVisible() { return keyboardUsed; }

int textWidth(const std::string& text, const TextStyle& style)
{
    fl_font(style.font, style.size);
    return static_cast<int>(std::ceil(fl_width(text.c_str())));
}

int wrappedHeight(const std::string& text, const TextStyle& style, int width)
{
    if (text.empty()) return 0;
    fl_font(style.font, style.size);
    int w = width, h = 0;
    fl_measure(text.c_str(), w, h, 0);
    return h;
}

std::string fitText(const std::string& text, const TextStyle& style, int width, Ellipsis where)
{
    if (textWidth(text, style) <= width) return text;
    static const std::string dots = "\xE2\x80\xA6";
    const auto shortened = [&](std::size_t keep) {
        const std::size_t head = where == Ellipsis::End ? keep : keep / 2;
        const std::size_t tail = where == Ellipsis::End ? 0 : keep - head;
        return text.substr(0, utf8Before(text, head)) + dots +
               (tail ? text.substr(utf8After(text, text.size() - tail)) : std::string());
    };
    std::size_t low = 0, high = text.size();
    while (low + 1 < high) {
        const std::size_t middle = (low + high) / 2;
        (textWidth(shortened(middle), style) <= width ? low : high) = middle;
    }
    return shortened(low);
}

void drawText(const std::string& text, int x, int y, int w, int h, const TextStyle& style, Fl_Align align)
{
    fl_font(style.font, style.size);
    fl_color(style.color);
    fl_draw(text.c_str(), x, y, w, h, align, nullptr, 0);
}

void roundedRect(int x, int y, int w, int h, double radius, Fl_Color fill, double opacity)
{
    const RoundedShape shape(x, y, w, h, radius);
    blend(shape.left, shape.top, shape.width, shape.height,
          [&](double px, double py) { return premultiply(fill, coverage(shape.distance(px, py)) * opacity); });
}

void roundedFrame(int x, int y, int w, int h, double radius, Fl_Color fill, Fl_Color border, double thickness)
{
    const RoundedShape shape(x, y, w, h, radius);
    const double line = std::max(1.0, std::round(thickness * scale()));
    blend(shape.left, shape.top, shape.width, shape.height, [&](double px, double py) {
        const double d = shape.distance(px, py), a = coverage(d);
        return mix(premultiply(border, a), premultiply(fill, a), coverage(d + line));
    });
}

void ring(double cx, double cy, double radius, double thickness, Fl_Color color, double opacity)
{
    strokeCircle(cx, cy, radius, thickness, [&](double c, double) { return premultiply(color, c * opacity); });
}

void spinner(double cx, double cy, double radius, double turn, Fl_Color color)
{
    constexpr double kTwoPi = 6.283185307179586;
    strokeCircle(cx, cy, radius, 3, [&](double c, double angle) {
        double behind = turn - angle / kTwoPi;  // 0 at the head of the arc, 1 a full turn behind it
        behind -= std::floor(behind);
        return premultiply(color, c * std::max(0.12, 1 - behind * 1.3));
    });
}

void polyline(const std::vector<Point>& points, double thickness, Fl_Color color)
{
    const double s = scale(), half = thickness * s / 2;
    double left = 1e9, top = 1e9, right = -1e9, bottom = -1e9;
    for (const auto& [x, y] : points) {
        left = std::min(left, x * s);
        right = std::max(right, x * s);
        top = std::min(top, y * s);
        bottom = std::max(bottom, y * s);
    }
    const int x0 = static_cast<int>(std::floor(left - half - 1)), y0 = static_cast<int>(std::floor(top - half - 1));
    const int x1 = static_cast<int>(std::ceil(right + half + 1)), y1 = static_cast<int>(std::ceil(bottom + half + 1));
    blend(x0, y0, x1 - x0, y1 - y0, [&](double px, double py) {
        double nearest = 1e9;
        for (std::size_t i = 1; i < points.size(); ++i) {
            const double ax = points[i - 1].first * s, ay = points[i - 1].second * s;
            const double dx = points[i].first * s - ax, dy = points[i].second * s - ay;
            const double length = std::max(dx * dx + dy * dy, 1e-9);
            const double t = std::clamp(((px - ax) * dx + (py - ay) * dy) / length, 0.0, 1.0);
            nearest = std::min(nearest, std::hypot(px - ax - t * dx, py - ay - t * dy));
        }
        return premultiply(color, coverage(nearest - half));
    });
}

void check(double cx, double cy, double size, double thickness, Fl_Color color)
{
    polyline({{cx - size * 0.42, cy + size * 0.02}, {cx - size * 0.1, cy + size * 0.32}, {cx + size * 0.44, cy - size * 0.3}},
             thickness, color);
}

void shadow(int x, int y, int w, int h, double radius)
{
    constexpr int kSpread = 16;
    const RoundedShape shape(x, y + 4, w, h, radius);
    const int spread = device(kSpread);
    blend(shape.left - spread, shape.top - spread, shape.width + 2 * spread, shape.height + 2 * spread,
          [&](double px, double py) {
              const double t = std::clamp(1 - shape.distance(px, py) / spread, 0.0, 1.0);
              return premultiply(kNavy, 0.16 * t * t);
          });
}

void sidebarBackground(int x, int y, int w, int h)
{
    const double height = kWindowHeight * scale();
    const Premultiplied top = premultiply(kBrand, 1), bottom = premultiply(kNavy, 1);
    blend(device(x), device(y), device(x + w) - device(x), device(y + h) - device(y),
          [&](double, double py) { return mix(top, bottom, std::clamp(py / height, 0.0, 1.0)); });
}

void logo(int x, int y, int size)
{
    static LogoImage image;
    const int left = device(x), top = device(y), side = device(size);
    const auto& pixels = image.scaled(side);
    blend(left, top, side, side,
          [&](double px, double py) { return pixels[(int(py) - top) * std::size_t(side) + (int(px) - left)]; });
}

}  // namespace theme
