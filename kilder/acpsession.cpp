#include "acpsession.h"

#include <QDir>
#include <QJsonArray>
#include <QJsonObject>

#include "acpprotokol.h"
#include "konfiguration.h"
#include "sessionstore.h"

AcpSession::AcpSession(AcpProtokol* protokol, QObject* parent)
    : QObject(parent)
    , m_protokol(protokol)
    , m_store(new SessionStore)
    , m_hadRestoredHistory(false)
    , m_klientFiladgangAktiveret(false)
{
    connect(m_protokol, SIGNAL(sessionLoadFailed()), this, SLOT(onSessionLoadFailed()));
    connect(m_protokol, SIGNAL(sessionEstablished(QString,bool)), this, SLOT(onSessionEstablished(QString,bool)));
    connect(m_protokol, SIGNAL(promptResponded(QString)), this, SLOT(onPromptResponded(QString)));
}

QString AcpSession::sessionId() const
{
    return m_sessionId;
}

bool AcpSession::hadRestoredHistory() const
{
    return m_hadRestoredHistory;
}

QString AcpSession::stopReason() const
{
    return m_stopReason;
}

void AcpSession::initialize()
{
    QJsonObject params;
    params.insert("protocolVersion", 1);
    QJsonObject capabilities;
    QJsonObject fs;
    fs.insert("available", true);
    if (m_klientFiladgangAktiveret) {
        fs.insert("readTextFile", true);
        fs.insert("writeTextFile", true);
    }
    capabilities.insert("fs", fs);
    if (Konfiguration::instance()->terminalAktivPaaEnhed()) {
        capabilities.insert("terminal", true);
    }
    params.insert("clientCapabilities", capabilities);
    QJsonObject clientInfo;
    clientInfo.insert("name", "harbour-skrynja-2");
    clientInfo.insert("version", "1.0.0");
    params.insert("clientInfo", clientInfo);
    sendRequest(AcpProtokol::kInitialize, params);
}

void AcpSession::clearStoredSession()
{
    m_store->clear();
}

void AcpSession::startSession()
{
    if (m_store->hasSessionId())
        sendSessionLoad(m_store->sessionId());
    else
        sendSessionNew(QDir::homePath());
}

void AcpSession::sendSessionNew(const QString& cwd)
{
    m_cwd = cwd;
    QJsonObject params;
    params.insert("cwd", cwd);
    params.insert("mcpServers", QJsonArray());
    sendRequest(AcpProtokol::kSessionNew, params);
}

void AcpSession::sendSessionLoad(const QString& sessionId)
{
    QJsonObject params;
    params.insert("sessionId", sessionId);
    params.insert("cwd", m_cwd.isEmpty() ? QDir::homePath() : m_cwd);
    params.insert("mcpServers", QJsonArray());
    sendRequest(AcpProtokol::kSessionLoad, params);
}

void AcpSession::sendSessionPrompt(const QString& prompt)
{
    sendSessionPrompt(prompt, QByteArray());
}

void AcpSession::sendSessionPrompt(const QString& prompt, const QByteArray& billedePng)
{
    emit promptStarted();
    QJsonArray blokke;
    QJsonObject tekstBlok;
    tekstBlok.insert("type", "text");
    tekstBlok.insert("text", prompt);
    blokke.append(tekstBlok);
    if (!billedePng.isEmpty()) {
        QJsonObject billedeBlok;
        billedeBlok.insert("type", "image");
        billedeBlok.insert("mimeType", "image/png");
        billedeBlok.insert("data", QString::fromLatin1(billedePng.toBase64()));
        blokke.append(billedeBlok);
    }
    QJsonObject params;
    params.insert("sessionId", m_sessionId);
    params.insert("prompt", blokke);
    sendRequest(AcpProtokol::kSessionPrompt, params);
}

void AcpSession::setKlientFiladgangAktiveret(bool aktiv)
{
    m_klientFiladgangAktiveret = aktiv;
}

void AcpSession::sessionCancel()
{
    QJsonObject params;
    params.insert("sessionId", m_sessionId);
    sendNotification(AcpProtokol::kSessionCancel, params);
}

qint64 AcpSession::sendRequest(const QString& method, const QJsonObject& params)
{
    qint64 id = m_protokol->registerRequest(method);
    emit messageOut(AcpMessage::request(id, method, params));
    return id;
}

void AcpSession::sendNotification(const QString& method, const QJsonObject& params)
{
    emit messageOut(AcpMessage::notification(method, params));
}

void AcpSession::onSessionLoadFailed()
{
    m_hadRestoredHistory = false;
    emit historyChanged();
    sendSessionNew(QDir::homePath());
}

void AcpSession::onSessionEstablished(const QString& sessionId, bool restored)
{
    m_sessionId = sessionId;
    m_hadRestoredHistory = restored;
    m_store->saveSessionId(m_sessionId);
    emit sessionCreated(m_sessionId);
    emit historyChanged();
}

void AcpSession::onPromptResponded(const QString& stopReason)
{
    m_stopReason = stopReason;
}
