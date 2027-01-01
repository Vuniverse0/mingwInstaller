#include "MainWindow.hpp"

#include <FL/Fl.H>
#include <FL/platform.H>

using namespace theme;

namespace {
constexpr double kFrame = 1.0 / 30;
constexpr int kPanelWidth = 440, kPanelHeight = 176, kPanelPadding = 24;
constexpr int kPanelX = (kWindowWidth - kPanelWidth) / 2, kPanelY = (kWindowHeight - kPanelHeight) / 2;
constexpr int kPanelButtonsY = kPanelY + kPanelHeight - kPanelPadding - kControlHeight;
}

// ---- StopQuestion -------------------------------------------------------------------------------

StopQuestion::StopQuestion(std::function<void()> onKeep, std::function<void()> onStop)
    : keep_(kPanelX + kPanelWidth - kPanelPadding - 152, kPanelButtonsY, 152, kControlHeight, Button::Kind::Primary,
            "Keep installing", std::move(onKeep)),
      stop_(keep_.x() - 8 - 128, kPanelButtonsY, 128, kControlHeight, Button::Kind::Quiet, "Stop and close", std::move(onStop))
{
    end();
    hide();
}

void StopQuestion::open()
{
    show();
    keep_.take_focus();
}

void StopQuestion::draw()
{
    roundedRect(0, 0, w(), h(), 0, kNavy, 0.45);
    shadow(kPanelX, kPanelY, kPanelWidth, kPanelHeight, 10);
    roundedRect(kPanelX, kPanelY, kPanelWidth, kPanelHeight, 10, kWhite);
    const int x = kPanelX + kPanelPadding, width = kPanelWidth - 2 * kPanelPadding;
    drawText("Stop the installation?", x, kPanelY + 20, width, 28, {FL_HELVETICA_BOLD, 18, kInk});
    drawText("The build will not be installed.", x, kPanelY + 56, width, 40, kSecondary,
             FL_ALIGN_LEFT | FL_ALIGN_TOP | FL_ALIGN_WRAP);
    draw_children();
}

int StopQuestion::handle(int event)
{
    if (event == FL_KEYBOARD && Fl::event_key() == FL_Escape) {
        keep_.do_callback();
        return 1;
    }
    return Overlay::handle(event);
}

// ---- MainWindow ---------------------------------------------------------------------------------

MainWindow::MainWindow()
    : Fl_Double_Window(kWindowWidth, kWindowHeight, "MinGW-W64 installer"),
      buildPage_([this] {
          locationPage_.build(buildPage_.build());
          open(locationPage_, 1);
      }),
      locationPage_([this] { open(buildPage_, 0); }, [this] { startInstall(); }),
      installPage_([this] { cancelInstall(); }), donePage_([this] { hide(); }),
      errorPage_([this] { open(locationPage_, 1); }, [this] { retry(); }),
      aboutPage_([this] { open(*beforeAbout_, sidebar_.step()); }), sidebar_([this] { openAbout(); }),
      question_([this] { question_.hide(); installPage_.focusFirst(); },
                [this] {
                    closeWhenStopped_ = true;
                    question_.hide();
                    cancelInstall();
                })
{
    end();
    size_range(w(), h(), w(), h());
    icon(reinterpret_cast<const void*>(LoadIconW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1))));
    callback([](Fl_Widget* self, void*) { static_cast<MainWindow*>(self)->requestClose(); });

    int left, top, width, height;
    Fl::screen_work_area(left, top, width, height);
    position(left + (width - w()) / 2, top + (height - h()) / 2);
    loadCatalog();
}

MainWindow::~MainWindow() { Fl::remove_timeout(tick, this); }

void MainWindow::draw()
{
    // Overlays are translucent: when one is open, everything under the damaged area has to be drawn again.
    for (int i = 0; i < children(); ++i)
        if (child(i)->visible() && dynamic_cast<Overlay*>(child(i))) clear_damage(FL_DAMAGE_ALL);
    Fl_Double_Window::draw();
}

