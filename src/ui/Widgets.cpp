#include "Widgets.hpp"

#include <FL/Fl.H>
#include <FL/Fl_Window.H>
#include <FL/fl_draw.H>

#include <algorithm>

using namespace theme;

namespace {

void clearBackground(const Fl_Widget& w) { fl_rectf(w.x(), w.y(), w.w(), w.h(), kWhite); }

bool ringOn(const Fl_Widget* w) { return focusVisible() && Fl::focus() == w; }

/// Hover handling shared by the controls: true when the event was a change of the hover state.
bool trackHover(Fl_Widget& widget, int event, bool& hovered)
{
    if (event != FL_ENTER && event != FL_LEAVE) return false;
    hovered = event == FL_ENTER && widget.active_r();
    widget.redraw();
    return true;
}

std::size_t indexOf(const std::vector<Option>& options, const std::string& value)
{
    const auto it = std::find_if(options.begin(), options.end(), [&](const Option& o) { return o.value == value; });
    return it == options.end() ? 0 : static_cast<std::size_t>(it - options.begin());
}

void drawField(int x, int y, int w, int h, Fl_Color border, double thickness)
{
    fl_rectf(x, y, w, h, kWhite);
    roundedFrame(x, y, w, h, kRadius, kWhite, border, thickness);
}
void fieldBox(int x, int y, int w, int h, Fl_Color) { drawField(x, y, w, h, kBorder, 1); }
void focusedFieldBox(int x, int y, int w, int h, Fl_Color) { drawField(x, y, w, h, kBrand, 2); }

constexpr Fl_Boxtype kFieldBox = FL_FREE_BOXTYPE;
constexpr Fl_Boxtype kFocusedFieldBox = static_cast<Fl_Boxtype>(FL_FREE_BOXTYPE + 1);

void styleField(Fl_Input_& field, int size)
{
    Fl::set_boxtype(kFieldBox, fieldBox, 10, 4, 20, 8);
    Fl::set_boxtype(kFocusedFieldBox, focusedFieldBox, 10, 4, 20, 8);
    field.box(kFieldBox);
    field.textfont(kBody.font);
    field.textsize(size);
    field.textcolor(kInk);
    field.cursor_color(kInk);
}

void updateFieldFocus(Fl_Input_& field, int event)
{
    if (event != FL_FOCUS && event != FL_UNFOCUS) return;
    field.box(event == FL_FOCUS ? kFocusedFieldBox : kFieldBox);
    field.redraw();
}

/// The open list of a Dropdown. Deletes itself when closed.
class DropdownList : public Overlay {
public:
    DropdownList(const Fl_Widget& anchor, std::vector<Option> options, std::size_t selected,
                 std::function<void(const std::string&)> onChoose)
        : options_(std::move(options)), selected_(static_cast<int>(selected)), current_(selected_),
          left_(anchor.x()), top_(anchor.y() + anchor.h() + 4), width_(anchor.w()), onChoose_(std::move(onChoose))
    {
        end();
        const int fits = (kWindowHeight - 16 - top_ - 2 * kPadding) / kRow;
        rows_ = std::min(count(), fits);
        scrollTo(current_ - rows_ / 2);
    }

private:
    static constexpr int kRow = 32, kPadding = 4;

    int count() const { return static_cast<int>(options_.size()); }
    int height() const { return rows_ * kRow + 2 * kPadding; }
    void scrollTo(int first) { first_ = std::clamp(first, 0, count() - rows_); }

    int rowAtMouse() const
    {
        const int px = Fl::event_x() - left_, py = Fl::event_y() - top_ - kPadding;
        return px >= 0 && px < width_ && py >= 0 && py < rows_ * kRow ? first_ + py / kRow : -1;
    }

    void draw() override
    {
        shadow(left_, top_, width_, height(), kRadius + 2);
        roundedFrame(left_, top_, width_, height(), kRadius + 2, kWhite, kBorder);
        const bool scrolls = rows_ < count();
        const int rowWidth = width_ - 2 * kPadding - (scrolls ? 10 : 0);
        for (int row = 0; row < rows_; ++row) {
            const int index = first_ + row, y = top_ + kPadding + row * kRow;
            const bool chosen = index == selected_;
            if (index == current_) roundedRect(left_ + kPadding, y, rowWidth, kRow, kRadius - 1, kTrack);
            const TextStyle style{chosen ? kStrong.font : kBody.font, 14, chosen ? kBrand : kInk};
            const int room = rowWidth - 40;
            drawText(fitText(options_[index].text, style, room), left_ + kPadding + 8, y, room, kRow, style);
            if (chosen) check(left_ + kPadding + rowWidth - 16, y + kRow / 2.0, 11, 2, kBrand);
        }
        if (scrolls) {
            const int track = rows_ * kRow, thumb = std::max(24, track * rows_ / count());
            const int offset = (track - thumb) * first_ / (count() - rows_);
            roundedRect(left_ + width_ - 10, top_ + kPadding + offset, 5, thumb, 2.5, kBorder);
        }
    }

