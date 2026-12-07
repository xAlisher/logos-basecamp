// Which shell Basecamp starts (app/interfaces/ShellChoice.h).

#include "ShellChoice.h"

#include <QTest>

class TestShellChoice : public QObject
{
    Q_OBJECT

private slots:
    void aFreshProfileStartsTheDefaultShell()
    {
        QCOMPARE(ShellChoice::startShell({}, false, {}, true), ShellChoice::defaultShell());
    }
    void noDefaultShellShippedMeansLegacy()
    {
        QCOMPARE(ShellChoice::startShell({}, false, {}, false), QString());
    }
    void legacyChoicesStartLegacy()
    {
        for (const QString& v : {QStringLiteral("legacy"), QStringLiteral("default"), QString()})
            QCOMPARE(ShellChoice::startShell({}, true, v, true), QString());
    }
    void theEnvironmentWins()
    {
        QCOMPARE(ShellChoice::startShell(QStringLiteral("legacy"), true, QStringLiteral("basecampium"), true), QString());
        QCOMPARE(ShellChoice::startShell(QStringLiteral("basecampium"), true, QStringLiteral("legacy"), true),
                 ShellChoice::defaultShell());
    }
    void unknownShellsNeverLoad()
    {
        // Only a shell shipped with the host starts: a stray value or a path
        // can't make it load an arbitrary library.
        QCOMPARE(ShellChoice::startShell({}, true, QStringLiteral("/tmp/evil"), true), QString());
        QCOMPARE(ShellChoice::startShell(QStringLiteral("other"), false, {}, true), QString());
    }
    void aChosenShellFallsBackSooner()
    {
        QCOMPARE(ShellChoice::strikesToFallBack(true), 1);
        QCOMPARE(ShellChoice::strikesToFallBack(false), 2);
    }
    void namesPeopleSee()
    {
        QCOMPARE(ShellChoice::displayName(QStringLiteral("basecampium")), QStringLiteral("Basecamp"));
        QCOMPARE(ShellChoice::displayName(QStringLiteral("legacy")), QStringLiteral("Basecamp Legacy"));
    }
};

QTEST_GUILESS_MAIN(TestShellChoice)
#include "shell_choice_test.moc"
