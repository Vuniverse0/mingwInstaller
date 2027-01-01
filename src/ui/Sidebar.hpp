#pragma once
#include "Widgets.hpp"

/// The brand column: logo, steps, version and links.
class Sidebar : public Fl_Group {
public:
    explicit Sidebar(std::function<void()> onAbout);
    /// Steps before `current` are shown as done. Pass kStepCount when everything is finished.
    void step(int current);
    int step() const { return current_; }
    static constexpr int kStepCount = 3;

private:
    class Link : public Button {
    public:
        Link(int x, int y, std::string text, std::function<void()> action);
    private:
        void draw() override;
    };

    void draw() override;
    void drawStep(int index) const;
    int current_ = 0;
    Link about_, report_;
};
