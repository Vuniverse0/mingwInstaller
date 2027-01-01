#include "Links.hpp"
#include "Pages.hpp"
#include "version.hpp"

#include <FL/Fl.H>
#include <FL/fl_draw.H>

using namespace theme;

namespace {
constexpr int kLinkHeight = 28;
constexpr Fl_Color kCoffee = rgb(0xFFD45C), kCoffeeHover = rgb(0xFFC933), kCoffeePressed = rgb(0xF0B71A);

/// A steaming cup, 22 x 22.
void cup(int x, int y, Fl_Color color)
{
    for (double steam : {4.5, 8.5, 12.5}) polyline({{x + steam, y + 5.5}, {x + steam, y + 2.0}}, 1.6, color);
    roundedRect(x + 1, y + 8, 15, 12, 4, color);
    fl_rectf(x + 1, y + 8, 15, 5, color);  // square rim, round bottom
    polyline({{x + 16.0, y + 10.0}, {x + 18.5, y + 10.0}, {x + 20.0, y + 11.5}, {x + 20.0, y + 13.5},
              {x + 18.5, y + 15.0}, {x + 15.5, y + 15.5}}, 1.7, color);
}
}

void AboutPage::CoffeeButton::draw()
{
    fl_rectf(x(), y(), w(), h(), kWhite);
    const Fl_Color fill = value() ? kCoffeePressed : hovered() ? kCoffeeHover : kCoffee;
    if (focusVisible() && Fl::focus() == this) roundedFrame(x(), y(), w(), h(), kRadius, fill, kInk, 2);
    else roundedRect(x(), y(), w(), h(), kRadius, fill);

    constexpr int icon = 22, gap = 10;
    const int width = icon + gap + textWidth(text(), kStrong);
    const int left = x() + (w() - width) / 2;
    cup(left, y() + (h() - icon) / 2 - 1, kInk);
    drawText(text(), left + icon + gap, y(), w(), h(), kStrong);
}

AboutPage::AboutPage(std::function<void()> onBack)
    : heading_(kContentX, 36, kContentWidth, 40, kHeading, "About", Label::Fit::EllipsisEnd),
      intro_(kContentX, 80, kContentWidth, 48, kSecondary,
             "Version " INSTALLER_VERSION ". A free, open source installer for the MinGW-W64 builds of GCC."),
      authorTitle_(kContentX, 144, kContentWidth, 20, kSecondary, "Author", Label::Fit::EllipsisEnd),
      author_(kContentX, 166, kContentWidth, 24, kStrong, "Vuniverse", Label::Fit::EllipsisEnd),
      profile_(kContentX, 194, 120, kLinkHeight, Button::Kind::Link, "GitHub profile", [] { openUrl(links::kAuthor); }),
      source_(kContentX + 136, 194, 104, kLinkHeight, Button::Kind::Link, "Source code", [] { openUrl(links::kSource); }),
      thanks_(kContentX, 248, kContentWidth, 24, kBody, "If this installer saved you some time, you can buy its author a coffee."),
      donate_(kContentX, 284, 200, 40, Button::Kind::Primary, "Buy me a coffee", [] { openUrl(links::kDonate); }),
      credits_(kContentX, 384, kContentWidth, 64, kSmall,
               "The compiler is built by niXman and contributors of MinGW-Builds. "
               "This software is based in part on the work of the FLTK project (https://www.fltk.org). "
               "Archives are unpacked with the LZMA SDK by Igor Pavlov."),
      builds_(kContentX, 452, 160, kLinkHeight, Button::Kind::Link, "MinGW-Builds releases", [] { openUrl(links::kBuilds); }),
      back_(kRight - 120, kButtonsY, 120, kControlHeight, Button::Kind::Quiet, "Back", std::move(onBack))
{
    end();
    if (!links::kDonate[0]) {
        thanks_.hide();
        donate_.hide();
    }
}

void AboutPage::activatePrimary() { back_.do_callback(); }
void AboutPage::focusFirst() { back_.take_focus(); }
