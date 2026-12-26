#include "konfiguration.h"

#include <QFile>
#include <QSettings>
#include <QSysInfo>

#include "terminalpolicy.h"

static QString laesMaskinelModel()
{
    const QStringList stier = QStringList()
        << "/proc/device-tree/model"
        << "/sys/firmware/devicetree/base/model"
        << "/sys/devices/virtual/dmi/id/product_name";
    for (int i = 0; i < stier.size(); ++i) {
        QFile fil(stier.at(i));
        if (!fil.open(QIODevice::ReadOnly))
            continue;
        QByteArray data = fil.readAll().trimmed();
        data.replace('\0', "");
        const QString model = QString::fromUtf8(data).trimmed();
        if (!model.isEmpty())
            return model;
    }
    return QString();
}

static QString laesOsId()
{
    QFile fil("/etc/os-release");
    if (!fil.open(QIODevice::ReadOnly))
        return QString();
    const QList<QByteArray> linjer = fil.readAll().split('\n');
    for (int i = 0; i < linjer.size(); ++i) {
        const QByteArray linje = linjer.at(i).trimmed();
        if (!linje.startsWith("ID="))
            continue;
        QByteArray id = linje.mid(3).trimmed();
        if (id.size() >= 2 && ((id.startsWith('"') && id.endsWith('"'))
                              || (id.startsWith('\'') && id.endsWith('\''))))
            id = id.mid(1, id.size() - 2);
        return QString::fromLatin1(id).trimmed();
    }
    return QString();
}

Konfiguration* Konfiguration::s_instance = 0;

Konfiguration* Konfiguration::instance()
{
    if (!s_instance)
        s_instance = new Konfiguration;
    return s_instance;
}

Konfiguration::Konfiguration(QObject* parent)
    : QObject(parent)
{
}

QString Konfiguration::agentPath() const
{
    QSettings settings;
    return settings.value("agent/sti", "/home/defaultuser/.local/bin/vibe-acp").toString();
}

void Konfiguration::setAgentPath(const QString& path)
{
    if (agentPath() == path)
        return;
    QSettings settings;
    settings.setValue("agent/sti", path);
    settings.sync();
    emit agentPathChanged();
}

QString Konfiguration::sessionId() const
{
    QSettings settings;
    return settings.value("session/id").toString();
}

void Konfiguration::clearSessionId()
{
    setSessionId(QString());
}

void Konfiguration::setSessionId(const QString& id)
{
    if (sessionId() == id)
        return;
    QSettings settings;
    settings.setValue("session/id", id);
    settings.sync();
    emit sessionIdChanged();
}

bool Konfiguration::hasSessionId() const
{
    QSettings settings;
    return settings.contains("session/id");
}

QString Konfiguration::maskinelModel() const
{
    return laesMaskinelModel();
}

QString Konfiguration::osId() const
{
    return laesOsId();
}

QString Konfiguration::byggeAbi() const
{
    return QSysInfo::buildAbi();
}

bool Konfiguration::exactDevicePresent() const
{
    return TerminalPolicy::exactDevice(maskinelModel(), osId(), byggeAbi());
}

bool Konfiguration::terminalAnmodet() const
{
    QSettings settings;
    return settings.value("terminal/aktiv", false).toBool();
}

bool Konfiguration::terminalAktivPaaEnhed() const
{
    return terminalAnmodet() && exactDevicePresent();
}
