#include "acpoptagelse.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QRegExp>
#include <QSaveFile>
#include <QSet>
#include <QSysInfo>
#include <QVariant>

#include "acpmessage.h"
#include "acpprotokol.h"

namespace {

QString normaliserTekstNoegle(const QString& key)
{
    QString normaliseret = key.toLower();
    normaliseret.remove('_');
    normaliseret.remove('-');
    return normaliseret;
}

QSet<QString> tekstNoegler()
{
    QSet<QString> keys;
    keys << "text" << "title" << "description" << "cwd" << "uri" << "url"
           << "data" << "diff" << "output" << "command" << "args" << "prompt"
           << "sessionid" << "name" << "path" << "file" << "filename"
           << "filepath" << "source" << "message" << "reason" << "hint"
           << "details" << "stdout" << "stderr" << "updatedat" << "content"
           << "previouscontent" << "newtext" << "oldtext" << "filetext"
           << "newstring" << "oldstring" << "rawinput" << "rawoutput";
    return keys;
}

QString sanerString(QString value)
{
    value.replace(QRegExp("ghp_[A-Za-z0-9]{20,}"), "[FILTRERET]");
    value.replace(QRegExp("gho_[A-Za-z0-9]{20,}"), "[FILTRERET]");
    value.replace(QRegExp("sk-[A-Za-z0-9]{20,}"), "[FILTRERET]");
    value.replace(QRegExp("Bearer\\s+[A-Za-z0-9._-]+", Qt::CaseInsensitive), "Bearer [FILTRERET]");
    value.replace(QRegExp("eyJ[A-Za-z0-9_-]{8,}\\.[A-Za-z0-9_-]{8,}\\.[A-Za-z0-9_-]{8,}"), "[FILTRERET]");
    return value;
}

}

bool AcpOptagelse::erAarch64Arkitektur(const QString& arkitektur)
{
    return arkitektur == "aarch64" || arkitektur == "arm64";
}

AcpOptagelse::AcpOptagelse(const QString& udfil, QObject* parent)
    : AcpOptagelse(udfil,
                   erAarch64Arkitektur(QSysInfo::currentCpuArchitecture()) ? "enhed" : "sandkasse",
                   erAarch64Arkitektur(QSysInfo::currentCpuArchitecture()) ? "Jolla Phone 2026" : "ikke en enhedsoptagelse",
                   parent)
{
}

AcpOptagelse::AcpOptagelse(const QString& udfil, const QString& oprindelse,
                           const QString& maskinel, QObject* parent)
    : QObject(parent)
    , m_udfil(udfil)
    , m_oprindelse(oprindelse)
    , m_maskinel(maskinel)
    , m_agentVersion("ukendt")
    , m_naesteAgentId(10001)
    , m_naesteBeskedId(1)
    , m_naesteToolkaldId(1)
    , m_skrevet(false)
    , m_skrivresultat(false)
{
}

qint64 AcpOptagelse::agentId(qint64 originalId)
{
    if (!m_agentIder.contains(originalId))
        m_agentIder.insert(originalId, m_naesteAgentId++);
    return m_agentIder.value(originalId);
}

QString AcpOptagelse::klientMetode(qint64 id) const
{
    return m_klientMetoder.value(id);
}

QString AcpOptagelse::sanerId(const QString& key, const QString& value) const
{
    QString idKey = key + ":" + value;
    if (!m_saneredeIder.contains(idKey)) {
        QString prefix = key == "messageId" ? "saneret-besked-" : "saneret-toolskald-";
        qint64& nextId = key == "messageId" ? m_naesteBeskedId : m_naesteToolkaldId;
        m_saneredeIder.insert(idKey, prefix + QString::number(nextId));
        ++nextId;
    }
    return m_saneredeIder.value(idKey);
}

QJsonValue AcpOptagelse::sanerValue(const QJsonValue& value, const QString& key) const
{
    static const QSet<QString> tekst = tekstNoegler();
    static const QRegExp secretKey("api[_-]?key|token|authorization|cookie|secret|password|passwd|credential",
                                      Qt::CaseInsensitive);
    if (value.isObject()) {
        QJsonObject resultat;
        QJsonObject object = value.toObject();
        for (QJsonObject::const_iterator it = object.constBegin(); it != object.constEnd(); ++it) {
            if (it.key() == "_meta")
                continue;
            if (secretKey.indexIn(it.key()) >= 0)
                resultat.insert(it.key(), "[FILTRERET]");
            else
                resultat.insert(it.key(), sanerValue(it.value(), it.key()));
        }
        return resultat;
    }
    if (value.isArray()) {
        QJsonArray resultat;
        QJsonArray array = value.toArray();
        for (int i = 0; i < array.size(); ++i)
            resultat.append(sanerValue(array.at(i), key));
        return resultat;
    }
    if (value.isString()) {
        QString textValue = value.toString();
        if (key == "sessionId")
            return "saneret-session";
        if (key == "messageId" || key == "toolCallId")
            return sanerId(key, textValue);
        if (tekst.contains(normaliserTekstNoegle(key)))
            return "[SANERET]";
        return sanerString(textValue);
    }
    return value;
}

QJsonObject AcpOptagelse::sanerBesked(const QJsonObject& message) const
{
    QJsonObject sanitized = sanerValue(message, QString()).toObject();
    QJsonObject resultat;
    const char* keys[] = {"jsonrpc", "id", "method", "params", "result", "error"};
    for (int i = 0; i < 6; ++i) {
        QString key = QString::fromLatin1(keys[i]);
        if (sanitized.contains(key))
            resultat.insert(key, sanitized.value(key));
    }
    return resultat;
}

