#include "Pages.hpp"
#include "version.hpp"

#include <FL/Fl.H>
#include <FL/fl_draw.H>

#include <algorithm>

using namespace theme;

namespace {
constexpr int kMarkSize = 48, kMarkY = 40, kHeadingY = 104, kTextY = 148;
}

// ---- Done ---------------------------------------------------------------------------------------

void DonePage::Mark::draw()
{
    fl_rectf(x(), y(), w(), h(), kWhite);
    roundedRect(x(), y(), w(), h(), w() / 2.0, kSuccessTint);
    check(x() + w() / 2.0, y() + h() / 2.0, 21, 3, kSuccess);
}

DonePage::DonePage(std::function<void()> onFinish)
    : mark_(kContentX, kMarkY, kMarkSize),
      heading_(kContentX, kHeadingY, kContentWidth, 40, kHeading, "MinGW-W64 is installed", Label::Fit::EllipsisEnd),
      summary_(kContentX, kTextY, kContentWidth, 24, kSecondary, {}),
      pathTitle_(kContentX, 208, kContentWidth, 20, kSecondary, "Installed to", Label::Fit::EllipsisEnd),
      path_(kContentX, 230, kContentWidth, 22, kStrong, {}, Label::Fit::EllipsisMiddle),
      warnings_(kContentX, 276, kContentWidth),
      terminal_(kContentX, kButtonsY, 136, kControlHeight, Button::Kind::Quiet, "Open terminal",
                [this] { openTerminal(installedPath_); }),
      folder_(kContentX + 148, kButtonsY, 120, kControlHeight, Button::Kind::Quiet, "Open folder",
              [this] { openFolder(installedPath_); }),
      finish_(kRight - 120, kButtonsY, 120, kControlHeight, Button::Kind::Primary, "Finish", std::move(onFinish))
{
    end();
}

void DonePage::present(const Build& build, const Progress& result)
{
    installedPath_ = result.installedPath;
    summary_.textAndHeight(displayName(Field::Version, build[Field::Version]) +
                           " is ready to use. Open a terminal to try gcc and g++.");
    path_.text(installedPath_);
    std::string text;
    for (const auto& warning : result.warnings) text += (text.empty() ? "" : "\n") + warning;
    if (text.empty()) warnings_.hide();
    else warnings_.message(Notice::Kind::Warning, "Installed, but some things did not work", text);
}

void DonePage::activatePrimary() { finish_.do_callback(); }
void DonePage::focusFirst() { finish_.take_focus(); }

// ---- Error --------------------------------------------------------------------------------------

void ErrorPage::Mark::draw()
{
    fl_rectf(x(), y(), w(), h(), kWhite);
    roundedRect(x(), y(), w(), h(), w() / 2.0, kErrorTint);
    const double cx = x() + w() / 2.0, cy = y() + h() / 2.0;
    polyline({{cx, cy - 10}, {cx, cy + 2.5}}, 3.4, kError);
    polyline({{cx, cy + 9.5}, {cx, cy + 9.6}}, 4, kError);
}

ErrorPage::ErrorPage(std::function<void()> onBack, std::function<void()> onRetry)
    : mark_(kContentX, kMarkY, kMarkSize), heading_(kContentX, kHeadingY, kContentWidth, 40, kHeading),
      advice_(kContentX, kTextY, kContentWidth, 24, kBody),
      toggle_(kContentX, 0, 104, 28, Button::Kind::Link, "Show details", [this] { toggleDetails(); }),
      copy_(kRight - 88, 0, 88, 28, Button::Kind::Quiet, "Copy",
            [this] {
                Fl::copy(details_.value(), details_.size(), 1);
                copy_.text("Copied");
            }),
      details_(kContentX, 0, kContentWidth, 0),
      back_(kRight - 248, kButtonsY, 120, kControlHeight, Button::Kind::Quiet, "Back", std::move(onBack)),
      retry_(kRight - 120, kButtonsY, 120, kControlHeight, Button::Kind::Primary, "Try again", std::move(onRetry))
{
    end();
}

void ErrorPage::present(const Failure& failure, bool canGoBack)
{
    const ErrorText text = describe(failure.code);
    heading_.textAndHeight(text.title);
    advice_.position(kContentX, heading_.y() + heading_.h() + 8);
    advice_.textAndHeight(text.advice);

    const int top = advice_.y() + advice_.h() + 24;
    toggle_.position(kContentX, top);
    copy_.position(copy_.x(), top);
    details_.resize(kContentX, top + 36, kContentWidth, std::min(140, kButtonsY - 24 - top - 36));
    details_.value(("MinGW-W64 installer " INSTALLER_VERSION "\n" + std::string(text.title) + "\n" + failure.detail).c_str());
    details_.insert_position(0);
    copy_.text("Copy");
    toggle_.text("Show details");
    details_.hide();
    copy_.hide();
    if (failure.detail.empty()) toggle_.hide();
    else toggle_.show();
    if (canGoBack) back_.show();
    else back_.hide();
    init_sizes();
}

void ErrorPage::toggleDetails()
{
    const bool open = !details_.visible();
    toggle_.text(open ? "Hide details" : "Show details");
    if (open) {
        details_.show();
        copy_.show();
    } else {
        details_.hide();
        copy_.hide();
    }
    redraw();
}

void ErrorPage::activatePrimary() { retry_.do_callback(); }
void ErrorPage::focusFirst() { retry_.take_focus(); }
