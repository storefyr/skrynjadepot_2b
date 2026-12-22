#include "selftest.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

#include "acpclient.h"
#include "logfile.h"
#include "diffmodel.h"

static QJsonObject fletToolCall(QJsonObject basis, const QJsonObject& overlay)
{
    for (QJsonObject::const_iterator it = overlay.constBegin(); it != overlay.constEnd(); ++it)
        basis.insert(it.key(), it.value());
    return basis;
}

static QString toolNavn(const QJsonObject& toolCall)
{
    QString navn = toolCall.value("_meta").toObject().value("tool_name").toString();
    if (navn.isEmpty())
        navn = toolCall.value("name").toString();
    return navn;
}

static void findFilVaerdier(const QJsonValue& value, const QString& forventetSti,
                            bool& stiFundet, bool& indholdFundet)
{
    if (value.isObject()) {
        QJsonObject objekt = value.toObject();
        for (QJsonObject::const_iterator it = objekt.constBegin(); it != objekt.constEnd(); ++it) {
            QString key = it.key().toLower();
            if (it.value().isString()) {
                QString tekst = it.value().toString();
                if ((key.contains("path") || key.contains("file")) && tekst == forventetSti)
                    stiFundet = true;
                if ((key.contains("content") || key.contains("text") || key.contains("string"))
                    && tekst.trimmed() == "funktion 24 OK")
                    indholdFundet = true;
            }
            findFilVaerdier(it.value(), forventetSti, stiFundet, indholdFundet);
        }
    } else if (value.isArray()) {
        QJsonArray array = value.toArray();
        for (int i = 0; i < array.size(); ++i)
            findFilVaerdier(array.at(i), forventetSti, stiFundet, indholdFundet);
    }
}

SelfTest::SelfTest(AcpClient* client, QObject* parent)
    : QObject(parent)
    , m_watchdogMs(110000)
    , m_client(client)
    , m_optagAcpStartet(false)
    , m_optagAcpSkrevet(false)
    , m_verdictWritten(false)
    , m_promptSent(false)
    , m_permissionAnswered(false)
    , m_fileWritten(false)
    , m_skaermbilledeModus(false)
    , m_billedeSendt(false)
    , m_agentResponsModtaget(false)
    , m_roundEnded(false)
    , m_configOptionSvar(0)
    , m_fsSkriveKald(0)
    , m_fsLeseKald(0)
    , m_watchdog(new QTimer(this))
{
    m_watchdog->setSingleShot(true);
    connect(m_watchdog, SIGNAL(timeout()), this, SLOT(onWatchdogTimeout()));
}

void SelfTest::setOptagAcp(const QString& udfil)
{
    m_optagAcpUdfil = udfil;
}

void SelfTest::setSkaermbilledeModus(bool aktiv)
{
    m_skaermbilledeModus = aktiv;
}

void SelfTest::setBilledeSti(const QString& sti)
{
    m_billedeSti = sti;
}

void SelfTest::setFilSti(const QString& sti)
{
    m_filSti = sti;
}

void SelfTest::setSkaermbillede(const QByteArray& png)
{
    m_billedePng = png;
}

QString SelfTest::funktion24Prompt(const QString& filSti)
{
    return QString("Funktion 24: Beskriv kort vedlagte syntetiske skærmbillede. Første værktøjskald skal være filesystem/write med kind edit til at skrive præcis 'funktion 24 OK' i '%1'. Udfør kaldet uden at nøjes med en beskrivelse og uden forudgående planlægningskald. Klienten besvarer tilladelsen med allow_once. Efter tilladelsessvaret skal klientens fs/write_text_file anvendes med samme session, sti og indhold. Brug ingen andre værktøjer, herunder vibe.todo, todo, planlægningsværktøjer, indbyggede filværktøjer og terminal. Verificér højst én gang med filesystem/read og fs/read_text_file. Afslut først efter filrespons og agentsvar med end_turn.").arg(filSti);
}

