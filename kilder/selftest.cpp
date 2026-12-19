#include "selftest.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

#include "acpclient.h"
#include "logfile.h"
#include "diffmodel.h"

SelfTest::SelfTest(AcpClient* client, QObject* parent)
    : QObject(parent)
    , m_client(client)
    , m_optagAcpStartet(false)
    , m_optagAcpSkrevet(false)
    , m_verdictWritten(false)
    , m_promptSent(false)
    , m_permissionAnswered(false)
    , m_fileWritten(false)
    , m_watchdog(new QTimer(this))
    , m_watchdogMs(110000)
{
    m_watchdog->setSingleShot(true);
    connect(m_watchdog, SIGNAL(timeout()), this, SLOT(onWatchdogTimeout()));
}

void SelfTest::setOptagAcp(const QString& udfil)
{
    m_optagAcpUdfil = udfil;
}

void SelfTest::start(const QString& prompt, const QString& verdictPath)
{
    m_prompt = prompt;
    m_verdictPath = verdictPath;
    connect(m_client, SIGNAL(agentReady()), this, SLOT(onAgentReady()));
    connect(m_client, SIGNAL(sessionCreated(QString)), this, SLOT(onSessionCreated(QString)));
    connect(m_client, SIGNAL(configOptionResponded(QJsonObject)), this, SLOT(onConfigOptionResponded(QJsonObject)));
    connect(m_client, SIGNAL(permissionRequested()), this, SLOT(onPermissionRequested()));
    connect(m_client, SIGNAL(roundFinished()), this, SLOT(onRoundFinished()));
    connect(m_client, SIGNAL(agentError(QString)), this, SLOT(onAgentError(QString)));
    connect(m_client, SIGNAL(agentDied(int)), this, SLOT(onAgentDied(int)));
    connect(m_client, SIGNAL(messageSent(QByteArray)), this, SLOT(onMessageSent(QByteArray)));
    connect(m_client, SIGNAL(diffsChanged()), this, SLOT(onDiffsChanged()));
    m_watchdog->start(m_watchdogMs);
    if (!m_optagAcpUdfil.isEmpty()) {
        m_optagAcpStartet = m_client->startAcpOptagelse(m_optagAcpUdfil);
        if (!m_optagAcpStartet) {
            finish(false, "ACP-optagelse kunne ikke startes");
            return;
        }
    }
    m_client->clearStoredSessionForSelvtest();
    m_client->startAgent();
}

void SelfTest::onWatchdogTimeout()
{
    finish(false, "watchdog: selvtest hængte (timeout udløst)");
}

bool SelfTest::verdictWritten() const
{
    return m_verdictWritten;
}

QJsonObject SelfTest::verdict() const
{
    QFile f(m_verdictPath);
    if (!f.open(QIODevice::ReadOnly))
        return QJsonObject();
    return QJsonDocument::fromJson(f.readAll()).object();
}

QString SelfTest::verdictPath() const
{
    return m_verdictPath;
}

void SelfTest::onAgentReady()
{
    LogFile::instance()->writeLine("selvtest: agent klar");
    m_client->startSession();
}

void SelfTest::onSessionCreated(const QString& sessionId)
{
    Q_UNUSED(sessionId);
    LogFile::instance()->writeLine("selvtest: session oprettet");
    m_client->setConfigOption("mode", QString("ask"));
}

void SelfTest::onConfigOptionResponded(QJsonObject)
{
    if (m_promptSent)
        return;
    m_client->setConfigOption("model", QString("mistral-large-4-0-3"));
    m_client->sendSessionPrompt(m_prompt);
}

void SelfTest::onMessageSent(const QByteArray& line)
{
    LogFile::instance()->writeLine("selvtest: sendt: " + QString::fromUtf8(line.left(140)));
    if (line.contains("\"session/prompt\""))
        m_promptSent = true;
}

void SelfTest::onPermissionRequested()
{
    LogFile::instance()->writeLine("selvtest: tilladelse anmodet");
    QVariantMap pending = m_client->pendingPermission();
    QVariantList options = pending.value("options").toList();
    QString optionId;
    for (int i = 0; i < options.size(); ++i) {
        QString id = options.at(i).toMap().value("optionId").toString();
        if (id.contains("allow")) {
            optionId = id;
            break;
        }
    }
    if (optionId.isEmpty() && !options.isEmpty())
        optionId = options.at(0).toMap().value("optionId").toString();
    if (!optionId.isEmpty()
        && (m_client->answerPermission(optionId)
            || m_client->answerPermissionSelvtest(optionId)))
        m_permissionAnswered = true;
}

void SelfTest::onDiffsChanged()
{
    if (m_client->diffModel()->diffCount() > 0)
        m_fileWritten = true;
}

void SelfTest::onRoundFinished()
{
    LogFile::instance()->writeLine("selvtest: runde færdig");
    if (!m_optagAcpUdfil.isEmpty() && m_client->stopReason().isEmpty())
        return;
    if (QFileInfo::exists(QDir::homePath() + "/selvtest.txt"))
        m_fileWritten = true;
    if (m_promptSent && m_permissionAnswered && m_fileWritten)
        finish(true, "prompt sendt, tilladelse besvaret, fil skrevet, end_turn modtaget");
    else
        finish(false, QString("kæde ufuldstændig: prompt=%1 tilladelse=%2 fil=%3")
               .arg(m_promptSent).arg(m_permissionAnswered).arg(m_fileWritten));
}

void SelfTest::onAgentError(const QString& error)
{
    if (m_verdictWritten)
        return;
    LogFile::instance()->writeLine("selvtest: agentfejl: " + error);
    finish(false, "startfejl/agentfejl: " + error);
}

void SelfTest::onAgentDied(int kode)
{
    if (m_verdictWritten)
        return;
    finish(false, QString("agentdød (exit %1)").arg(kode));
}

void SelfTest::finish(bool pass, const QString& reason)
{
    if (m_verdictWritten)
        return;
    bool resultat = pass;
    QString aarsag = reason;
    if (!m_optagAcpUdfil.isEmpty()) {
        if (m_optagAcpStartet)
            m_optagAcpSkrevet = m_client->stopAcpOptagelse();
        if (!m_optagAcpSkrevet) {
            resultat = false;
            aarsag += "; ACP-optagelse kunne ikke skrives";
        }
        LogFile::instance()->writeLine("ACP-optagelse: " + m_optagAcpUdfil);
    }
    m_watchdog->stop();
    writeVerdict(resultat, aarsag);
    m_client->stopAgent();
    emit finished(resultat ? 0 : 1);
}

void SelfTest::writeVerdict(bool pass, const QString& reason)
{
    if (m_verdictWritten)
        return;
    m_verdictWritten = true;
    QJsonObject o;
    o.insert("resultat", pass ? QString("pass") : QString("fail"));
    o.insert("årsag", reason);
    o.insert("tidsstempel", QDateTime::currentDateTime().toString(Qt::ISODate));
    if (!m_optagAcpUdfil.isEmpty()) {
        o.insert("acp_optagelse", m_optagAcpUdfil);
        o.insert("acp_optagelse_skrevet", m_optagAcpSkrevet);
    }
    QDir().mkpath(QFileInfo(m_verdictPath).absolutePath());
    QFile f(m_verdictPath);
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        f.write(QJsonDocument(o).toJson(QJsonDocument::Compact));
        f.close();
    }
}
