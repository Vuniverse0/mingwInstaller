#pragma once
#include "Pages.hpp"
#include "Sidebar.hpp"

#include <FL/Fl_Double_Window.H>

/// Asks inside the window whether a running installation should be stopped.
class StopQuestion : public Overlay {
public:
    StopQuestion(std::function<void()> onKeep, std::function<void()> onStop);
    void open();

private:
    void draw() override;
    int handle(int event) override;
    Button keep_, stop_;
};

/// Switches between the pages and connects them with the engine, which it polls from a timer.
class MainWindow : public Fl_Double_Window {
public:
    MainWindow();
    ~MainWindow() override;

private:
    enum class Activity { None, LoadingCatalog, Installing };

    void draw() override;
    int handle(int event) override;
    void open(Page& page, int step);
    void openAbout();
    void loadCatalog();
    void startInstall();
    void cancelInstall();
    void retry();
    void requestClose();

    void run(Activity activity);
    static void tick(void* self);
    void pollCatalog();
    void pollInstall();
    void installEnded(const Progress& result);

    CatalogLoader catalog_;
    Installer installer_;
    Activity activity_ = Activity::None;
    std::chrono::steady_clock::time_point activitySince_;
    bool closeWhenStopped_ = false;

    // The order below is the Tab order; the question must stay last to be drawn on top.
    BuildPage buildPage_;
    LocationPage locationPage_;
    InstallPage installPage_;
    DonePage donePage_;
    ErrorPage errorPage_;
    AboutPage aboutPage_;
    Sidebar sidebar_;
    StopQuestion question_;
    Page* page_ = nullptr;
    Page* beforeAbout_ = nullptr;
};