void AcpOptagelse::tilfoejBesked(const QJsonObject& message)
{
    QJsonArray chunk;
    chunk.append(message);
    m_chunks.append(chunk);
}

void AcpOptagelse::optagUdsendt(const AcpMessage& message)
{
    QJsonObject object = QJsonDocument::fromJson(message.tilJson()).object();
    if (message.type() == AcpMessage::Request && message.hasId()) {
        m_klientMetoder.insert(message.id(), message.method());
        QJsonObject request;
        request.insert("id", QJsonValue(message.id()));
        request.insert("metode", message.method());
        m_klientforespoergsler.append(request);
    } else if (message.type() == AcpMessage::Response && message.hasId()) {
        object.insert("id", QJsonValue(agentId(message.id())));
    }
    tilfoejBesked(sanerBesked(object));
}

void AcpOptagelse::optagModtaget(const AcpMessage& message)
{
    QJsonObject object = QJsonDocument::fromJson(message.tilJson()).object();
    if (message.type() == AcpMessage::Request && message.hasId()) {
        object.insert("id", QJsonValue(agentId(message.id())));
    } else if (message.type() == AcpMessage::Response && message.hasId()
               && klientMetode(message.id()) == AcpProtokol::kInitialize) {
        QJsonObject result = object.value("result").toObject();
        m_agentVersion = result.value("agentInfo").toObject().value("version").toString();
    }
    tilfoejBesked(sanerBesked(object));
}

QJsonObject AcpOptagelse::forventedeSignaler() const
{
    QJsonObject counts;
    const char* signaler[] = {"initializeResponded", "sessionEstablished", "configOptionResponded",
                              "permissionRequestReceived", "agentMessageChunk", "promptResponded", "roundEnded"};
    for (int i = 0; i < 7; ++i)
        counts.insert(QString::fromLatin1(signaler[i]), 0);
    for (int c = 0; c < m_chunks.size(); ++c) {
        QJsonArray chunk = m_chunks.at(c).toArray();
        for (int m = 0; m < chunk.size(); ++m) {
            QJsonObject object = chunk.at(m).toObject();
            QString method = object.value("method").toString();
            if (method.isEmpty() && object.contains("id"))
                method = klientMetode(object.value("id").toVariant().toLongLong());
            if (object.contains("error"))
                continue;
            if (method == AcpProtokol::kInitialize && object.contains("result"))
                counts.insert("initializeResponded", counts.value("initializeResponded").toInt() + 1);
            else if ((method == AcpProtokol::kSessionNew || method == AcpProtokol::kSessionLoad)
                     && object.contains("result"))
                counts.insert("sessionEstablished", counts.value("sessionEstablished").toInt() + 1);
            else if (method == AcpProtokol::kSetConfigOption && object.contains("result"))
                counts.insert("configOptionResponded", counts.value("configOptionResponded").toInt() + 1);
            else if (method == AcpProtokol::kSessionPrompt && object.contains("result")) {
                counts.insert("promptResponded", counts.value("promptResponded").toInt() + 1);
                if (object.value("result").toObject().value("stopReason").toString() == AcpProtokol::kEndTurn)
                    counts.insert("roundEnded", counts.value("roundEnded").toInt() + 1);
            } else if (method == AcpProtokol::kRequestPermission)
                counts.insert("permissionRequestReceived", counts.value("permissionRequestReceived").toInt() + 1);
            else if (method == AcpProtokol::kEndTurn)
                counts.insert("roundEnded", counts.value("roundEnded").toInt() + 1);
            else if (method == AcpProtokol::kSessionUpdate) {
                QString art = object.value("params").toObject().value("update").toObject().value("sessionUpdate").toString();
                if (art == "agent_message_chunk")
                    counts.insert("agentMessageChunk", counts.value("agentMessageChunk").toInt() + 1);
                else if (art == "turn_end")
                    counts.insert("roundEnded", counts.value("roundEnded").toInt() + 1);
            }
        }
    }
    return counts;
}

bool AcpOptagelse::skriv()
{
    if (m_skrevet)
        return m_skrivresultat;
    QJsonObject root;
    root.insert("oprindelse", m_oprindelse);
    root.insert("maskinel", m_maskinel);
    root.insert("cpu_arkitektur", QSysInfo::currentCpuArchitecture());
    root.insert("agent_version", m_agentVersion);
    root.insert("beskrivelse", "Optaget direkte fra appens ACP-trafik; én besked pr. chunk. Saneret før skrivning.");
    root.insert("sanering", QJsonArray() << "samtaletekster" << "stier" << "sessionsidentifikatorer"
                                        << "hemmelighedslignende værdier" << "_meta");
    root.insert("klientforespørgsler", m_klientforespoergsler);
    root.insert("forventede_signaler", forventedeSignaler());
    root.insert("chunks", m_chunks);
    QByteArray data = QJsonDocument(root).toJson(QJsonDocument::Indented);
    bool ok = false;
    if (QDir().mkpath(QFileInfo(m_udfil).absolutePath())) {
        QSaveFile fil(m_udfil);
        if (fil.open(QIODevice::WriteOnly | QIODevice::Text)) {
            fil.write(data);
            ok = fil.commit();
        }
    }
    m_skrevet = true;
    m_skrivresultat = ok;
    return ok;
}
