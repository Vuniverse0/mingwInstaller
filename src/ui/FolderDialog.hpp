#pragma once
#include <optional>
#include <string>

class Fl_Window;

/// The Windows folder picker. FLTK's own chooser still opens the old directory tree, so it is not used here.
/// Starts in `folder` or its nearest existing parent. Returns nothing when the user closes the dialog.
std::optional<std::string> chooseFolder(Fl_Window* owner, const std::string& folder);
