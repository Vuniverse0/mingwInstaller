#include "FolderDialog.hpp"
#include "Format.hpp"
#include "Pages.hpp"

#include <FL/Fl.H>

using namespace theme;

namespace {
constexpr int kFlowTop = 228;  // everything below the folder field moves when a notice appears
constexpr int kFlowGap = 16;
constexpr int kCheckHeight = 28;
}

LocationPage::LocationPage(std::function<void()> onBack, std::function<void()> onInstall)
    : onInstall_(std::move(onInstall)),
      heading_(kContentX, 36, kContentWidth, 40, kHeading, "Choose a location", Label::Fit::EllipsisEnd),
      folderTitle_(kContentX, 92, kContentWidth, 20, kBody, "Folder", Label::Fit::EllipsisEnd),
      folder_(kContentX, 116, kContentWidth - 112, kControlHeight, [this] { edited(); }),
      browse_(kRight - 104, 116, 104, kControlHeight, Button::Kind::Quiet, "Browse", [this] { browse(); }),
      result_(kContentX, 164, kContentWidth, 20, kBody, {}, Label::Fit::EllipsisMiddle),
      space_(kContentX, 186, kContentWidth, 20, kSecondary, {}, Label::Fit::EllipsisEnd),
      notice_(kContentX, kFlowTop, kContentWidth),
      replace_(kContentX, 0, kContentWidth, kCheckHeight, "Replace the existing installation", [this] { updateInstallButton(); }),
      warning_(kContentX, 0, kContentWidth),
      startMenu_(kContentX, 0, kContentWidth, kCheckHeight, "Start menu shortcut"),
      desktop_(kContentX, 0, kContentWidth, kCheckHeight, "Desktop shortcut"),
      cancelled_(kContentX, 0, kContentWidth),
      back_(kRight - 248, kButtonsY, 120, kControlHeight, Button::Kind::Quiet, "Back", std::move(onBack)),
      install_(kRight - 120, kButtonsY, 120, kControlHeight, Button::Kind::Primary, "Install", [this] { install(); })
{
    end();
    startMenu_.value(1);
    folder_.value(defaultInstallDirectory().c_str());
    cancelled_.hide();
}

LocationPage::~LocationPage() { Fl::remove_timeout(inspectLater, this); }

void LocationPage::build(const Build& build)
{
    build_ = build;
    cancelled_.hide();
    inspect();
}

void LocationPage::showCancelled()
{
    const ErrorText text = describe(ErrorCode::Cancelled);
    cancelled_.message(Notice::Kind::Info, {}, std::string(text.title) + ". " + text.advice);
    inspect();
}

InstallOptions LocationPage::options() const
{
    InstallOptions options;
    options.build = build_;
    options.directory = folder_.value();
    options.replaceExisting = replace_.visible() && replace_.value();
    options.startMenuShortcut = startMenu_.value() != 0;
    options.desktopShortcut = desktop_.value() != 0;
    return options;
}

void LocationPage::edited()
{
    Fl::remove_timeout(inspectLater, this);
    Fl::add_timeout(0.2, inspectLater, this);
}

void LocationPage::inspectLater(void* self)
{
    auto* page = static_cast<LocationPage*>(self);
    page->cancelled_.hide();
    page->inspect();
}

void LocationPage::browse()
{
    const auto chosen = chooseFolder(window(), folder_.value());
    if (!chosen) return;
    folder_.value(chosen->c_str());
    cancelled_.hide();
    inspect();
}

void LocationPage::inspect()
{
    Fl::remove_timeout(inspectLater, this);
    const std::string previousPath = target_.path;
    target_ = inspectTarget(folder_.value(), build_);
    if (target_.path != previousPath) replace_.value(0);

    const auto problem = [this](ErrorCode code, const std::string& advice = {}) {
        const ErrorText text = describe(code);
        notice_.message(Notice::Kind::Error, text.title, advice.empty() ? text.advice : advice);
        blocked_ = true;
    };
    blocked_ = false;
    notice_.hide();
    replace_.hide();
    if (!target_.valid) {
        problem(ErrorCode::InvalidPath);
    } else if (target_.exists && !target_.isMinGW) {
        problem(ErrorCode::NotMinGWFolder);
    } else if (target_.freeBytes < target_.neededBytes) {
        problem(ErrorCode::DiskFull, "This build needs about " + formatBytes(target_.neededBytes) + ", and the drive has " +
                                         formatBytes(target_.freeBytes) + " free. Free up some space or choose another drive.");
    } else if (target_.exists) {
        notice_.message(Notice::Kind::Warning, describe(ErrorCode::AlreadyInstalled).title,
                     "Everything in that folder will be deleted, including your own files.");
        replace_.show();
    }

    // After a cancelled installation the warning has already been read, and the room is needed.
    if (target_.valid && !target_.warning.empty() && !cancelled_.visible())
        warning_.message(Notice::Kind::Warning, {}, target_.warning);
    else warning_.hide();
    result_.text(target_.valid ? "Will be installed to " + target_.path : std::string());
    space_.text(target_.valid ? "Needs about " + formatBytes(target_.neededBytes) + ", " + formatBytes(target_.freeBytes) + " free"
                              : std::string());
    layOut();
    updateInstallButton();
}

void LocationPage::layOut()
{
    int y = target_.valid ? kFlowTop : result_.y() + 4;
    const auto place = [&y](Fl_Widget& widget, int gap) {
        if (!widget.visible()) return;
        widget.position(widget.x(), y);
        y += widget.h() + gap;
    };
    place(notice_, replace_.visible() ? 8 : kFlowGap);
    place(replace_, kFlowGap);
    place(warning_, kFlowGap);
    place(startMenu_, 4);
    place(desktop_, kFlowGap);
    place(cancelled_, 0);
    init_sizes();
    redraw();
}

void LocationPage::updateInstallButton() { install_.enabled(!blocked_ && (!target_.exists || replace_.value())); }

void LocationPage::install()
{
    inspect();  // the folder may have changed since the last look
    if (install_.active()) onInstall_();
}

void LocationPage::activatePrimary()
{
    if (install_.active()) install();
}

void LocationPage::focusFirst()
{
    folder_.take_focus();
    folder_.insert_position(folder_.size());
}
