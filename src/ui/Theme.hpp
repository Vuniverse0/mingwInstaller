#pragma once
#include <FL/Enumerations.H>

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

/// Colours, fonts, sizes and the few drawing operations every widget is built from.
namespace theme {

constexpr Fl_Color rgb(std::uint32_t hex) { return static_cast<Fl_Color>(hex << 8); }

constexpr Fl_Color kWhite = rgb(0xFFFFFF);
constexpr Fl_Color kInk = rgb(0x1C1B33);
constexpr Fl_Color kMuted = rgb(0x605F76);
constexpr Fl_Color kDisabledText = rgb(0x9796A8);
constexpr Fl_Color kBorder = rgb(0xC9C8D6);
constexpr Fl_Color kBorderHover = rgb(0x9C9ABD);
constexpr Fl_Color kTrack = rgb(0xEEEDF5);
constexpr Fl_Color kHover = rgb(0xF5F4FB);
constexpr Fl_Color kPressed = rgb(0xE8E7F4);
constexpr Fl_Color kBrand = rgb(0x4F4B9E);
constexpr Fl_Color kBrandHover = rgb(0x433F8C);
constexpr Fl_Color kBrandPressed = rgb(0x353172);
constexpr Fl_Color kBrandTint = rgb(0xD9D7EE);
constexpr Fl_Color kNavy = rgb(0x1A1838);
constexpr Fl_Color kSuccess = rgb(0x1F7A4D);
constexpr Fl_Color kSuccessTint = rgb(0xE4F4EB);
constexpr Fl_Color kWarning = rgb(0x8A5300);
constexpr Fl_Color kWarningTint = rgb(0xFDF3DF);
constexpr Fl_Color kError = rgb(0xB3261E);
constexpr Fl_Color kErrorTint = rgb(0xFCECEB);

constexpr int kWindowWidth = 880;
constexpr int kWindowHeight = 560;
constexpr int kSidebarWidth = 232;
constexpr int kMargin = 40;
constexpr int kContentX = kSidebarWidth + kMargin;
constexpr int kContentWidth = kWindowWidth - kContentX - kMargin;
constexpr int kControlHeight = 36;
constexpr int kRadius = 6;

struct TextStyle {
    Fl_Font font = FL_HELVETICA;
    int size = 14;
    Fl_Color color = kInk;
};
constexpr TextStyle kHeading{FL_HELVETICA_BOLD, 26, kInk};
constexpr TextStyle kStrong{FL_HELVETICA_BOLD, 14, kInk};
constexpr TextStyle kBody{FL_HELVETICA, 14, kInk};
constexpr TextStyle kSecondary{FL_HELVETICA, 14, kMuted};
constexpr TextStyle kSmall{FL_HELVETICA, 12, kMuted};

/// Fonts and FLTK defaults. Call once before the first window is created.
void initialise();

/// True once the user navigates with the keyboard; focus rings are drawn only then.
bool focusVisible();

enum class Ellipsis { End, Middle };
int textWidth(const std::string& text, const TextStyle& style);
int wrappedHeight(const std::string& text, const TextStyle& style, int width);
std::string fitText(const std::string& text, const TextStyle& style, int width, Ellipsis where = Ellipsis::End);
void drawText(const std::string& text, int x, int y, int w, int h, const TextStyle& style,
              Fl_Align align = FL_ALIGN_LEFT);

// ---- Antialiased shapes. Coordinates are FLTK units; they are drawn at the real screen resolution.
using Point = std::pair<double, double>;
void roundedRect(int x, int y, int w, int h, double radius, Fl_Color fill, double opacity = 1);
void roundedFrame(int x, int y, int w, int h, double radius, Fl_Color fill, Fl_Color border, double thickness = 1);
void ring(double cx, double cy, double radius, double thickness, Fl_Color color, double opacity = 1);
void polyline(const std::vector<Point>& points, double thickness, Fl_Color color);
void check(double cx, double cy, double size, double thickness, Fl_Color color);
void spinner(double cx, double cy, double radius, double turn, Fl_Color color);
void shadow(int x, int y, int w, int h, double radius);
void sidebarBackground(int x, int y, int w, int h);  ///< the part of the brand gradient under this rectangle
void logo(int x, int y, int size);

}  // namespace theme