    /// Closes the list. Choosing the value that is already selected just gives the focus back to the field.
    void choose(int index)
    {
        const auto onChoose = onChoose_;
        const std::string value = options_[index].value;
        window()->redraw();
        hide();
        Fl::delete_widget(this);
        onChoose(value);
    }

    void moveTo(int index)
    {
        current_ = std::clamp(index, 0, count() - 1);
        if (current_ < first_) scrollTo(current_);
        if (current_ >= first_ + rows_) scrollTo(current_ - rows_ + 1);
        redraw();
    }

    int handle(int event) override
    {
        switch (event) {
        case FL_FOCUS:
        case FL_UNFOCUS:
            return 1;
        case FL_MOVE:
        case FL_DRAG:
            if (const int row = rowAtMouse(); row >= 0 && row != current_) {
                current_ = row;
                redraw();
            }
            return 1;
        case FL_PUSH:
            if (rowAtMouse() < 0) choose(selected_);
            return 1;
        case FL_RELEASE:
            if (const int row = rowAtMouse(); row >= 0) choose(row);
            return 1;
        case FL_MOUSEWHEEL:
            scrollTo(first_ + Fl::event_dy());
            redraw();
            return 1;
        case FL_KEYBOARD:
            return key(Fl::event_key());
        default:
            return Overlay::handle(event);
        }
    }

    int key(int key)
    {
        if (Fl::event_state(FL_ALT)) return 0;
        switch (key) {
        case FL_Up: moveTo(current_ - 1); break;
        case FL_Down: moveTo(current_ + 1); break;
        case FL_Page_Up: moveTo(current_ - rows_); break;
        case FL_Page_Down: moveTo(current_ + rows_); break;
        case FL_Home: moveTo(0); break;
        case FL_End: moveTo(count() - 1); break;
        case FL_Enter:
        case FL_KP_Enter:
        case ' ': choose(current_); break;
        case FL_Escape:
        case FL_Tab: choose(selected_); break;
        default: break;
        }
        return 1;
    }

    std::vector<Option> options_;
    int selected_, current_;
    int first_ = 0, rows_ = 0;
    int left_, top_, width_;
    std::function<void(const std::string&)> onChoose_;
};

}  // namespace

// ---- Label --------------------------------------------------------------------------------------

Label::Label(int x, int y, int w, int h, const TextStyle& style, std::string text, Fit fit, Fl_Align align)
    : Fl_Widget(x, y, w, h), style_(style), text_(std::move(text)), fit_(fit)
{
    this->align(align);
}

void Label::text(const std::string& value)
{
    if (value == text_) return;
    text_ = value;
    redraw();
}

void Label::textAndHeight(const std::string& value)
{
    text(value);
    size(w(), wrappedHeight(value, style_, w()) + 2);
}

void Label::draw()
{
    clearBackground(*this);
    if (fit_ == Fit::Wrap) {
        drawText(text_, x(), y(), w(), h(), style_, align() | FL_ALIGN_TOP | FL_ALIGN_WRAP);
        return;
    }
    const Ellipsis where = fit_ == Fit::EllipsisEnd ? Ellipsis::End : Ellipsis::Middle;
    drawText(fitText(text_, style_, w(), where), x(), y(), w(), h(), style_, align());
}

// ---- Button -------------------------------------------------------------------------------------

Button::Button(int x, int y, int w, int h, Kind kind, std::string text, std::function<void()> action)
    : Fl_Button(x, y, w, h), kind_(kind), text_(std::move(text)), action_(std::move(action))
{
    box(FL_NO_BOX);
    callback([](Fl_Widget* self, void*) { static_cast<Button*>(self)->action_(); });
}

void Button::text(const std::string& value)
{
    if (value == text_) return;
    text_ = value;
    redraw();
}

