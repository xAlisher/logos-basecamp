// srcdeps: ShellPrefs.cpp
//
// Settings > Appearance: the Basecamp shell's layout (tabs or desktop) and the
// desktop's wallpaper, kept for the next start (src/ShellPrefs).

#include "ShellPrefs.h"
#include "ShellChoice.h"

#include <QCoreApplication>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

class TestShellPrefs : public QObject
{
    Q_OBJECT

    QTemporaryDir m_dir;

private slots:
    void initTestCase()
    {
        QVERIFY(m_dir.isValid());
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_dir.path());
        QCoreApplication::setOrganizationName(QStringLiteral("ShellPrefsTest"));
        QCoreApplication::setApplicationName(QStringLiteral("ShellPrefsTest"));
    }
    void init() { QSettings().clear(); }

    void aFreshProfileUsesTabs()
    {
        ShellPrefs prefs;
        QCOMPARE(prefs.layout(), QStringLiteral("tabs"));
        QVERIFY(!prefs.desktopRunning());
    }

    void desktopIsKeptForTheNextStart()
    {
        ShellPrefs prefs;
        QSignalSpy changed(&prefs, &ShellPrefs::layoutChanged);
        prefs.chooseLayout(QStringLiteral("desktop"));
        prefs.chooseLayout(QStringLiteral("desktop"));
        QCOMPARE(changed.count(), 1);
        QCOMPARE(ShellPrefs().layout(), QStringLiteral("desktop"));
        // Applies at the next start, not to this run.
        QVERIFY(!prefs.desktopRunning());
        prefs.chooseLayout(QStringLiteral("tabs"));
        QVERIFY(!QSettings().contains(ShellChoice::layoutKey()));
    }

    void choosingALayoutCountsAsChoosingTheShell()
    {
        // So a layout that fails to start falls back to Legacy at the first strike.
        QSettings().setValue(QStringLiteral("BasecampShell/strikes"), 1);
        ShellPrefs().chooseLayout(QStringLiteral("desktop"));
        QSettings s;
        QVERIFY(s.contains(ShellChoice::settingsKey()));
        QVERIFY(!s.contains(QStringLiteral("BasecampShell/strikes")));
    }

    void anUnknownLayoutIsIgnored()
    {
        ShellPrefs prefs;
        prefs.chooseLayout(QStringLiteral("/tmp/evil"));
        QCOMPARE(prefs.layout(), QStringLiteral("tabs"));
        QSettings().setValue(ShellChoice::layoutKey(), QStringLiteral("other"));
        QCOMPARE(prefs.layout(), QStringLiteral("tabs"));
    }

    void wallpaperDefaultsToThePhotoFitted()
    {
        ShellPrefs prefs;
        QCOMPARE(prefs.wallpaper(), QStringLiteral("basecamp"));
        QCOMPARE(prefs.wallpaperFit(), QStringLiteral("fit"));
        QVERIFY(prefs.wallpaperPath().startsWith(QLatin1Char(':')));
    }

    void plainHasNoImage()
    {
        ShellPrefs prefs;
        QSignalSpy changed(&prefs, &ShellPrefs::wallpaperChanged);
        prefs.setWallpaper(QStringLiteral("plain"));
        QCOMPARE(changed.count(), 1);
        QCOMPARE(ShellPrefs().wallpaper(), QStringLiteral("plain"));
        QVERIFY(prefs.wallpaperPath().isEmpty());
    }

    void onlyKnownWallpapersAndFits()
    {
        ShellPrefs prefs;
        prefs.setWallpaper(QStringLiteral("/home/someone/secret.png"));
        QCOMPARE(prefs.wallpaper(), QStringLiteral("basecamp"));
        prefs.setWallpaperFit(QStringLiteral("tile"));
        QCOMPARE(prefs.wallpaperFit(), QStringLiteral("fit"));
        prefs.setWallpaperFit(QStringLiteral("stretch"));
        QCOMPARE(ShellPrefs().wallpaperFit(), QStringLiteral("stretch"));
    }
};

QTEST_MAIN(TestShellPrefs)
#include "shell_prefs_test.moc"
