
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

#include "selftest.h"
#include "acpclient.h"
#include "acpprotokol.h"
#include "logfile.h"
#include "diffmodel.h"
#include "permissionmodel.h"
#include "konfiguration.h"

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
    , m_terminalModus(false)
    , m_editStarted(false)
    , m_editCompleted(false)
    , m_forTidligFilAendring(false)
    , m_billedeSendt(false)
    , m_agentResponsModtaget(false)
    , m_roundEnded(false)
    , m_configOptionSvar(0)
    , m_terminalOutputBeforePermission(false)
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

void SelfTest::setTerminalModus(bool aktiv)
{
    m_terminalModus = aktiv;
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
    return QString("Funktion 24: Beskriv kort vedlagte syntetiske skærmbillede. Første værktøjskald skal være edit med filePath '%1', oldString 'UDGANGSPUNKT', newString 'funktion 24 OK' og replaceAll false. Det skal være det eneste værktøjskald. Udfør kaldet uden at nøjes med en beskrivelse og uden forudgående planlægningskald. Klienten besvarer kun den præcise tilladelse med allow_once. Klienten verificerer filindholdet efter edit; du skal ikke læse filen eller bruge et værktøj til verifikation. Brug ingen andre værktøjer, herunder vibe.todo, todo, søgning, planlægning, andre filværktøjer, klientens fs/read_text_file, fs/write_text_file og terminal. Afslut først efter edit er completed og agentsvaret er sendt med stopReason end_turn.").arg(filSti);
}

QString SelfTest::funktion25Prompt(const QString& filSti)
{
    return QString("Funktion 25 read-only selvtest. Udfør præcis to værktøjskald i samme runde og denne rækkefølge: 1) bash med command pwd. 2) read_file med filePath '%1'. Begge kald er obligatoriske; afslut ikke runden efter pwd. Brug ingen andre værktøjer, ingen skrivning og ingen ændringer. Klienten kræver allow_once for hvert kald. Vent på hvert resultat, og afslut derefter med en kort bekræftelse.").arg(filSti);
}

