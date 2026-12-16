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
    // The Basecamp shell's layout: "tabs" (default) or "desktop" (apps in
    // windows on a wallpaper, with a dock). `layout` is what it starts with
    // next time, `runningLayout` what this run was built with ("" in Legacy).
    Q_PROPERTY(QString layout READ layout NOTIFY layoutChanged)
    Q_PROPERTY(QString runningLayout READ runningLayout CONSTANT)
    // The desktop layout's wallpaper: "basecamp" (the built-in photo) or "plain"
    // (the theme's background); `wallpaperFit` is "fit" (the whole image, the
    // spare room blurred), "fill" (covers, crops) or "stretch".
    Q_PROPERTY(QString wallpaper READ wallpaper WRITE setWallpaper NOTIFY wallpaperChanged)
    Q_PROPERTY(QString wallpaperFit READ wallpaperFit WRITE setWallpaperFit NOTIFY wallpaperChanged)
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

    QString layout() const;
    Q_INVOKABLE void chooseLayout(const QString& layout);
    QString runningLayout() const { return m_runningLayout; }
    bool desktopRunning() const { return m_runningLayout == QLatin1String("desktop"); }

    Q_INVOKABLE void choose(const QString& id);

    QString homeApp() const;
    Q_INVOKABLE void chooseHome(const QString& app);

    bool toastsMuted() const;
    void setToastsMuted(bool muted);

    QString wallpaper() const;
    void setWallpaper(const QString& id);
    QString wallpaperFit() const;
    void setWallpaperFit(const QString& fit);
    // What the desktop paints: a qrc path, or empty for plain.
    QString wallpaperPath() const;

signals:
    void chosenChanged();
    void layoutChanged();
    void wallpaperChanged();
    void homeAppChanged();
    void toastsMutedChanged();

private:
    QString m_runningLayout;
};
