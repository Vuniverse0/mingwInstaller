#include "ui/MainWindow.hpp"
#include "ui/Theme.hpp"

#include <FL/Fl.H>
#include <FL/platform.H>

#include <exception>

int main()
{
    try {
        theme::initialise();
        MainWindow window;
        window.show();
        return Fl::run();
    } catch (const std::exception& error) {
        MessageBoxA(nullptr, error.what(), "MinGW-W64 installer", MB_OK | MB_ICONERROR);
        return 1;
    }
}
