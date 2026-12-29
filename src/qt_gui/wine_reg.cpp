#include "wine_reg.h"

#include <QDateTime>
#include <QFile>
#include <QSaveFile>
#include <QStringList>

static QString regEscape(QString s)
{
  s.replace(QLatin1String("\\"), QLatin1String("\\\\"));
  s.replace(QLatin1String("\""), QLatin1String("\\\""));
  return s;
}

bool setWineUserRegString(const QString &prefix, const QString &key,
                          const QString &name, const QString &value)
{
  const QString path = prefix + QLatin1String("/user.reg");
  QFile in(path);
  if (!in.open(QIODevice::ReadOnly | QIODevice::Text)) {
    return false;
  }
  const QString content = QString::fromUtf8(in.readAll());
  in.close();

  // Drop the key's old block: from its header up to the next header.
  const QString header = QLatin1Char('[') + regEscape(key) + QLatin1Char(']');
  QStringList kept;
  bool skipping = false;
  for (const QString &line : content.split(QLatin1Char('\n'))) {
    if (line.startsWith(QLatin1Char('['))) {
      skipping = line.startsWith(header, Qt::CaseInsensitive);
    }
    if (!skipping) {
      kept << line;
    }
  }

  QString out = kept.join(QLatin1Char('\n'));
  if (!out.endsWith(QLatin1Char('\n'))) {
    out += QLatin1Char('\n');
  }
  out += QString::fromLatin1("\n%1 %2\n\"%3\"=\"%4\"\n")
             .arg(header)
             .arg(QDateTime::currentSecsSinceEpoch())
             .arg(regEscape(name), regEscape(value));

  QSaveFile file(path);
  if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
    return false;
  }
  file.write(out.toUtf8());
  return file.commit();
}
