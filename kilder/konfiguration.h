#ifndef KONFIGURATION_H
#define KONFIGURATION_H

#include <QJsonObject>
#include <QObject>
#include <QString>

class Konfiguration : public QObject
{
    Q_OBJECT
public:
    static Konfiguration* instance();

    QString agentPath() const;
    void setAgentPath(const QString& path);

    QString sessionId() const;
    void setSessionId(const QString& id);
    void clearSessionId();
    bool hasSessionId() const;

    bool terminalAktivPaaEnhed() const;
    bool terminalAnmodet() const;
    bool exactDevicePresent() const;
    QJsonObject maskinelIdentitet() const;
    QString maskinelModel() const;
    QString osId() const;
    QString byggeAbi() const;

signals:
    void agentPathChanged();
    void sessionIdChanged();

private:
    explicit Konfiguration(QObject* parent = 0);

    static Konfiguration* s_instance;
};

#endif
