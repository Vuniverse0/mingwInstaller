#include "Format.hpp"
#include "Pages.hpp"

#include <FL/fl_draw.H>

#include <algorithm>

using namespace theme;

namespace {
constexpr int kColumnGap = 16;
constexpr int kColumn = (kContentWidth - kColumnGap) / 2;
constexpr int kRowsY = 200, kRowPitch = 68, kRowTitleWidth = 120;
}

Page::Page() : Fl_Group(kSidebarWidth, 0, kWindowWidth - kSidebarWidth, kWindowHeight)
{
    box(FL_FLAT_BOX);
    color(kWhite);
    hide();
}

void BuildPage::Spinner::turn(double turn)
{
    turn_ = turn;
    redraw();
}

void BuildPage::Spinner::draw()
{
    fl_rectf(x(), y(), w(), h(), kWhite);
    spinner(x() + w() / 2.0, y() + h() / 2.0, w() / 2.0 - 3, turn_, kBrand);
}

BuildPage::Row::Row(int y, Field field, const char* name, std::function<void(Field, const std::string&)> choose)
    : field(field), title(kContentX, y, kRowTitleWidth, 32, kBody, name, Label::Fit::EllipsisEnd),
      control(kContentX + kRowTitleWidth, y, kContentWidth - kRowTitleWidth, 32,
              [field, choose = std::move(choose)](const std::string& value) { choose(field, value); }),
      help(kContentX + kRowTitleWidth, y + 35, kContentWidth - kRowTitleWidth, 18, kSmall, {}, Label::Fit::EllipsisEnd)
{}

BuildPage::BuildPage(std::function<void()> onContinue)
    : heading_(kContentX, 36, kContentWidth, 40, kHeading, "Choose a build", Label::Fit::EllipsisEnd),
      spinner_(kContentX, 100, 28),
      loading_(kContentX + 40, 100, kContentWidth - 40, 28, kSecondary, "Loading the list of builds from GitHub",
               Label::Fit::EllipsisEnd),
      form_(x(), 76, w(), h() - 76),
      intro_(kContentX, 76, kContentWidth, 24, kSecondary, "Not sure what to pick? The default choice suits most people.",
             Label::Fit::EllipsisEnd),
      versionTitle_(kContentX, 116, kColumn, 20, kBody, "Version", Label::Fit::EllipsisEnd),
      revisionTitle_(kContentX + kColumn + kColumnGap, 116, kColumn, 20, kBody, "Revision", Label::Fit::EllipsisEnd),
      version_(kContentX, 140, kColumn, kControlHeight, [this](const auto& value) { choose(Field::Version, value); }),
      revision_(kContentX + kColumn + kColumnGap, 140, kColumn, kControlHeight,
                [this](const auto& value) { choose(Field::Revision, value); }),
      rows_{Row{kRowsY, Field::Arch, "Architecture", [this](Field f, const auto& v) { choose(f, v); }},
            Row{kRowsY + kRowPitch, Field::Threads, "Threads", [this](Field f, const auto& v) { choose(f, v); }},
            Row{kRowsY + 2 * kRowPitch, Field::Exceptions, "Exceptions", [this](Field f, const auto& v) { choose(f, v); }},
            Row{kRowsY + 3 * kRowPitch, Field::Runtime, "C runtime", [this](Field f, const auto& v) { choose(f, v); }}},
      file_(kContentX, kButtonsY, kContentWidth - 136, 18, kSmall, {}, Label::Fit::EllipsisMiddle),
      size_(kContentX, kButtonsY + 18, kContentWidth - 136, 18, kSmall, {}, Label::Fit::EllipsisEnd),
      continue_(kRight - 120, kButtonsY, 120, kControlHeight, Button::Kind::Primary, "Continue", std::move(onContinue))
{
    form_.end();
    end();
}

void BuildPage::showLoading()
{
    form_.hide();
    spinner_.show();
    loading_.show();
    redraw();
}

void BuildPage::animate(double seconds) { spinner_.turn(seconds * 0.9); }

void BuildPage::showBuilds(std::vector<Build> builds)
{
    selection_.emplace(std::move(builds), is64BitWindows());
    spinner_.hide();
    loading_.hide();
    form_.show();
    refresh();
    redraw();
}

void BuildPage::choose(Field field, const std::string& value)
{
    selection_->choose(field, value);
    refresh();
}

std::vector<Option> BuildPage::optionsOf(Field field) const
{
    std::vector<Option> options;
    for (const auto& value : selection_->options(field)) options.push_back({value, displayName(field, value)});
    return options;
}

/// All values that exist in any release, so that it is visible what this version doesn't have.
std::vector<Option> BuildPage::segmentsOf(Field field) const
{
    const auto& here = selection_->options(field);
    std::vector<Option> segments;
    for (const auto& value : selection_->allValues(field)) {
        Option option{value, displayName(field, value), std::find(here.begin(), here.end(), value) != here.end()};
        // Old releases don't name the runtime, so two different values can have the same name on screen.
        const auto same = std::find_if(segments.begin(), segments.end(), [&](const Option& o) { return o.text == option.text; });
        if (same == segments.end()) segments.push_back(std::move(option));
        else if (option.available) *same = std::move(option);
    }
    return segments;
}

void BuildPage::refresh()
{
    version_.options(optionsOf(Field::Version), selection_->value(Field::Version));
    revision_.options(optionsOf(Field::Revision), selection_->value(Field::Revision));
    const std::string version = displayName(Field::Version, selection_->value(Field::Version));
    revisionTitle_.text(selection_->options(Field::Revision).size() > 1 ? "Revision" : "Revision (" + version + " has only one)");
    for (auto& row : rows_) {
        const std::string& value = selection_->value(row.field);
        row.control.options(segmentsOf(row.field), value);
        const std::string threads = displayName(Field::Threads, selection_->value(Field::Threads));
        const std::string arch = displayName(Field::Arch, selection_->value(Field::Arch));
        const std::string help = selection_->options(row.field).size() > 1
            ? explain(row.field, value)
            : version + " " + arch + (row.field == Field::Runtime ? " with " + threads : "") + " is released only with " + displayName(row.field, value) + ".";
        row.help.text(help);
    }
    file_.text(build().name);
    size_.text(build().size ? formatBytes(build().size) + " to download" : std::string());
}

void BuildPage::activatePrimary()
{
    if (form_.visible()) continue_.do_callback();
}

void BuildPage::focusFirst()
{
    if (form_.visible()) continue_.take_focus();
}