void Button::enabled(bool on)
{
    if (on == (active() != 0)) return;
    if (on) {
        activate();
    } else {
        hovered_ = false;
        deactivate();
    }
}

int Button::handle(int event)
{
    const bool wasHovered = hovered_;
    const bool hoverEvent = trackHover(*this, event, hovered_);
    if (event == FL_HIDE) hovered_ = false;
    if (kind_ == Kind::Link && hovered_ != wasHovered && window())
        window()->cursor(hovered_ ? FL_CURSOR_HAND : FL_CURSOR_DEFAULT);
    if (hoverEvent) return 1;
    if (event == FL_KEYBOARD && (Fl::event_key() == FL_Enter || Fl::event_key() == FL_KP_Enter)) {
        do_callback();
        return 1;
    }
    return Fl_Button::handle(event);
}

void Button::draw()
{
    clearBackground(*this);
    const bool enabled = active_r(), pressed = value() != 0, ring = ringOn(this);
    TextStyle style = kind_ == Kind::Primary ? kStrong : kBody;
    if (kind_ == Kind::Primary) {
        const Fl_Color fill = !enabled ? kTrack : pressed ? kBrandPressed : hovered_ ? kBrandHover : kBrand;
        roundedRect(x(), y(), w(), h(), kRadius, fill);
        if (ring) roundedFrame(x() + 3, y() + 3, w() - 6, h() - 6, kRadius - 2, fill, kWhite, 1.5);
        style.color = kWhite;
    } else if (kind_ == Kind::Quiet) {
        const Fl_Color fill = !enabled ? kWhite : pressed ? kPressed : hovered_ ? kHover : kWhite;
        const Fl_Color border = !enabled ? kTrack : ring ? kBrand : hovered_ ? kBorderHover : kBorder;
        roundedFrame(x(), y(), w(), h(), kRadius, fill, border, ring ? 2 : 1);
    } else {
        style.color = pressed ? kBrandPressed : hovered_ ? kBrandHover : kBrand;
        if (ring || hovered_) fl_rectf(x(), y() + h() / 2 + 9, textWidth(text_, style), ring ? 2 : 1, style.color);
    }
    if (!enabled) style.color = kDisabledText;
    drawText(text_, x(), y(), w(), h(), style, kind_ == Kind::Link ? FL_ALIGN_LEFT : FL_ALIGN_CENTER);
}

// ---- SegmentedControl ---------------------------------------------------------------------------

SegmentedControl::SegmentedControl(int x, int y, int w, int h, std::function<void(const std::string&)> onChoose)
    : Fl_Widget(x, y, w, h), onChoose_(std::move(onChoose))
{}

void SegmentedControl::options(std::vector<Option> options, const std::string& selected)
{
    options_ = std::move(options);
    selected_ = static_cast<int>(indexOf(options_, selected));
    if (hovered_ >= static_cast<int>(options_.size())) hovered_ = -1;
    redraw();
}

int SegmentedControl::segmentWidth() const
{
    return std::min(112, w() / std::max(1, static_cast<int>(options_.size())));
}

int SegmentedControl::segmentAt(int px) const
{
    const int index = (px - x()) / segmentWidth();
    return px >= x() && index < static_cast<int>(options_.size()) ? index : -1;
}

void SegmentedControl::select(int index)
{
    if (index < 0 || index >= static_cast<int>(options_.size()) || index == selected_ || !options_[index].available) return;
    const std::string value = options_[index].value;  // onChoose_ replaces options_
    onChoose_(value);
}

int SegmentedControl::handle(int event)
{
    if (std::count_if(options_.begin(), options_.end(), [](const Option& o) { return o.available; }) < 2) return 0;
    switch (event) {
    case FL_ENTER:
    case FL_MOVE:
    case FL_LEAVE:
        if (const int now = event == FL_LEAVE ? -1 : segmentAt(Fl::event_x()); now != hovered_) {
            hovered_ = now;
            redraw();
        }
        return 1;
    case FL_PUSH:
        take_focus();
        select(segmentAt(Fl::event_x()));
        return 1;
    case FL_FOCUS:
    case FL_UNFOCUS:
        redraw();
        return 1;
    case FL_KEYBOARD:
        if (Fl::event_key() != FL_Left && Fl::event_key() != FL_Right) return 0;
        {
            const int step = Fl::event_key() == FL_Left ? -1 : 1, count = static_cast<int>(options_.size());
            int next = selected_ + step;
            while (next >= 0 && next < count && !options_[next].available) next += step;
            select(next);
        }
        return 1;
    default:
        return 0;
    }
}

