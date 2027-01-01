#include "Format.hpp"
#include "Pages.hpp"

#include <FL/Fl.H>
#include <FL/fl_draw.H>

#include <algorithm>
#include <cmath>

using namespace theme;

namespace {

const char* stageTitle(Stage stage)
{
    switch (stage) {
    case Stage::Downloading: return "Downloading";
    case Stage::Verifying: return "Checking the download";
    case Stage::Extracting: return "Unpacking";
    case Stage::Finishing: return "Finishing";
    default: return "Preparing";
    }
}

/// The part of the bar a stage fills. Preparing shares the first part with the download.
int barPart(Stage stage)
{
    switch (stage) {
    case Stage::Verifying: return 1;
    case Stage::Extracting: return 2;
    case Stage::Finishing: return 3;
    default: return 0;
    }
}

constexpr int kBarHeight = 8, kPartGap = 4;
constexpr double kPartWeight[] = {0.52, 0.1, 0.32, 0.06};
}

InstallPage::StageBar::StageBar(int x, int y, int w) : Fl_Widget(x, y, w, kBarHeight) {}

void InstallPage::StageBar::reset()
{
    shown_.fill(0);
    part_ = 0;
    sweep_ = -1;
    waiting_ = 0;
    redraw();
}

void InstallPage::StageBar::update(int part, double fraction, bool unknown, double elapsed)
{
    if (part != part_) waiting_ = 0;
    part_ = std::max(part_, part);
    const double step = 1 - std::exp(-elapsed * 9);
    for (int i = 0; i < kParts; ++i) {
        const double goal = i < part_ ? 1 : i == part_ && !unknown ? std::clamp(fraction, 0.0, 1.0) : 0;
        if (goal > shown_[i]) shown_[i] = goal - shown_[i] < 0.002 ? goal : shown_[i] + (goal - shown_[i]) * step;
    }
    // A short wait stays still; only a longer one gets the moving piece.
    waiting_ = unknown ? waiting_ + elapsed : 0;
    sweep_ = waiting_ > 0.4 ? std::fmod((waiting_ - 0.4) / 1.6, 1.0) : -1;
    redraw();
}

void InstallPage::StageBar::draw()
{
    fl_rectf(x(), y(), w(), h(), kWhite);
    const int room = w() - kPartGap * (kParts - 1);
    double from = 0;
    for (int i = 0; i < kParts; ++i) {
        const int left = x() + i * kPartGap + static_cast<int>(std::lround(room * from));
        from += kPartWeight[i];
        const int width = x() + i * kPartGap + static_cast<int>(std::lround(room * from)) - left;
        roundedRect(left, y(), width, h(), h() / 2.0, kTrack);
        fl_push_clip(left, y(), width, h());
        const int filled = static_cast<int>(std::lround(width * shown_[i]));
        if (filled > 0) roundedRect(left, y(), std::max(filled, h()), h(), h() / 2.0, kBrand);
        if (i == part_ && sweep_ >= 0) {
            const int piece = std::max(width * 2 / 5, h());
            const int at = left - piece + static_cast<int>(std::lround((width + piece) * sweep_));
            const int start = std::max(at, left), stop = std::min(at + piece, left + width);
            if (stop - start >= h()) roundedRect(start, y(), stop - start, h(), h() / 2.0, kBrand);
        }
        fl_pop_clip();
    }
}

InstallPage::InstallPage(std::function<void()> onCancel)
    : heading_(kContentX, 36, kContentWidth, 40, kHeading, "Installing", Label::Fit::EllipsisEnd),
      build_(kContentX, 76, kContentWidth, 24, kSecondary, {}, Label::Fit::EllipsisMiddle),
      stage_(kContentX, 136, kContentWidth - 80, 28, {FL_HELVETICA_BOLD, 16, kInk}, {}, Label::Fit::EllipsisEnd),
      percent_(kRight - 72, 136, 72, 28, {FL_HELVETICA_BOLD, 16, kInk}, {}, Label::Fit::EllipsisEnd, FL_ALIGN_RIGHT),
      bar_(kContentX, 176, kContentWidth),
      amount_(kContentX, 196, 200, 24, kSecondary, {}, Label::Fit::EllipsisEnd),
      rate_(kContentX + 208, 196, kContentWidth - 208, 24, kSecondary, {}, Label::Fit::EllipsisEnd, FL_ALIGN_RIGHT),
      item_(kContentX, 220, kContentWidth, 20, kSmall, {}, Label::Fit::EllipsisMiddle),
      cancel_(kRight - 128, kButtonsY, 128, kControlHeight, Button::Kind::Quiet, "Cancel", std::move(onCancel))
{
    end();
}

void InstallPage::begin(const Build& build)
{
    build_.text(displayName(Field::Version, build[Field::Version]) + ", " + build.name);
    cancelling_ = false;
    cancel_.text("Cancel");
    cancel_.enabled(true);
    current_ = Stage::Idle;
    bar_.reset();
    lastFrame_ = Clock::now();
    lastText_ = {};
    update({});
}

void InstallPage::cancelling()
{
    if (cancelling_) return;
    cancelling_ = true;
    cancel_.text("Cancelling...");
    cancel_.enabled(false);
    take_focus();
}

void InstallPage::update(const Progress& progress)
{
    const auto now = Clock::now();
    const double elapsed = std::min(0.2, std::chrono::duration<double>(now - lastFrame_).count());
    lastFrame_ = now;
    const double fraction = progress.total ? double(progress.done) / double(progress.total) : 0;
    if (cancelling_) bar_.update(0, 0, false, elapsed);  // stays where it was
    else bar_.update(barPart(progress.stage), fraction, progress.total == 0, elapsed);

    // Numbers that change on every frame can't be read, so the text follows more slowly than the bar.
    if (progress.stage == current_ && now - lastText_ < std::chrono::milliseconds(250)) return;
    current_ = progress.stage;
    lastText_ = now;
    describeStage(progress);
}

void InstallPage::describeStage(const Progress& progress)
{
    stage_.text(cancelling_ ? "Cancelling" : stageTitle(progress.stage));
    const bool known = progress.total > 0 && !cancelling_;
    percent_.text(known ? std::to_string(progress.done * 100 / progress.total) + "%" : std::string());
    amount_.text(known || (progress.done > 0 && !cancelling_) ? formatAmount(progress.done, progress.total) : std::string());
    item_.text(progress.stage == Stage::Extracting && !cancelling_ ? progress.item : std::string());

    std::string rate;
    if (progress.stage == Stage::Downloading && progress.bytesPerSecond > 1 && !cancelling_) {
        rate = formatBytes(static_cast<std::uint64_t>(progress.bytesPerSecond)) + "/s";
        if (progress.total > progress.done)
            rate += ", " + formatTimeLeft(double(progress.total - progress.done) / progress.bytesPerSecond);
    }
    rate_.text(rate);
}

/// The page itself takes the focus, so that pressing Enter twice on "Install" does not hit "Cancel".
int InstallPage::handle(int event)
{
    if (event == FL_FOCUS || event == FL_UNFOCUS) return 1;
    if (event == FL_KEYBOARD && Fl::event_key() == FL_Tab && Fl::focus() == this) return cancel_.take_focus();
    return Page::handle(event);
}

void InstallPage::focusFirst() { take_focus(); }
