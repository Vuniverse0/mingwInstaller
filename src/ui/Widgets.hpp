#pragma once
#include "Theme.hpp"

#include <FL/Fl_Button.H>
#include <FL/Fl_Check_Button.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_Multiline_Output.H>

#include <functional>
#include <string>
#include <vector>

/// Static text on a plain background. Repaints only when something really changed.
class Label : public Fl_Widget {
public:
    enum class Fit { Wrap, EllipsisEnd, EllipsisMiddle };
    Label(int x, int y, int w, int h, const theme::TextStyle& style, std::string text = {}, Fit fit = Fit::Wrap,
          Fl_Align align = FL_ALIGN_LEFT);
    void text(const std::string& value);
    /// Sets the text and makes the widget as high as the wrapped text needs.
    void textAndHeight(const std::string& value);

private:
    void draw() override;
    theme::TextStyle style_;
    std::string text_;
    Fit fit_;
};

class Button : public Fl_Button {
public:
    enum class Kind { Primary, Quiet, Link };
    Button(int x, int y, int w, int h, Kind kind, std::string text, std::function<void()> action);
    void text(const std::string& value);
    void enabled(bool on);

protected:
    int handle(int event) override;
    bool hovered() const { return hovered_; }
    const std::string& text() const { return text_; }

private:
    void draw() override;
    Kind kind_;
    std::string text_;
    std::function<void()> action_;
    bool hovered_ = false;
};

struct Option {
    std::string value, text;
    bool available = true;  ///< false: shown grey, can't be chosen
};

/// A row of mutually exclusive choices. A single option is shown as plain text.
class SegmentedControl : public Fl_Widget {
public:
    SegmentedControl(int x, int y, int w, int h, std::function<void(const std::string&)> onChoose);
    void options(std::vector<Option> options, const std::string& selected);

private:
    void draw() override;
    int handle(int event) override;
    int segmentWidth() const;
    int segmentAt(int px) const;
    void select(int index);
    std::vector<Option> options_;
    int selected_ = 0, hovered_ = -1;
    std::function<void(const std::string&)> onChoose_;
};

/// Something drawn over the whole window that keeps the mouse and keyboard away from what is below.
class Overlay : public Fl_Group {
public:
    Overlay();
protected:
    int handle(int event) override;
};

class Dropdown : public Fl_Widget {
public:
    Dropdown(int x, int y, int w, int h, std::function<void(const std::string&)> onChoose);
    void options(std::vector<Option> options, const std::string& selected);

private:
    void draw() override;
    int handle(int event) override;
    void open();
    std::vector<Option> options_;
    std::size_t selected_ = 0;
    bool hovered_ = false;
    std::function<void(const std::string&)> onChoose_;
};

class CheckBox : public Fl_Check_Button {
public:
    CheckBox(int x, int y, int w, int h, std::string text, std::function<void()> onChange = [] {});

private:
    void draw() override;
    int handle(int event) override;
    std::string text_;
    std::function<void()> onChange_;
    bool hovered_ = false;
};

class TextField : public Fl_Input {
public:
    TextField(int x, int y, int w, int h, std::function<void()> onEdit);

private:
    int handle(int event) override;
    std::function<void()> onEdit_;
};

/// Read-only text that can be selected and scrolled.
class DetailsBox : public Fl_Multiline_Output {
public:
    DetailsBox(int x, int y, int w, int h);

private:
    int handle(int event) override;
};

/// A tinted message inside the page.
class Notice : public Fl_Widget {
public:
    enum class Kind { Info, Warning, Error };
    Notice(int x, int y, int w);
    /// Also sets the height the message needs. The title may be empty.
    void message(Kind kind, const std::string& title, const std::string& body);

private:
    void draw() override;
    int textWidth() const;
    int titleHeight() const;
    Kind kind_ = Kind::Info;
    std::string title_, body_;
};