void SegmentedControl::draw()
{
    clearBackground(*this);
    if (options_.empty()) return;
    if (options_.size() == 1) {
        drawText(fitText(options_[0].text, kStrong, w()), x(), y(), w(), h(), kStrong);
        return;
    }
    const int segment = segmentWidth(), count = static_cast<int>(options_.size());
    roundedRect(x(), y(), segment * count, h(), kRadius, kTrack);
    for (int i = 0; i < count; ++i) {
        const int left = x() + i * segment;
        const bool chosen = i == selected_;
        if (chosen) {
            roundedRect(left, y(), segment, h(), kRadius, kBrand);
            if (ringOn(this)) roundedFrame(left + 3, y() + 3, segment - 6, h() - 6, kRadius - 2, kBrand, kWhite, 1.5);
        } else if (i == hovered_ && options_[i].available) {
            roundedRect(left + 3, y() + 3, segment - 6, h() - 6, kRadius - 2, kBrandTint);
        }
        const TextStyle style{chosen ? kStrong.font : kBody.font, 14, chosen ? kWhite : options_[i].available ? kInk : kDisabledText};
        drawText(fitText(options_[i].text, style, segment - 12), left, y(), segment, h(), style, FL_ALIGN_CENTER);
    }
}

// ---- Overlay ------------------------------------------------------------------------------------

Overlay::Overlay() : Fl_Group(0, 0, kWindowWidth, kWindowHeight) {}

int Overlay::handle(int event)
{
    if (Fl_Group::handle(event)) return 1;
    switch (event) {
    case FL_PUSH:
    case FL_DRAG:
    case FL_RELEASE:
    case FL_ENTER:
    case FL_MOVE:
    case FL_LEAVE:
    case FL_MOUSEWHEEL:
        return 1;
    case FL_KEYBOARD:
        return Fl::event_state(FL_ALT) ? 0 : 1;  // Alt+F4 still belongs to Windows
    default:
        return 0;
    }
}

// ---- Dropdown -----------------------------------------------------------------------------------

Dropdown::Dropdown(int x, int y, int w, int h, std::function<void(const std::string&)> onChoose)
    : Fl_Widget(x, y, w, h), onChoose_(std::move(onChoose))
{}

void Dropdown::options(std::vector<Option> options, const std::string& selected)
{
    options_ = std::move(options);
    selected_ = indexOf(options_, selected);
    redraw();
}

void Dropdown::open()
{
    if (options_.size() < 2) return;
    Fl_Group::current(nullptr);
    auto* list = new DropdownList(*this, options_, selected_, [this](const std::string& value) {
        take_focus();
        if (value != options_[selected_].value) onChoose_(value);
    });
    window()->add(list);
    list->take_focus();
    window()->redraw();
}

int Dropdown::handle(int event)
{
    if (trackHover(*this, event, hovered_)) return 1;
    switch (event) {
    case FL_PUSH:
        take_focus();
        open();
        return 1;
    case FL_FOCUS:
    case FL_UNFOCUS:
        redraw();
        return 1;
    case FL_KEYBOARD: {
        const int key = Fl::event_key();
        if (key != FL_Up && key != FL_Down && key != ' ') return 0;
        open();
        return 1;
    }
    default:
        return 0;
    }
}

void Dropdown::draw()
{
    clearBackground(*this);
    if (options_.empty()) return;
    const bool ring = ringOn(this), choice = options_.size() > 1;
    roundedFrame(x(), y(), w(), h(), kRadius, choice ? kWhite : kHover,
                 ring ? kBrand : hovered_ && choice ? kBorderHover : kBorder, ring ? 2 : 1);
    const int room = w() - (choice ? 44 : 24);
    drawText(fitText(options_[selected_].text, kBody, room), x() + 12, y(), room, h(), kBody);
    if (!choice) return;
    const double cx = x() + w() - 18, cy = y() + h() / 2.0;
    polyline({{cx - 4.5, cy - 2}, {cx, cy + 2.5}, {cx + 4.5, cy - 2}}, 1.6, kMuted);
}

// ---- CheckBox -----------------------------------------------------------------------------------

