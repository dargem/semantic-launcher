#pragma once

#include "src/data/result.hpp"
#include <QFileInfo>
#include <optional>

class DesktopUtils
{
public:
    // Parses a .desktop file into a File. Returns nullopt for entries that shouldn't be listed
    // (hidden, not an application, not shown in this desktop, missing Exec, ...).
    // check_try_exec: skip the entry if its TryExec binary isn't installed. Disable for .desktop
    // files embedded in an AppImage, where TryExec refers to a path inside the image.
    static std::optional<File> load_entry(const QFileInfo& desktop_file, bool check_try_exec = true);
};
