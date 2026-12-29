#ifndef WINE_REG__H
#define WINE_REG__H

#include <QString>

// Sets a REG_SZ value under HKEY_CURRENT_USER by editing the prefix's
// user.reg directly, without running wine. Running a wine other than the one
// that made the prefix (system wine on a Proton prefix) makes it update the
// whole prefix first. The key's old block is replaced, so stale values
// under it are dropped. key uses single backslashes, e.g.
// "Software\\NaturalPoint\\NATURALPOINT\\NPClient Location".
// Wine must not be running in the prefix: the wineserver keeps the registry
// in memory and writes it back when it exits.
bool setWineUserRegString(const QString &prefix, const QString &key,
                          const QString &name, const QString &value);

#endif
