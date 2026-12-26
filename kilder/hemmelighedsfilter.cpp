#include "hemmelighedsfilter.h"

#include <QRegExp>

QString Hemmelighedsfilter::filtrer(const QString& text)
{
    QString result = text;
    result.replace(QRegExp("gh[pouhr]_[A-Za-z0-9]{20,}"), "[FILTRERET]");
    result.replace(QRegExp("github_pat_[A-Za-z0-9_]{20,}"), "[FILTRERET]");
    result.replace(QRegExp("sk-[A-Za-z0-9_-]{20,}"), "[FILTRERET]");
    result.replace(QRegExp("xox[baprs]-[A-Za-z0-9-]{10,}"), "[FILTRERET]");
    result.replace(QRegExp("Bearer\\s+[A-Za-z0-9._~-]+", Qt::CaseInsensitive),
                   "Bearer [FILTRERET]");
    result.replace(QRegExp("eyJ[A-Za-z0-9_-]{8,}\\.[A-Za-z0-9_-]{8,}\\.[A-Za-z0-9_-]{8,}"),
                   "[FILTRERET]");
    result.replace(QRegExp("-----BEGIN [A-Z ]*PRIVATE KEY-----[\\s\\S]*?-----END [A-Z ]*PRIVATE KEY-----"),
                   "[FILTRERET PRIVAT NØGLE]");
    QRegExp navngiven("(MISTRAL_API_KEY|GH_TOKEN|GITHUB_TOKEN|API_KEY|ACCESS_TOKEN|SECRET_KEY|TOKEN)\\s*[:=]\\s*[^\\s]+",
                      Qt::CaseInsensitive);
    int position = 0;
    while ((position = navngiven.indexIn(result, position)) != -1) {
        const QString name = navngiven.cap(1);
        const int length = navngiven.cap(0).size();
        const QString replacement = name + "=[FILTRERET]";
        result.replace(position, length, replacement);
        position += replacement.size();
    }
    return result;
}
