import QtQuick

import Basecamp.Home

// Basecampium's New tab: Home's page on Basecamp's home service, and the
// shell's launcher, as it has no sidebar.
WelcomePage {
    home: backend.home
    launcher: true
}
