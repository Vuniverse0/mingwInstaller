#pragma once
#include "../app/Installer.hpp"
#include "../platform/System.hpp"
#include "Widgets.hpp"

#include <array>
#include <chrono>
#include <functional>
#include <memory>
#include <optional>
#include <string>

/// One screen of the installer: the area to the right of the sidebar.
class Page : public Fl_Group {
public:
    virtual void activatePrimary() {}   ///< Enter
    virtual void focusFirst() {}        ///< called when the page appears

protected:
    Page();
    static constexpr int kButtonsY = theme::kWindowHeight - 32 - theme::kControlHeight;
    static constexpr int kRight = theme::kContentX + theme::kContentWidth;
};

/// Step 1. Shows a loading state until it gets the list of builds.
class BuildPage : public Page {
public:
    explicit BuildPage(std::function<void()> onContinue);
    void showLoading();
    void animate(double seconds);              ///< moves the loading indicator
    void showBuilds(std::vector<Build> builds);  ///< throws Error when the list is empty
    const Build& build() const { return selection_->build(); }
    void activatePrimary() override;
    void focusFirst() override;

private:
    class Spinner : public Fl_Widget {
    public:
        Spinner(int x, int y, int size) : Fl_Widget(x, y, size, size) {}
        void turn(double turn);
    private:
        void draw() override;
        double turn_ = 0;
    };
    struct Row {
        Row(int y, Field field, const char* title, std::function<void(Field, const std::string&)> choose);
        Field field;
        Label title;
        SegmentedControl control;
        Label help;
    };

    void choose(Field field, const std::string& value);
    void refresh();
    std::vector<Option> optionsOf(Field field) const;
    std::vector<Option> segmentsOf(Field field) const;

    std::optional<Selection> selection_;
    Label heading_;
    Spinner spinner_;
    Label loading_;
    Fl_Group form_;
    Label intro_, versionTitle_, revisionTitle_;
    Dropdown version_, revision_;
    std::array<Row, 4> rows_;
    Label file_, size_;
    Button continue_;
};

/// Step 2.
class LocationPage : public Page {
public:
    LocationPage(std::function<void()> onBack, std::function<void()> onInstall);
    ~LocationPage() override;
    void build(const Build& build);
    void showCancelled();
    InstallOptions options() const;
    void activatePrimary() override;
    void focusFirst() override;

private:
    void edited();
    void browse();
    void inspect();
    void layOut();
    void updateInstallButton();
    void install();
    static void inspectLater(void* self);

    Build build_;
    Target target_;
    bool blocked_ = true;
    std::function<void()> onInstall_;
    Label heading_, folderTitle_;
    TextField folder_;
    Button browse_;
    Label result_, space_;
    Notice notice_;
    CheckBox replace_;
    Notice warning_;
    CheckBox startMenu_, desktop_;
    Notice cancelled_;
    Button back_, install_;
};

/// Step 3.
class InstallPage : public Page {
public:
    explicit InstallPage(std::function<void()> onCancel);
    void begin(const Build& build);
    void cancelling();
    void update(const Progress& progress);  ///< call often: it also drives the animation
    void focusFirst() override;

private:
    using Clock = std::chrono::steady_clock;
    int handle(int event) override;
    void describeStage(const Progress& progress);

    /// One bar made of a part for each stage. A finished part stays full, so it never runs backwards.
    class StageBar : public Fl_Widget {
    public:
        StageBar(int x, int y, int w);
        void reset();
        void update(int part, double fraction, bool unknown, double elapsed);
    private:
        static constexpr int kParts = 4;
        void draw() override;
        std::array<double, kParts> shown_{};
        int part_ = 0;
        double sweep_ = -1;  ///< position of the moving piece, negative when it is not shown
        double waiting_ = 0;
    };

    Label heading_, build_, stage_, percent_;
    StageBar bar_;
    Label amount_, rate_, item_;
    Button cancel_;
    bool cancelling_ = false;
    Stage current_ = Stage::Idle;
    Clock::time_point lastFrame_, lastText_;
};

/// Shown after a successful installation.
class DonePage : public Page {
public:
    explicit DonePage(std::function<void()> onFinish);
    void present(const Build& build, const Progress& result);
    void activatePrimary() override;
    void focusFirst() override;

private:
    class Mark : public Fl_Widget {
    public:
        Mark(int x, int y, int size) : Fl_Widget(x, y, size, size) {}
    private:
        void draw() override;
    };
    std::string installedPath_;
    Mark mark_;
    Label heading_, summary_, pathTitle_, path_;
    Notice warnings_;
    Button terminal_, folder_, finish_;
};

class ErrorPage : public Page {
public:
    ErrorPage(std::function<void()> onBack, std::function<void()> onRetry);
    void present(const Failure& failure, bool canGoBack);
    void activatePrimary() override;
    void focusFirst() override;

private:
    class Mark : public Fl_Widget {
    public:
        Mark(int x, int y, int size) : Fl_Widget(x, y, size, size) {}
    private:
        void draw() override;
    };
    void toggleDetails();
    Mark mark_;
    Label heading_, advice_;
    Button toggle_, copy_;
    DetailsBox details_;
    Button back_, retry_;
};

/// Who made this. Opened from the sidebar at any time, also while installing.
class AboutPage : public Page {
public:
    explicit AboutPage(std::function<void()> onBack);
    void activatePrimary() override;
    void focusFirst() override;

private:
    /// Coffee-coloured, with a cup in front of the text.
    class CoffeeButton : public Button {
    public:
        using Button::Button;
    private:
        void draw() override;
    };

    Label heading_, intro_, authorTitle_, author_;
    Button profile_, source_;
    Label thanks_;
    CoffeeButton donate_;
    Label credits_;
    Button builds_, back_;
};
