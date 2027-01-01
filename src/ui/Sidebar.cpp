#include "Sidebar.hpp"
#include "../platform/System.hpp"
#include "Links.hpp"
#include "version.hpp"

#include <FL/Fl.H>
#include <FL/fl_draw.H>

using namespace theme;

namespace {
constexpr int kLeft = 32;
constexpr int kLogoSize = 96;
constexpr int kStepsTop = 184, kStepPitch = 48, kDot = 24;
constexpr const char* kSteps[Sidebar::kStepCount] = {"Build", "Location", "Install"};
constexpr Fl_Color kDimText = rgb(0xB9B7DA);
}

Sidebar::Link::Link(int x, int y, std::string text, std::function<void()> action)
    : Button(x, y, 136, 24, Kind::Link, std::move(text), std::move(action))
{}

void Sidebar::Link::draw()
{
    sidebarBackground(x(), y(), w(), h());
    const TextStyle style{FL_HELVETICA, 13, hovered() ? kWhite : kDimText};
    drawText(text(), x(), y(), w(), h(), style);
    if (hovered() || (focusVisible() && Fl::focus() == this))
        fl_rectf(x(), y() + h() - 3, textWidth(text(), style), 1, kWhite);
}

Sidebar::Sidebar(std::function<void()> onAbout)
    : Fl_Group(0, 0, kSidebarWidth, kWindowHeight),
      about_(kLeft, 464, "About", std::move(onAbout)),
      report_(kLeft, 488, "Report a problem", [] { openUrl(links::kIssues); })
{
    end();
}

void Sidebar::step(int current)
{
    if (current == current_) return;
    current_ = current;
    redraw();
}

void Sidebar::drawStep(int index) const
{
    const int top = kStepsTop + index * kStepPitch;
    const double cx = kLeft + kDot / 2.0, cy = top + kDot / 2.0;
    const bool done = index < current_, now = index == current_;

    if (index + 1 < kStepCount)
        roundedRect(kLeft + kDot / 2 - 1, top + kDot + 4, 2, kStepPitch - kDot - 8, 0, kWhite, done ? 0.55 : 0.2);
    if (now) roundedRect(kLeft, top, kDot, kDot, kDot, kWhite);
    else if (done) roundedRect(kLeft, top, kDot, kDot, kDot, kWhite, 0.22);
    else ring(cx, cy, kDot / 2.0 - 1, 1.5, kWhite, 0.4);

    if (done) {
        check(cx, cy, 11, 2, kWhite);
    } else {
        const TextStyle number{FL_HELVETICA_BOLD, 13, now ? kBrand : kDimText};
        drawText(std::to_string(index + 1), kLeft, top, kDot, kDot, number, FL_ALIGN_CENTER);
    }
    const TextStyle name{now ? FL_HELVETICA_BOLD : FL_HELVETICA, 15, now || done ? kWhite : kDimText};
    drawText(kSteps[index], kLeft + kDot + 12, top, kSidebarWidth - kLeft - kDot - 20, kDot, name);
}

void Sidebar::draw()
{
    if (damage() & ~FL_DAMAGE_CHILD) {
        sidebarBackground(x(), y(), w(), h());
        logo(kLeft, 40, kLogoSize);
        for (int i = 0; i < kStepCount; ++i) drawStep(i);
        drawText("Version " INSTALLER_VERSION, kLeft, 512, 160, 24, {FL_HELVETICA, 12, kDimText});
    }
    draw_children();
}
