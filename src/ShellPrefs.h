#pragma once

#include <QObject>
#include <QString>

// Settings > Appearance > Shell: which shell Basecamp starts with next time.
// The host reads the same key at start-up (app/interfaces/ShellChoice.h).
class ShellPrefs : public QObject {
    Q_OBJECT
    // "basecampium" or "legacy": what Basecamp starts with next time.
    Q_PROPERTY(QString chosen READ chosen NOTIFY chosenChanged)
    // The shell running now (this build of main_ui).
    Q_PROPERTY(QString running READ running CONSTANT)
    // The home role (docs/experiments/APP-ROLES.md): "" = Basecamp's own home
    // page, else the module name of the app the person picked.
    Q_PROPERTY(QString homeApp READ homeApp NOTIFY homeAppChanged)
    // Activity's mute: no toasts while on. What arrives still goes to
    // Activity (its important tier and the activity button's dot).
    Q_PROPERTY(bool toastsMuted READ toastsMuted WRITE setToastsMuted NOTIFY toastsMutedChanged)

public:
    explicit ShellPrefs(QObject* parent = nullptr);

    QString chosen() const;
    QString running() const;

    Q_INVOKABLE void choose(const QString& id);

    QString homeApp() const;
    Q_INVOKABLE void chooseHome(const QString& app);

    bool toastsMuted() const;
    void setToastsMuted(bool muted);

signals:
    void chosenChanged();
    void homeAppChanged();
    void toastsMutedChanged();
};