CheckBox::CheckBox(int x, int y, int w, int h, std::string text, std::function<void()> onChange)
    : Fl_Check_Button(x, y, w, h), text_(std::move(text)), onChange_(std::move(onChange))
{
    callback([](Fl_Widget* self, void*) { static_cast<CheckBox*>(self)->onChange_(); });
}

int CheckBox::handle(int event)
{
    if (trackHover(*this, event, hovered_)) return 1;
    return Fl_Check_Button::handle(event);
}

void CheckBox::draw()
{
    constexpr int kSize = 18, kTextX = kSize + 10;
    clearBackground(*this);
    const int top = y() + (h() - kSize) / 2;
    if (value()) {
        roundedRect(x(), top, kSize, kSize, 4, hovered_ ? kBrandHover : kBrand);
        check(x() + kSize / 2.0, top + kSize / 2.0, 11, 2, kWhite);
    } else {
        roundedFrame(x(), top, kSize, kSize, 4, hovered_ ? kHover : kWhite, kBorderHover, 1.5);
    }
    const int width = std::min(textWidth(text_, kBody), w() - kTextX - 4);
    if (ringOn(this)) roundedFrame(x() + kTextX - 4, y() + 1, width + 8, h() - 2, 4, kWhite, kBrand, 2);
    drawText(text_, x() + kTextX, y(), w() - kTextX, h(), kBody);
}

// ---- Text fields --------------------------------------------------------------------------------

TextField::TextField(int x, int y, int w, int h, std::function<void()> onEdit)
    : Fl_Input(x, y, w, h), onEdit_(std::move(onEdit))
{
    styleField(*this, kBody.size);
    when(FL_WHEN_CHANGED);
    callback([](Fl_Widget* self, void*) { static_cast<TextField*>(self)->onEdit_(); });
}

int TextField::handle(int event)
{
    updateFieldFocus(*this, event);
    return Fl_Input::handle(event);
}

DetailsBox::DetailsBox(int x, int y, int w, int h) : Fl_Multiline_Output(x, y, w, h)
{
    styleField(*this, 13);
    wrap(1);
}

int DetailsBox::handle(int event)
{
    updateFieldFocus(*this, event);
    return Fl_Multiline_Output::handle(event);
}

// ---- Notice -------------------------------------------------------------------------------------

namespace {
constexpr int kNoticePadding = 12, kNoticeTextX = 40, kNoticeGap = 2;
constexpr Fl_Align kWrapped = FL_ALIGN_LEFT | FL_ALIGN_TOP | FL_ALIGN_WRAP;
}

Notice::Notice(int x, int y, int w) : Fl_Widget(x, y, w, 0) {}

int Notice::textWidth() const { return w() - kNoticeTextX - kNoticePadding; }

int Notice::titleHeight() const
{
    return title_.empty() ? 0 : wrappedHeight(title_, kStrong, textWidth()) + kNoticeGap;
}

void Notice::message(Kind kind, const std::string& title, const std::string& body)
{
    kind_ = kind;
    title_ = title;
    body_ = body;
    size(w(), titleHeight() + wrappedHeight(body_, kBody, textWidth()) + 2 * kNoticePadding);
    Fl_Widget::show();
    redraw();
}

void Notice::draw()
{
    clearBackground(*this);
    const Fl_Color tint = kind_ == Kind::Error ? kErrorTint : kind_ == Kind::Warning ? kWarningTint : kTrack;
    const Fl_Color accent = kind_ == Kind::Error ? kError : kind_ == Kind::Warning ? kWarning : kBrand;
    roundedRect(x(), y(), w(), h(), kRadius, tint);

    const double cx = x() + 20, cy = y() + kNoticePadding + 10;
    const double up = kind_ == Kind::Info ? -1 : 1;  // "i" is "!" upside down
    ring(cx, cy, 7.5, 1.5, accent);
    polyline({{cx, cy - 3.5 * up}, {cx, cy + 0.6 * up}}, 1.6, accent);
    polyline({{cx, cy + 3.5 * up}, {cx, cy + 3.6 * up}}, 1.8, accent);

    const TextStyle title{kStrong.font, kStrong.size, accent};
    const int top = y() + kNoticePadding, bodyTop = top + titleHeight();
    drawText(title_, x() + kNoticeTextX, top, textWidth(), titleHeight(), title, kWrapped);
    drawText(body_, x() + kNoticeTextX, bodyTop, textWidth(), y() + h() - bodyTop, kBody, kWrapped);
}