int MainWindow::handle(int event)
{
    if (Fl_Double_Window::handle(event)) return 1;
    const bool enter = Fl::event_key() == FL_Enter || Fl::event_key() == FL_KP_Enter;
    if ((event == FL_KEYBOARD || event == FL_SHORTCUT) && enter && !question_.visible()) {
        page_->activatePrimary();
        return 1;
    }
    return 0;
}

void MainWindow::open(Page& page, int step)
{
    if (page_ && page_ != &page) page_->hide();
    page_ = &page;
    page.show();
    page.redraw();
    page.focusFirst();
    sidebar_.step(step);
}

void MainWindow::openAbout()
{
    if (page_ == &aboutPage_) return;
    beforeAbout_ = page_;
    open(aboutPage_, sidebar_.step());
}

void MainWindow::loadCatalog()
{
    buildPage_.showLoading();
    open(buildPage_, 0);
    catalog_.start();
    run(Activity::LoadingCatalog);
}

void MainWindow::startInstall()
{
    const InstallOptions options = locationPage_.options();
    installPage_.begin(options.build);
    open(installPage_, 2);
    installer_.start(options);
    run(Activity::Installing);
}

void MainWindow::cancelInstall()
{
    installer_.cancel();
    installPage_.cancelling();
}

void MainWindow::retry()
{
    if (catalog_.state() == CatalogLoader::State::Failed) loadCatalog();
    else startInstall();
}

void MainWindow::requestClose()
{
    if (Fl::event() == FL_SHORTCUT && Fl::event_key() == FL_Escape) return;  // FLTK closes windows on Esc
    if (activity_ != Activity::Installing) hide();
    else if (!closeWhenStopped_ && !question_.visible()) question_.open();
}

void MainWindow::run(Activity activity)
{
    activity_ = activity;
    activitySince_ = std::chrono::steady_clock::now();
    Fl::remove_timeout(tick, this);
    Fl::add_timeout(kFrame, tick, this);
}

void MainWindow::tick(void* self)
{
    auto* window = static_cast<MainWindow*>(self);
    if (window->activity_ == Activity::LoadingCatalog) window->pollCatalog();
    else if (window->activity_ == Activity::Installing) window->pollInstall();
    if (window->activity_ != Activity::None) Fl::repeat_timeout(kFrame, tick, self);
}

void MainWindow::pollCatalog()
{
    const std::chrono::duration<double> elapsed = std::chrono::steady_clock::now() - activitySince_;
    buildPage_.animate(elapsed.count());
    const auto state = catalog_.state();
    if (state == CatalogLoader::State::Loading) return;

    activity_ = Activity::None;
    if (state != CatalogLoader::State::Ready) {
        errorPage_.present(catalog_.failure(), false);
        open(errorPage_, 0);
        return;
    }
    try {
        buildPage_.showBuilds(catalog_.takeBuilds());
        open(buildPage_, 0);
    } catch (const Error& error) {
        errorPage_.present({error.code(), error.what()}, false);
        open(errorPage_, 0);
    }
}

void MainWindow::pollInstall()
{
    const Progress progress = installer_.progress();
    if (progress.stage == Stage::Done || progress.stage == Stage::Failed) installEnded(progress);
    else installPage_.update(progress);
}

void MainWindow::installEnded(const Progress& result)
{
    activity_ = Activity::None;
    question_.hide();
    if (result.stage == Stage::Done) {
        donePage_.present(locationPage_.options().build, result);
        open(donePage_, Sidebar::kStepCount);
        return;
    }
    if (closeWhenStopped_) {
        hide();
        return;
    }
    Failure failure = result.failure.value_or(Failure{});
    if (failure.code == ErrorCode::Cancelled) {
        locationPage_.showCancelled();
        open(locationPage_, 1);
    } else {
        failure.detail += (failure.detail.empty() ? "" : "\n") + locationPage_.options().build.name;
        errorPage_.present(failure, true);
        open(errorPage_, 2);
    }
}