void SelfTest::start(const QString& prompt, const QString& verdictPath)
{
    m_prompt = prompt;
    m_verdictPath = verdictPath;
    m_promptSent = false;
    m_permissionAnswered = false;
    m_fileWritten = false;
    m_billedeSendt = false;
    m_agentResponsModtaget = false;
    m_roundEnded = false;
    m_configOptionSvar = 0;
    m_fsSkriveKald = 0;
    m_fsLeseKald = 0;
    m_tilladelse.clear();
    m_configHistorik.clear();
    m_billedePng.clear();
    m_toolCallOpdateringer.clear();
    connect(m_client, SIGNAL(agentReady()), this, SLOT(onAgentReady()));
    connect(m_client, SIGNAL(sessionCreated(QString)), this, SLOT(onSessionCreated(QString)));
    connect(m_client, SIGNAL(configOptionResponded(QJsonObject)), this, SLOT(onConfigOptionResponded(QJsonObject)));
    connect(m_client, SIGNAL(permissionRequested()), this, SLOT(onPermissionRequested()));
    connect(m_client, SIGNAL(roundFinished()), this, SLOT(onRoundFinished()));
    connect(m_client, SIGNAL(agentError(QString)), this, SLOT(onAgentError(QString)));
    connect(m_client, SIGNAL(agentDied(int)), this, SLOT(onAgentDied(int)));
    connect(m_client, SIGNAL(messageSent(QByteArray)), this, SLOT(onMessageSent(QByteArray)));
    connect(m_client, SIGNAL(toolCallObserved(QJsonObject)), this, SLOT(onToolCallObserved(QJsonObject)));
    connect(m_client, SIGNAL(fsReadTextFileRequested(qint64,QJsonObject)), this, SLOT(onFsReadTextFileRequested(qint64,QJsonObject)));
    connect(m_client, SIGNAL(fsWriteTextFileRequested(qint64,QJsonObject)), this, SLOT(onFsWriteTextFileRequested(qint64,QJsonObject)));
    connect(m_client, SIGNAL(unsupportedRequestReceived(qint64,QString)), this, SLOT(onUnsupportedRequestReceived(qint64,QString)));
    connect(m_client, SIGNAL(diffsChanged()), this, SLOT(onDiffsChanged()));
    if (m_skaermbilledeModus) {
        m_client->setAktiveredeAgentVaerktoejer(QStringList() << "filesystem/write" << "filesystem/read");
        if (m_billedeSti.isEmpty())
            m_billedeSti = "/tmp/skrynja-2-skaermbillede.png";
        if (m_filSti.isEmpty())
            m_filSti = QDir::homePath() + "/funktion24.txt";
        QFile::remove(m_billedeSti);
        QFile::remove(m_filSti);
        QFile::remove(m_verdictPath);
    }
    m_watchdog->start(m_watchdogMs);
    if (!m_optagAcpUdfil.isEmpty()) {
        m_optagAcpStartet = m_client->startAcpOptagelse(m_optagAcpUdfil);
        if (!m_optagAcpStartet) {
            finish(false, "ACP-optagelse kunne ikke startes");
            return;
        }
    }
    m_client->clearStoredSessionForSelvtest();
    m_client->setKlientFiladgangAktiveret(m_skaermbilledeModus);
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
    if (m_skaermbilledeModus && sessionId.trimmed().isEmpty()) {
        finish(false, "session-ID mangler før skærmbillede-prompt");
        return;
    }
    LogFile::instance()->writeLine("selvtest: session oprettet");
    m_client->setConfigOption("mode", QString("ask"));
}

