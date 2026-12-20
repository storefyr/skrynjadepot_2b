#ifndef ACPOPTAGELSE_H
#define ACPOPTAGELSE_H

#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QString>

class AcpMessage;

class AcpOptagelse : public QObject
{
    Q_OBJECT
public:
    explicit AcpOptagelse(const QString& udfil, QObject* parent = 0);
    AcpOptagelse(const QString& udfil, const QString& oprindelse,
                 const QString& maskinel, QObject* parent = 0);

    static bool erAarch64Arkitektur(const QString& arkitektur);

    void optagUdsendt(const AcpMessage& message);
    void optagModtaget(const AcpMessage& message);
    bool skriv();

private:
    qint64 agentId(qint64 originalId);
    QString klientMetode(qint64 id) const;
    QJsonValue sanerValue(const QJsonValue& value, const QString& key) const;
    QString sanerId(const QString& key, const QString& value) const;
    QJsonObject sanerBesked(const QJsonObject& message) const;
    QJsonObject forventedeSignaler() const;
    void tilfoejBesked(const QJsonObject& message);

    QString m_udfil;
    QString m_oprindelse;
    QString m_maskinel;
    QString m_agentVersion;
    QJsonArray m_chunks;
    QJsonArray m_klientforespoergsler;
    QHash<qint64, QString> m_klientMetoder;
    QHash<qint64, qint64> m_agentIder;
    qint64 m_naesteAgentId;
    mutable QHash<QString, QString> m_saneredeIder;
    mutable qint64 m_naesteBeskedId;
    mutable qint64 m_naesteToolkaldId;
    bool m_skrevet;
    bool m_skrivresultat;
};

#endif
