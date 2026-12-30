#pragma once

#include <QString>

// Whether the home screen's welcome was closed in this user dir:
// <user dir>/welcome.ini. Not QSettings' own place: --user-dir then has its
// own welcome, as with OnboardingState.
namespace WelcomeState {

bool closed(const QString& baseDir);

// False if it couldn't be written: the welcome is back at the next start.
bool close(const QString& baseDir);

} // namespace WelcomeState