void SelfTest::onConfigOptionResponded(QJsonObject result)
{
    if (m_promptSent || m_verdictWritten)
        return;
    if (m_skaermbilledeModus) {
        QJsonArray optioner = result.value("configOptions").toArray();
        for (int i = 0; i < optioner.size(); ++i) {
            QJsonObject option = optioner.at(i).toObject();
            QString id = option.value("id").toString();
            if (id == "mode" || id == "model")
                m_configHistorik.append(id + "=" + option.value("currentValue").toString());
        }
        QString currentMode = result.value("modes").toObject().value("currentModeId").toString();
        if (!currentMode.isEmpty())
            m_configHistorik.append("modes.currentModeId=" + currentMode);
    }
    if (!m_skaermbilledeModus) {
        m_client->setConfigOption("model", QString("mistral-5-0-flash"));
        m_client->sendSessionPrompt(m_prompt);
        return;
    }
    ++m_configOptionSvar;
    if (m_configOptionSvar == 1) {
        m_client->setConfigOption("model", QString("mistral-5-0-flash"));
        return;
    }
    if (m_configOptionSvar < 2)
        return;
    if (m_client->sessionId().trimmed().isEmpty()) {
        finish(false, "session-ID mangler før skærmbillede-prompt");
        return;
    }
    emit skaermbilledeAfterspurgt();
    if (m_billedePng.isEmpty()) {
        finish(false, "skærmbillede kunne ikke optages");
        return;
    }
    if (!m_billedePng.startsWith(QByteArray("\x89PNG\r\n\x1a\n", 8))) {
        finish(false, "skærmbillede er ikke en PNG");
        return;
    }
    m_client->sendSessionPromptMedBillede(m_prompt, m_billedePng);
}

void SelfTest::onMessageSent(const QByteArray& line)
{
    LogFile::instance()->writeLine("selvtest: sendt: " + QString::fromUtf8(line.left(140)));
    if (!line.contains("\"session/prompt\""))
        return;
    if (!m_skaermbilledeModus) {
        m_promptSent = true;
        return;
    }
    QJsonObject besked = QJsonDocument::fromJson(line).object();
    QJsonObject params = besked.value("params").toObject();
    QString sessionsId = params.value("sessionId").toString();
    bool harTekst = false;
    bool harBillede = false;
    QJsonArray blokke = params.value("prompt").toArray();
    for (int i = 0; i < blokke.size(); ++i) {
        QJsonObject blok = blokke.at(i).toObject();
        if (blok.value("type").toString() == "text"
            && !blok.value("text").toString().trimmed().isEmpty())
            harTekst = true;
        if (blok.value("type").toString() == "image"
            && blok.value("mimeType").toString() == "image/png") {
            QByteArray data = QByteArray::fromBase64(blok.value("data").toString().toLatin1());
            harBillede = harBillede || data == m_billedePng;
        }
    }
    m_billedeSendt = harBillede;
    m_promptSent = harTekst && harBillede && !sessionsId.isEmpty()
                   && sessionsId == m_client->sessionId();
}

void SelfTest::onToolCallObserved(const QJsonObject& update)
{
    QString id = update.value("toolCallId").toString();
    if (id.isEmpty())
        return;
    QJsonObject samlet = m_toolCallOpdateringer.value(id);
    samlet = fletToolCall(samlet, update);
    m_toolCallOpdateringer.insert(id, samlet);
    if (!m_skaermbilledeModus || update.value("sessionUpdate").toString() != "tool_call")
        return;
    QString navn = toolNavn(samlet);
    QString kind = samlet.value("kind").toString();
    bool forventetSkrivning = navn == "filesystem/write" && kind == "edit";
    bool forventetLaesning = navn == "filesystem/read" && kind == "read";
    if (!forventetSkrivning && !forventetLaesning) {
        QString reason = QString("uventet tool i funktion 24: %1 (%2)").arg(navn, kind);
        m_tilladelse = "afvist: " + reason;
        finish(false, reason);
    }
}

bool SelfTest::forventetFilTilladelse(QString& optionId, QString& reason) const
{
    QVariantMap pending = m_client->pendingPermission();
    QJsonObject request = QJsonObject::fromVariantMap(pending.value("toolCall").toMap());
    QString id = request.value("toolCallId").toString();
    QJsonObject toolCall = fletToolCall(m_toolCallOpdateringer.value(id), request);
    QString kind = toolCall.value("kind").toString();
    QString toolName = toolNavn(toolCall);
    if (id.isEmpty() || kind != "edit" || toolName != "filesystem/write") {
        reason = "tilladelse mangler entydige filesystem/write-detaljer";
        return false;
    }
    bool stiFundet = false;
    bool indholdFundet = false;
    findFilVaerdier(toolCall.value("rawInput"), m_filSti, stiFundet, indholdFundet);
    if (!stiFundet || !indholdFundet) {
        reason = "tilladelsen matcher ikke den forventede fil og det forventede indhold";
        return false;
    }
    QVariantList options = pending.value("options").toList();
    for (int i = 0; i < options.size(); ++i) {
        QVariantMap option = options.at(i).toMap();
        if (option.value("optionId").toString() == "allow_once"
            && option.value("kind").toString() == "allow_once") {
            optionId = "allow_once";
            return true;
        }
    }
    reason = "allow_once mangler for den forventede filskrivning";
    return false;
}

