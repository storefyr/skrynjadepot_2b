#include "konfiguration.h"

#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QSettings>
#include <QStandardPaths>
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

static QString laesCompatible()
{
    const QStringList stier = QStringList()
        << "/proc/device-tree/compatible"
        << "/sys/firmware/devicetree/base/compatible";
    for (int i = 0; i < stier.size(); ++i) {
        QFile fil(stier.at(i));
        if (!fil.open(QIODevice::ReadOnly))
            continue;
        QByteArray data = fil.readAll().trimmed();
        data.replace('\0', "\n");
        const QString compatible = QString::fromUtf8(data).trimmed();
        if (!compatible.isEmpty())
            return compatible;
    }
    return QString();
}

static QString getpropProgram()
{
    const QString fundet = QStandardPaths::findExecutable(QString::fromLatin1("getprop"));
    if (!fundet.isEmpty())
        return fundet;
    const QStringList kandidater = QStringList()
        << "/system/bin/getprop"
        << "/vendor/bin/getprop"
        << "/usr/bin/getprop"
        << "/bin/getprop";
    for (int i = 0; i < kandidater.size(); ++i) {
        const QFileInfo fil(kandidater.at(i));
        if (fil.exists() && fil.isExecutable())
            return fil.absoluteFilePath();
    }
    return QString();
}

static QString laesGetprop(const QString& noegle)
{
    const QString program = getpropProgram();
    if (program.isEmpty())
        return QString();
    QProcess process;
    process.start(program, QStringList() << noegle);
    if (!process.waitForFinished(1000)) {
        process.kill();
        process.waitForFinished(100);
        return QString();
    }
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0)
        return QString();
    const QString vaerdi = QString::fromUtf8(process.readAllStandardOutput()).trimmed();
    return vaerdi.section('\n', 0, 0).trimmed();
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

QJsonObject Konfiguration::maskinelIdentitet() const
{
    QJsonObject identitet;
    identitet.insert("model", maskinelModel());
    identitet.insert("os_id", osId());
    identitet.insert("abi", byggeAbi());
    identitet.insert("brand", laesGetprop("ro.product.brand"));
    identitet.insert("device", laesGetprop("ro.product.device"));
    identitet.insert("manufacturer", laesGetprop("ro.product.manufacturer"));
    identitet.insert("product_model", laesGetprop("ro.product.model"));
    identitet.insert("hardware", laesGetprop("ro.hardware"));
    identitet.insert("compatible", laesCompatible());
    return identitet;
}

bool Konfiguration::exactDevicePresent() const
{
    return TerminalPolicy::exactDevice(maskinelIdentitet());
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