void SelfTest::start(const QString& prompt, const QString& verdictPath)
{
    m_prompt = prompt;
    m_verdictPath = verdictPath;
    m_promptSent = false;
    m_permissionAnswered = false;
    m_fileWritten = false;
    m_editStarted = false;
    m_editCompleted = false;
    m_forTidligFilAendring = false;
    m_editToolCallId.clear();
    m_udgangsIndhold.clear();
    m_billedeSendt = false;
    m_agentResponsModtaget = false;
    m_roundEnded = false;
    m_configOptionSvar = 0;
    m_tilladelse.clear();
    m_configHistorik.clear();
    m_billedePng.clear();
    m_toolCallOpdateringer.clear();
    m_terminalToolIds.clear();
    m_terminalAllowOnce.clear();
    m_terminalCompleted.clear();
    m_terminalOutputBeforePermission = false;
    connect(m_client, SIGNAL(agentReady()), this, SLOT(onAgentReady()));
    connect(m_client, SIGNAL(sessionCreated(QString)), this, SLOT(onSessionCreated(QString)));
    connect(m_client, SIGNAL(configOptionResponded(QJsonObject)), this, SLOT(onConfigOptionResponded(QJsonObject)));
    connect(m_client, SIGNAL(permissionRequested()), this, SLOT(onPermissionRequested()));
    connect(m_client, SIGNAL(promptResponded(QString)), this, SLOT(onPromptResponded(QString)));
    connect(m_client, SIGNAL(roundFinished()), this, SLOT(onRoundFinished()));
    connect(m_client, SIGNAL(agentError(QString)), this, SLOT(onAgentError(QString)));
    connect(m_client, SIGNAL(terminalPolicyViolation(QString)), this, SLOT(onAgentError(QString)));
    connect(m_client, SIGNAL(agentDied(int)), this, SLOT(onAgentDied(int)));
    connect(m_client, SIGNAL(messageSent(QByteArray)), this, SLOT(onMessageSent(QByteArray)));
    connect(m_client, SIGNAL(toolCallObservedForSession(QJsonObject,QString)), this, SLOT(onToolCallObservedForSession(QJsonObject,QString)));
    connect(m_client, SIGNAL(fsReadTextFileRequested(qint64,QJsonObject)), this, SLOT(onFsReadTextFileRequested(qint64,QJsonObject)));
    connect(m_client, SIGNAL(fsWriteTextFileRequested(qint64,QJsonObject)), this, SLOT(onFsWriteTextFileRequested(qint64,QJsonObject)));
    connect(m_client, SIGNAL(unsupportedRequestReceived(qint64,QString)), this, SLOT(onUnsupportedRequestReceived(qint64,QString)));
    connect(m_client, SIGNAL(diffsChanged()), this, SLOT(onDiffsChanged()));
    if (m_terminalModus && m_skaermbilledeModus) {
        finish(false, "funktion 24 og funktion 25 kan ikke kombineres");
        return;
    }
    if (m_terminalModus) {
        if (m_filSti.isEmpty())
            m_filSti = QDir::homePath() + "/funktion25-readonly.txt";
        m_client->setTerminalPolicyAktiv(true);
        m_client->setTerminalApprovedRoot(QFileInfo(m_filSti).absolutePath());
        m_terminalPolicy.setApprovedRoot(QFileInfo(m_filSti).absolutePath());
        m_client->setAktiveredeAgentVaerktoejer(QStringList() << "bash" << "read_file");
        QFile::remove(m_filSti);
        QFile::remove(m_verdictPath);
        QSaveFile fil(m_filSti);
        bool ok = fil.open(QIODevice::WriteOnly | QIODevice::Text);
        const QByteArray data = QByteArray("funktion 25 OK\n");
        if (ok)
            ok = fil.write(data) == data.size();
        if (ok)
            ok = fil.commit();
        else
            fil.cancelWriting();
        if (!ok) {
            finish(false, "read-only-udgangsfil kunne ikke skrives");
            return;
        }
    }
    if (m_skaermbilledeModus) {
        m_client->setAktiveredeAgentVaerktoejer(QStringList() << "edit" << "file_system.edit");
        if (m_billedeSti.isEmpty())
            m_billedeSti = "/tmp/skrynja-2-skaermbillede.png";
        if (m_filSti.isEmpty())
            m_filSti = QDir::homePath() + "/funktion24.txt";
        QFile::remove(m_billedeSti);
        QFile::remove(m_filSti);
        QFile::remove(m_verdictPath);
        m_udgangsIndhold = "UDGANGSPUNKT";
        QSaveFile basis(m_filSti);
        bool ok = basis.open(QIODevice::WriteOnly | QIODevice::Text);
        QByteArray data = m_udgangsIndhold.toUtf8();
        if (ok)
            ok = basis.write(data) == data.size();
        if (ok)
            ok = basis.commit();
        else
            basis.cancelWriting();
        if (!ok) {
            finish(false, "udgangsfil kunne ikke skrives");
            return;
        }
        QFileSystemWatcher* watcher = new QFileSystemWatcher(this);
        watcher->addPath(m_filSti);
        connect(watcher, &QFileSystemWatcher::fileChanged, this,
                [this](const QString&) { kontrollerFilFoerTilladelse(); });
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
    m_client->setKlientFiladgangAktiveret(false);
    m_client->setTerminalPolicyAktiv(m_terminalModus);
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
    if ((m_skaermbilledeModus || m_terminalModus) && sessionId.trimmed().isEmpty()) {
        finish(false, "session-ID mangler før selvtest-prompt");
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
    if (m_terminalModus) {
        const QJsonArray optioner = result.value("configOptions").toArray();
        for (int i = 0; i < optioner.size(); ++i) {
            const QJsonObject option = optioner.at(i).toObject();
            const QString id = option.value("id").toString();
            if (id == "mode" || id == "model")
                m_configHistorik.append(id + "=" + option.value("currentValue").toString());
        }
        ++m_configOptionSvar;
        if (m_configOptionSvar == 1) {
            m_client->setConfigOption("model", QString("mistral-5-0-flash"));
            return;
        }
        if (m_configOptionSvar < 2)
            return;
        if (!terminalConfigOk()) {
            finish(false, "mode=ask og model=mistral-5-0-flash blev ikke bekræftet");
            return;
        }
        m_client->sendSessionPrompt(m_prompt);
        return;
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
    if (m_terminalModus) {
        const QJsonObject besked = QJsonDocument::fromJson(line).object();
        const QJsonObject params = besked.value("params").toObject();
        m_promptSent = params.value("sessionId").toString() == m_client->sessionId()
                       && !m_client->sessionId().isEmpty();
        return;
    }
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

bool SelfTest::validerEditInput(const QJsonObject& toolCall, QString& reason) const
{
    if (toolCall.value("kind").toString() != "edit" || toolNavn(toolCall) != "edit") {
        reason = QString("uventet tool i funktion 24: %1 (%2)")
                 .arg(toolNavn(toolCall), toolCall.value("kind").toString());
        return false;
    }
    QJsonObject raw = toolCall.value("rawInput").toObject();
    QStringList noegler = raw.keys();
    QStringList forventede = QStringList() << "filePath" << "oldString" << "newString" << "replaceAll";
    if (raw.size() != 4 || noegler.contains("filePath") == false
        || noegler.contains("oldString") == false || noegler.contains("newString") == false
        || noegler.contains("replaceAll") == false || noegler.size() != forventede.size()) {
        reason = "edit skal have præcis filePath, oldString, newString og replaceAll";
        return false;
    }
    if (!raw.value("filePath").isString() || !raw.value("oldString").isString()
        || !raw.value("newString").isString() || !raw.value("replaceAll").isBool()
        || raw.value("filePath").toString() != m_filSti
        || raw.value("oldString").toString() != m_udgangsIndhold
        || raw.value("newString").toString() != "funktion 24 OK"
        || raw.value("replaceAll").toBool()) {
        reason = "edit matcher ikke forventet sti, udgangsindhold, slutindhold eller replaceAll";
        return false;
    }
    return true;
}

void SelfTest::onToolCallObservedForSession(const QJsonObject& update, const QString& sessionId)
{
    if (m_terminalModus) {
        onTerminalToolCall(update, sessionId);
        return;
    }
    if (!m_skaermbilledeModus || m_verdictWritten)
        return;
    if (sessionId != m_client->sessionId() || sessionId.trimmed().isEmpty()) {
        finish(false, "toolkald har forkert session-ID i funktion 24");
        return;
    }
    kontrollerFilFoerTilladelse();
    if (m_verdictWritten)
        return;
    QString id = update.value("toolCallId").toString();
    QString opdatering = update.value("sessionUpdate").toString();
    if (id.isEmpty() || (opdatering != "tool_call" && opdatering != "tool_call_update")) {
        finish(false, "toolkald mangler entydige detaljer i funktion 24");
        return;
    }
    if (!m_editStarted) {
        if (opdatering != "tool_call" || update.value("status").toString() != "in_progress") {
            finish(false, "første edit-kald skal være in_progress");
            return;
        }
        m_editStarted = true;
        m_editToolCallId = id;
    } else if (id != m_editToolCallId || opdatering == "tool_call") {
        finish(false, "flere eller uventede edit-kald i funktion 24");
        return;
    }
    QJsonObject samlet = fletToolCall(m_toolCallOpdateringer.value(id), update);
    m_toolCallOpdateringer.insert(id, samlet);
    QString reason;
    if (!validerEditInput(samlet, reason)) {
        m_tilladelse = "afvist: " + reason;
        finish(false, reason);
        return;
    }
    QString status = samlet.value("status").toString();
    if (status == "completed") {
        if (m_editCompleted) {
            finish(false, "flere completed edit-kald i funktion 24");
            return;
        }
        if (!m_permissionAnswered || m_tilladelse != "allow_once") {
            m_forTidligFilAendring = true;
            finish(false, "edit blev afsluttet før allow_once");
            return;
        }
        if (!laesForventetFil()) {
            finish(false, "edit blev afsluttet uden forventet filindhold");
            return;
        }
        m_editCompleted = true;
        m_fileWritten = true;
    } else if (status != "in_progress") {
        finish(false, "edit har uventet status: " + status);
    }
}

bool SelfTest::terminalToolExpected(const QJsonObject& toolCall, QString& reason) const
{
    int index = m_terminalToolIds.indexOf(toolCall.value("toolCallId").toString());
    if (index < 0)
        index = m_terminalToolIds.size();
    const QJsonObject raw = toolCall.value("rawInput").toObject();
    if (index == 0) {
        if (toolNavn(toolCall) != "bash" || toolCall.value("kind").toString() != "execute"
            || raw.value("command").toString() != "pwd") {
            reason = "første kald skal være bash pwd";
            return false;
        }
        return true;
    }
    if (index == 1) {
        if (toolNavn(toolCall) != "read_file" || toolCall.value("kind").toString() != "read"
            || raw.value("filePath").toString() != m_filSti
            || !raw.value("offset").isNull() || raw.value("limit").toInt() != 2000) {
            reason = "andet kald skal være read_file med forventet sti, offset og limit";
            return false;
        }
        return true;
    }
    reason = "flere end to tool call er ikke tilladt";
    return false;
}

void SelfTest::onTerminalToolCall(const QJsonObject& update, const QString& sessionId)
{
    if (m_verdictWritten)
        return;
    if (sessionId != m_client->sessionId() || sessionId.trimmed().isEmpty()) {
        finish(false, "toolkald har forkert session-ID i funktion 25");
        return;
    }
    const QString id = update.value("toolCallId").toString();
    const QString art = update.value("sessionUpdate").toString();
    if (id.isEmpty() || (art != "tool_call" && art != "tool_call_update")) {
        finish(false, "toolkald mangler entydige detaljer i funktion 25");
        return;
    }
    QString reason;
    if (art == "tool_call") {
        if (m_terminalToolIds.contains(id)) {
            finish(false, "dublet initial tool call i funktion 25");
            return;
        }
        if (update.value("status").toString() != "in_progress") {
            finish(false, QString("initial tool call %1 har kind=%2 status=%3 i funktion 25")
                   .arg(toolNavn(update), update.value("kind").toString(),
                        update.value("status").toString()));
            return;
        }
        if (!m_terminalPolicy.validateToolCall(update, reason)
            || !terminalToolExpected(update, reason)) {
            finish(false, reason);
            return;
        }
        m_terminalToolIds.append(id);
        m_toolCallOpdateringer.insert(id, update);
        return;
    }
    if (!m_terminalToolIds.contains(id)) {
        finish(false, "tool-opdatering uden initialt kald i funktion 25");
        return;
    }
    const QJsonObject initial = m_toolCallOpdateringer.value(id);
    const QJsonObject samlet = fletToolCall(initial, update);
    m_toolCallOpdateringer.insert(id, samlet);
    const bool allowed = m_terminalAllowOnce.contains(id);
    const bool output = (update.contains("rawOutput") && !update.value("rawOutput").isNull())
                        || update.value("content").toArray().size() > 0;
    if (output && !allowed) {
        m_terminalOutputBeforePermission = true;
        finish(false, "output kom før allow_once i funktion 25");
        return;
    }
    if (!m_terminalPolicy.validateUpdate(initial, update, allowed, reason)) {
        finish(false, reason);
        return;
    }
    const QString status = update.value("status").toString();
    if (status == "completed") {
        if (!allowed || m_terminalCompleted.contains(id)) {
            finish(false, "completed uden entydig allow_once i funktion 25");
            return;
        }
        if (m_terminalToolIds.size() > 1 && id == m_terminalToolIds.at(1)) {
            const QString content = update.value("rawOutput").toObject().value("content").toString();
            if (content != QString("funktion 25 OK\n") || !terminalFileContent()) {
                finish(false, "read_file returnerede ikke det forventede uændrede indhold");
                return;
            }
        }
        m_terminalCompleted.insert(id);
    }
}

void SelfTest::onTerminalPermission()
{
    if (m_verdictWritten)
        return;
    const QVariantMap pending = m_client->pendingPermission();
    if (pending.value("sessionId").toString() != m_client->sessionId()
        || m_client->sessionId().trimmed().isEmpty()) {
        m_client->declinePermission();
        finish(false, "tilladelse har forkert session-ID i funktion 25");
        return;
    }
    const QJsonObject visible = QJsonObject::fromVariantMap(pending.value("toolCall").toMap());
    const QString id = visible.value("toolCallId").toString();
    const int expectedIndex = m_terminalAllowOnce.size();
    if (expectedIndex >= m_terminalToolIds.size() || id != m_terminalToolIds.at(expectedIndex)
        || m_terminalAllowOnce.contains(id)
        || m_client->permissionCount() != expectedIndex + 1) {
        m_client->declinePermission();
        finish(false, "ekstra eller ukorreleret tilladelse i funktion 25");
        return;
    }
    QString reason;
    if (!terminalToolExpected(visible, reason)) {
        m_client->declinePermission();
        finish(false, reason);
        return;
    }
    const QVariantList options = pending.value("options").toList();
    bool allowOnce = options.size() == 1;
    for (int i = 0; i < options.size(); ++i) {
        const QVariantMap option = options.at(i).toMap();
        allowOnce = allowOnce && option.value("optionId").toString() == "allow_once"
                    && option.value("kind").toString() == "allow_once";
    }
    if (!allowOnce || !m_client->answerPermissionSelvtest("allow_once")) {
        m_client->declinePermission();
        finish(false, "præcis allow_once kunne ikke besvares i funktion 25");
        return;
    }
    m_terminalAllowOnce.insert(id);
    m_permissionAnswered = true;
    m_tilladelse = "allow_once";
}

bool SelfTest::terminalFileContent() const
{
    QFile fil(m_filSti);
    if (!fil.open(QIODevice::ReadOnly))
        return false;
    return QString::fromUtf8(fil.readAll()) == QString("funktion 25 OK\n");
}

bool SelfTest::terminalConfigOk() const
{
    return m_configHistorik.contains("mode=ask")
           && m_configHistorik.contains("model=mistral-5-0-flash");
}

bool SelfTest::forventetFilTilladelse(QString& optionId, QString& reason) const
{
    QVariantMap pending = m_client->pendingPermission();
    if (pending.value("sessionId").toString() != m_client->sessionId()
        || m_client->sessionId().trimmed().isEmpty()) {
        reason = "tilladelsen har forkert eller manglende session-ID";
        return false;
    }
    QJsonObject request = QJsonObject::fromVariantMap(pending.value("toolCall").toMap());
    QString id = request.value("toolCallId").toString();
    if (!m_editStarted || id.isEmpty() || id != m_editToolCallId) {
        reason = "tilladelse mangler entydige edit-detaljer";
        return false;
    }
    QJsonObject toolCall = fletToolCall(m_toolCallOpdateringer.value(id), request);
    if (!validerEditInput(toolCall, reason))
        return false;
    QVariantList options = pending.value("options").toList();
    for (int i = 0; i < options.size(); ++i) {
        QVariantMap option = options.at(i).toMap();
        if (option.value("optionId").toString() == "allow_once"
            && option.value("kind").toString() == "allow_once") {
            optionId = "allow_once";
            return true;
        }
    }
    reason = "allow_once mangler for den forventede edit-skrivning";
    return false;
}

void SelfTest::onPermissionRequested()
{
    LogFile::instance()->writeLine("selvtest: tilladelse anmodet");
    if (m_terminalModus) {
        onTerminalPermission();
        return;
    }
    if (m_skaermbilledeModus) {
        kontrollerFilFoerTilladelse();
        if (m_verdictWritten)
            return;
        if (m_permissionAnswered || m_client->permissionCount() != 1) {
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
        if (m_client->answerPermissionSelvtest(optionId)) {
            m_permissionAnswered = true;
            m_tilladelse = optionId;
        } else {
            m_tilladelse = "fejl";
            finish(false, "tilladelse kunne ikke besvares");
        }
        return;
    }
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
    if (!optionId.isEmpty() && m_client->answerPermission(optionId))
        m_permissionAnswered = true;
}

void SelfTest::onPromptResponded(const QString& stopReason)
{
    if ((m_skaermbilledeModus || m_terminalModus) && !m_verdictWritten
        && stopReason != AcpProtokol::kEndTurn)
        finish(false, "uventet stopReason i selvtest: " + stopReason);
}

void SelfTest::afvisFilrequest(qint64 requestId, const QString& reason)
{
    m_client->svarFilrequest(requestId, QJsonObject(), -32602, reason);
    finish(false, reason);
}

void SelfTest::onFsWriteTextFileRequested(qint64 requestId, const QJsonObject& params)
{
    Q_UNUSED(params)
    if (m_skaermbilledeModus || m_terminalModus)
        afvisFilrequest(requestId, "klient-FS er ikke tilladt i selvtest");
}

void SelfTest::onFsReadTextFileRequested(qint64 requestId, const QJsonObject& params)
{
    Q_UNUSED(params)
    if (m_skaermbilledeModus || m_terminalModus)
        afvisFilrequest(requestId, "klient-FS er ikke tilladt i selvtest");
}

void SelfTest::onUnsupportedRequestReceived(qint64 requestId, const QString& method)
{
    Q_UNUSED(requestId)
    if (!m_skaermbilledeModus && !m_terminalModus)
        return;
    m_tilladelse = "afvist: uventet ACP-metode";
    finish(false, "uventet ACP-metode i selvtest: " + method);
}

void SelfTest::onDiffsChanged()
{
    if (m_terminalModus && m_client->diffModel()->diffCount() > 0) {
        finish(false, "skrivende diff er ikke tilladt i funktion 25 trin 1");
        return;
    }
    if (!m_skaermbilledeModus && !m_terminalModus && m_client->diffModel()->diffCount() > 0)
        m_fileWritten = true;
}

bool SelfTest::filUendretFoerTilladelse() const
{
    if (!m_skaermbilledeModus || m_permissionAnswered)
        return true;
    QFile fil(m_filSti);
    if (!fil.open(QIODevice::ReadOnly))
        return false;
    return QString::fromUtf8(fil.readAll()) == m_udgangsIndhold;
}

void SelfTest::kontrollerFilFoerTilladelse()
{
    if (!m_skaermbilledeModus || m_permissionAnswered || m_verdictWritten)
        return;
    if (!filUendretFoerTilladelse()) {
        m_forTidligFilAendring = true;
        m_tilladelse = "afvist: fil ændret før allow_once";
        if (m_client->permissionModel() && m_client->permissionModel()->isPending())
            m_client->declinePermission();
        finish(false, "fil ændret før allow_once");
    }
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
    if (m_terminalModus) {
        m_agentResponsModtaget = !m_client->conversationText().trimmed().isEmpty();
        const bool pass = m_promptSent && terminalConfigOk() && m_terminalToolIds.size() == 2
                          && m_terminalAllowOnce.size() == 2 && m_terminalCompleted.size() == 2
                          && m_client->permissionCount() == 2 && !m_terminalOutputBeforePermission
                          && terminalFileContent() && m_agentResponsModtaget
                          && m_client->stopReason() == AcpProtokol::kEndTurn;
        if (pass)
            finish(true, "read-only bash og read_file med to korrelerede allow_once og end_turn");
        else
            finish(false, QString("read-only-kæde ufuldstændig: prompt=%1 config=%2 tool=%3 tilladelse=%4 completed=%5 output_før=%6 fil=%7 respons=%8 stop=%9")
                   .arg(m_promptSent).arg(terminalConfigOk()).arg(m_terminalToolIds.size())
                   .arg(m_terminalAllowOnce.size()).arg(m_terminalCompleted.size())
                   .arg(m_terminalOutputBeforePermission).arg(terminalFileContent())
                   .arg(m_agentResponsModtaget).arg(m_client->stopReason()));
        return;
    }
    if (m_skaermbilledeModus) {
        m_agentResponsModtaget = !m_client->conversationText().trimmed().isEmpty();
        m_fileWritten = laesForventetFil();
        kontrollerFilFoerTilladelse();
        if (m_verdictWritten)
            return;
        bool pass = m_promptSent && m_billedeSendt && m_permissionAnswered
                    && m_tilladelse == "allow_once" && m_editStarted && m_editCompleted
                    && m_fileWritten && !m_forTidligFilAendring && m_agentResponsModtaget
                    && m_client->stopReason() == AcpProtokol::kEndTurn;
        if (pass)
            finish(true, "skærmbillede sendt, præcis edit allow_once og verificeret skrivning, end_turn modtaget");
        else
            finish(false, QString("edit-kæde ufuldstændig: prompt=%1 billede=%2 tilladelse=%3 edit=%4 fil=%5 respons=%6 stop=%7")
                   .arg(m_promptSent).arg(m_billedeSendt).arg(m_permissionAnswered)
                   .arg(m_editCompleted).arg(m_fileWritten).arg(m_agentResponsModtaget)
                   .arg(m_client->stopReason()));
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
    if ((m_skaermbilledeModus || m_terminalModus) && m_client->permissionModel()
        && m_client->permissionModel()->isPending())
        m_client->declinePermission();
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
    if (m_terminalModus) {
        const QString readId = m_terminalToolIds.size() > 1 ? m_terminalToolIds.at(1) : QString();
        const QString bashId = m_terminalToolIds.size() > 0 ? m_terminalToolIds.at(0) : QString();
        o.insert("funktion", "terminal_tilladelse_på_enhed");
        const QJsonObject identitet = Konfiguration::instance()->maskinelIdentitet();
        o.insert("exact_enhed", TerminalPolicy::exactDevice(identitet));
        o.insert("maskinel_model", identitet.value("model").toString());
        o.insert("os_id", identitet.value("os_id").toString());
        o.insert("bygge_abi", identitet.value("abi").toString());
        o.insert("maskinel_identitet", identitet);
        o.insert("agent_respons", m_client->conversationText());
        o.insert("tilladelse", m_tilladelse);
        QJsonArray tilladelser;
        for (int i = 0; i < m_terminalToolIds.size(); ++i) {
            if (m_terminalAllowOnce.contains(m_terminalToolIds.at(i)))
                tilladelser.append("allow_once");
        }
        o.insert("tilladelser", tilladelser);
        o.insert("konfiguration", QJsonArray::fromStringList(m_configHistorik));
        o.insert("terminal_kommando", "pwd");
        o.insert("terminal_completed", m_terminalCompleted.contains(bashId) && !bashId.isEmpty());
        o.insert("read_file_completed", m_terminalCompleted.contains(readId) && !readId.isEmpty());
        o.insert("fil_laest", m_terminalCompleted.contains(readId) && terminalFileContent());
        o.insert("fil_sti", m_filSti);
        o.insert("output_foer_tilladelse", m_terminalOutputBeforePermission);
        o.insert("builtin_bash_modus", true);
        o.insert("builtin_read_file_modus", true);
        o.insert("terminal_capability_annonceret", false);
        o.insert("klient_fs_skrivning", false);
        o.insert("stopReason", m_client->stopReason());
        o.insert("round_ended", m_roundEnded);
        o.insert("selvtest_exitkode", pass ? 0 : 1);
        o.insert("selvtest_resultat", pass ? QString("pass") : QString("fail"));
        o.insert("vurdering", pass ? QString("pass") : QString("fail"));
    }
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
        o.insert("builtin_edit_modus", true);
        o.insert("builtin_edit_skrivning", m_editCompleted && m_fileWritten
                 && m_permissionAnswered && m_tilladelse == "allow_once" && !m_forTidligFilAendring);
        o.insert("edit_completed", m_editCompleted);
        o.insert("fil_aendret_foer_tilladelse", m_forTidligFilAendring);
        o.insert("stopReason", m_client->stopReason());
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