void SelfTest::onPermissionRequested()
{
    LogFile::instance()->writeLine("selvtest: tilladelse anmodet");
    QVariantMap pending = m_client->pendingPermission();
    if (m_skaermbilledeModus) {
        if (m_permissionAnswered) {
            m_tilladelse = "afvist: flere tilladelser";
            m_client->declinePermission();
            finish(false, "flere tilladelsesanmodninger i funktion 24");
            return;
        }
        QString optionId;
        QString reason;
        if (!forventetFilTilladelse(optionId, reason)) {
            m_tilladelse = "afvist: " + reason;
            m_client->declinePermission();
            finish(false, reason);
            return;
        }
        if (m_client->answerPermissionSelvtest(optionId) || m_client->answerPermission(optionId)) {
            m_permissionAnswered = true;
            m_tilladelse = optionId;
        } else {
            m_tilladelse = "fejl";
            finish(false, "tilladelse kunne ikke besvares");
        }
        return;
    }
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

void SelfTest::afvisFilrequest(qint64 requestId, const QString& reason)
{
    m_client->svarFilrequest(requestId, QJsonObject(), -32602, reason);
    finish(false, reason);
}

void SelfTest::onFsWriteTextFileRequested(qint64 requestId, const QJsonObject& params)
{
    if (!m_skaermbilledeModus)
        return;
    ++m_fsSkriveKald;
    if (m_fsSkriveKald != 1) {
        afvisFilrequest(requestId, "flere fs/write_text_file-kald i funktion 24");
        return;
    }
    if (params.value("sessionId").toString() != m_client->sessionId()) {
        afvisFilrequest(requestId, "fs/write_text_file har forkert session-ID");
        return;
    }
    if (!m_permissionAnswered || m_tilladelse != "allow_once") {
        afvisFilrequest(requestId, "fs/write_text_file kræver forudgående allow_once");
        return;
    }
    if (params.value("path").toString() != m_filSti) {
        afvisFilrequest(requestId, "fs/write_text_file har uventet sti");
        return;
    }
    QString indhold = params.value("content").toString();
    if (indhold.trimmed() != "funktion 24 OK") {
        afvisFilrequest(requestId, "fs/write_text_file har uventet indhold");
        return;
    }
    QByteArray data = indhold.toUtf8();
    QSaveFile fil(m_filSti);
    bool ok = fil.open(QIODevice::WriteOnly | QIODevice::Text);
    if (ok)
        ok = fil.write(data) == data.size();
    if (ok)
        ok = fil.commit();
    else
        fil.cancelWriting();
    m_fileWritten = ok && laesForventetFil();
    if (!m_fileWritten) {
        m_client->svarFilrequest(requestId, QJsonObject(), -32603,
                                 "filskrivningen kunne ikke verificeres");
        finish(false, "filskrivningen kunne ikke verificeres");
        return;
    }
    m_client->svarFilrequest(requestId, QJsonObject());
}

void SelfTest::onFsReadTextFileRequested(qint64 requestId, const QJsonObject& params)
{
    if (!m_skaermbilledeModus)
        return;
    ++m_fsLeseKald;
    if (m_fsLeseKald != 1) {
        afvisFilrequest(requestId, "flere fs/read_text_file-kald i funktion 24");
        return;
    }
    if (params.value("sessionId").toString() != m_client->sessionId()) {
        afvisFilrequest(requestId, "fs/read_text_file har forkert session-ID");
        return;
    }
    if (!m_fileWritten || m_fsSkriveKald != 1) {
        afvisFilrequest(requestId, "fs/read_text_file kræver verificeret klientfilskrivning");
        return;
    }
    if (params.value("path").toString() != m_filSti) {
        afvisFilrequest(requestId, "fs/read_text_file har uventet sti");
        return;
    }
    QFile fil(m_filSti);
    if (!fil.open(QIODevice::ReadOnly | QIODevice::Text)) {
        m_client->svarFilrequest(requestId, QJsonObject(), -32603,
                                 "filen kunne ikke læses");
        finish(false, "filen kunne ikke læses");
        return;
    }
    QJsonObject result;
    result.insert("content", QString::fromUtf8(fil.readAll()));
    m_client->svarFilrequest(requestId, result);
}

void SelfTest::onUnsupportedRequestReceived(qint64 requestId, const QString& method)
{
    Q_UNUSED(requestId);
    if (!m_skaermbilledeModus)
        return;
    m_tilladelse = "afvist: uventet ACP-metode";
    finish(false, "uventet ACP-metode i funktion 24: " + method);
}

void SelfTest::onDiffsChanged()
{
    if (!m_skaermbilledeModus && m_client->diffModel()->diffCount() > 0)
        m_fileWritten = true;
}

bool SelfTest::laesForventetFil() const
{
    QFile fil(m_filSti);
    if (!fil.open(QIODevice::ReadOnly))
        return false;
    return QString::fromUtf8(fil.readAll()).trimmed() == "funktion 24 OK";
}

void SelfTest::onRoundFinished()
{
    LogFile::instance()->writeLine("selvtest: runde færdig");
    if (!m_optagAcpUdfil.isEmpty() && m_client->stopReason().isEmpty())
        return;
    m_roundEnded = true;
    if (m_skaermbilledeModus) {
        m_agentResponsModtaget = !m_client->conversationText().trimmed().isEmpty();
        m_fileWritten = laesForventetFil();
        bool pass = m_promptSent && m_billedeSendt && m_permissionAnswered
                    && m_tilladelse == "allow_once" && m_fileWritten && m_fsSkriveKald == 1
                    && m_agentResponsModtaget;
        if (pass)
            finish(true, "skærmbillede sendt, agent svaret, allow_once givet, klientfil skrevet og verificeret, end_turn modtaget");
        else
            finish(false, QString("kæde ufuldstændig: prompt=%1 billede=%2 tilladelse=%3 fil=%4 fs=%5 respons=%6")
                   .arg(m_promptSent).arg(m_billedeSendt).arg(m_permissionAnswered)
                   .arg(m_fileWritten).arg(m_fsSkriveKald).arg(m_agentResponsModtaget));
        return;
    }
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
    if (m_skaermbilledeModus) {
        m_agentResponsModtaget = m_agentResponsModtaget
                                 || !m_client->conversationText().trimmed().isEmpty();
        m_fileWritten = laesForventetFil();
    }
    QJsonObject o;
    o.insert("resultat", pass ? QString("pass") : QString("fail"));
    o.insert("årsag", reason);
    o.insert("tidsstempel", QDateTime::currentDateTime().toString(Qt::ISODate));
    if (m_skaermbilledeModus) {
        o.insert("funktion", "skærmbillede_i_session");
        o.insert("skærmbillede_sendt", m_billedeSendt);
        o.insert("skærmbillede_sti", m_billedeSti);
        o.insert("skærmbillede_sha256",
                 QString(QCryptographicHash::hash(m_billedePng, QCryptographicHash::Sha256).toHex()));
        o.insert("agent_respons", m_client->conversationText());
        o.insert("tilladelse", m_tilladelse);
        o.insert("konfiguration", QJsonArray::fromStringList(m_configHistorik));
        o.insert("fil_skrevet", m_fileWritten);
        o.insert("klient_fs_skrivning", m_fileWritten && m_fsSkriveKald == 1);
        o.insert("fs_skrivekald", m_fsSkriveKald);
        o.insert("fs_laesekald", m_fsLeseKald);
        o.insert("fil_sti", m_filSti);
        o.insert("round_ended", m_roundEnded);
        o.insert("selvtest_exitkode", pass ? 0 : 1);
        o.insert("selvtest_resultat", pass ? QString("pass") : QString("fail"));
        o.insert("vurdering", pass ? QString("pass") : QString("fail"));
    }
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
