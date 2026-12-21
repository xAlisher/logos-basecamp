#pragma once

#include <logos/installer/Trust.h>

#include <QList>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

// Apps whose names match, or nearly match, an app from another publisher
// (#680). A link or a repository can offer "Address Book" or "Adress Book"
// signed by anyone; the install dialogs name the app it can be mistaken for,
// where it is listed and who signed each, so two look-alikes show two keys.
//
// Two names match when their keys (key()) are equal, and nearly match when
// their confusable skeletons are equal or, both at least five characters
// long, one edit apart. A key is the name in NFKC, case-folded, without
// `_`, `-`, `.` and spaces. The skeleton is Unicode's (UTS #39, ICU's spoof
// checker, which Basecamp already links for publisher names): "Аddress" in
// Cyrillic and "Address" share one, as do "rn" and "m".
//
// An app is compared, by its package name and its display name, with the
// apps of every repository that is on and every installed app, never with
// one from the same publisher: the same key, or Logos's keys (and what
// Basecamp ships) on both sides. An unsigned app has no publisher to be the
// same as. Its own listing (the same name in the same repository) and the
// installed copy it would replace are not compared: the install dialog says
// already when that copy was signed by someone else.
namespace logos::samename {

struct App {
    QString name;           // the package name
    QString displayName;    // the manifest's display_name, if any
    QString did;            // the key that signed it; empty when unsigned
    QString repositoryUrl;  // where it is listed; empty for an installed copy
    QString repository;     // that repository's name, as shown
    bool installed = false;
    bool bundled = false;   // ships with Basecamp: Logos's
};

// `text` as names compare: NFKC, case-folded, without `_ - .` and spaces.
QString key(const QString& text);

// key(), then Unicode's confusable skeleton of it, case-folded again.
QString skeleton(const QString& text);

// "same" when key(a) == key(b); "lookalike" when their skeletons are equal or,
// both at least five characters long, one edit apart; "" otherwise.
QString compare(const QString& a, const QString& b);

// Whether `a` and `b` are signed by one publisher: the same key, or Logos's
// on both sides (any of `logos`'s keys, or shipped with Basecamp).
bool samePublisher(const App& a, const App& b, const trust::LogosKeys& logos = trust::logosKeys());

// `summary` (trust::summary() for `app`) with what the dialog says about its
// name:
//   sameNames           [{app, name, displayName, repository, installed,
//                        kind, fingerprint, logos, ownFingerprint, ownLogos}]
//                       one per app of `others` it matches ("same") or nearly
//                       matches ("lookalike"), from another publisher. `app`
//                       is this app's name as shown. needsPrompt is set when
//                       there is one.
//   sameNamesUnchecked  `others` couldn't be read (`othersRead` false): the
//                       dialog says it couldn't check, never nothing (G2).
// Every name in it has been through trust::shown(). A summary for no app
// (`app.name` empty) is returned as it is.
QVariantMap withSameNames(QVariantMap summary, const App& app, const QList<App>& others, bool othersRead,
                          const trust::LogosKeys& logos = trust::logosKeys());

// The apps (`ui_qml`) a catalogue lists (package_downloader's getCatalog()
// rows), each by its newest release, but those of a repository switched off
// in `repositories` (listRepositories()).
QList<App> catalogApps(const QVariantList& catalog, const QVariantList& repositories);

// The apps package_manager lists as installed (getInstalledPackages()).
QList<App> installedApps(const QVariantList& installed);

} // namespace logos::samename
