#include "acpclient.h"

#include <QFile>

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>

#include "acpframereader.h"
#include "acpoptagelse.h"
#include "acpprotokol.h"
#include "konfiguration.h"
#include "acpsession.h"
#include "agentprocess.h"
#include "diffmodel.h"
#include "configurationmodel.h"
#include "conversationmodel.h"
#include "logfile.h"
#include "permissionmodel.h"
#include "toolcallmodel.h"

static QJsonObject fletClientToolCall(QJsonObject basis, const QJsonObject& overlay)
{
    for (QJsonObject::const_iterator it = overlay.constBegin(); it != overlay.constEnd(); ++it)
        basis.insert(it.key(), it.value());
    return basis;
}

AcpClient::AcpClient(QObject* parent)
    : AcpClient(0, 0, parent)
{
}

AcpClient::AcpClient(AcpFrameReader* reader, QIODevice* udEnhed, QObject* parent)
    : QObject(parent)
    , m_process(new AgentProcess(this))
    , m_reader(reader ? reader : new AcpFrameReader(m_process->process(), this))
    , m_optagelse(0)
    , m_udEnhed(udEnhed)
    , m_protokol(new AcpProtokol(this))
    , m_session(new AcpSession(m_protokol, this))
    , m_conversation(0)
    , m_toolCallModel(0)
    , m_permissionModel(0)
    , m_diff(0)
    , m_configModel(0)
    , m_klientFiladgangAktiveret(false)
    , m_filrequestBesvaret(false)
    , m_terminalPolicyAktiv(false)
    , m_terminalPolicyExplicit(false)
{
    connect(m_reader, SIGNAL(messageReady(QByteArray)), this, SLOT(receiveLine(QByteArray)));
    connect(m_reader, SIGNAL(lineDropped(QByteArray,QString)), this, SLOT(onLineDropped(QByteArray,QString)));
    connect(m_reader, SIGNAL(haleReady(QByteArray)), this, SLOT(onHaleReady(QByteArray)));
    connect(m_process, SIGNAL(error(QString)), this, SLOT(receiveAgentError(QString)));
    connect(m_process, SIGNAL(finished(int)), this, SLOT(processFinished(int)));
    connect(m_protokol, SIGNAL(messageOut(AcpMessage)), this, SLOT(onMessageOut(AcpMessage)));
    connect(m_protokol, SIGNAL(responseError(QString,QString)), this, SLOT(onResponseError(QString,QString)));
    connect(m_protokol, SIGNAL(initializeResponded(QJsonObject)), this, SLOT(onInitializeResponded(QJsonObject)));
    connect(m_protokol, SIGNAL(permissionRequestReceived(qint64,QJsonObject)), this, SLOT(onPermissionRequest(qint64,QJsonObject)));
    connect(m_protokol, SIGNAL(fsReadTextFileRequested(qint64,QJsonObject)), this, SLOT(onFsReadTextFileRequest(qint64,QJsonObject)));
    connect(m_protokol, SIGNAL(fsWriteTextFileRequested(qint64,QJsonObject)), this, SLOT(onFsWriteTextFileRequest(qint64,QJsonObject)));
    connect(m_protokol, SIGNAL(unsupportedRequestReceived(qint64,QString)), this, SIGNAL(unsupportedRequestReceived(qint64,QString)));
    connect(m_session, SIGNAL(messageOut(AcpMessage)), this, SLOT(onMessageOut(AcpMessage)));
    connect(m_session, SIGNAL(sessionCreated(QString)), this, SIGNAL(sessionCreated(QString)));
    connect(m_session, SIGNAL(historyChanged()), this, SIGNAL(historyChanged()));
    connect(m_session, SIGNAL(promptStarted()), this, SLOT(onPromptStarted()));
    connect(m_protokol, SIGNAL(agentMessageChunk(QString)), this, SLOT(onAgentMessageChunk(QString)));
    connect(m_protokol, SIGNAL(toolCallAdded(QString,QString,QString)), this, SLOT(onToolCallAdded(QString,QString,QString)));
    connect(m_protokol, SIGNAL(toolCallUpdated(QString,QString,QString)), this, SLOT(onToolCallUpdated(QString,QString,QString)));
    connect(m_protokol, SIGNAL(toolCallObserved(QJsonObject)), this, SIGNAL(toolCallObserved(QJsonObject)));
    connect(m_protokol, SIGNAL(toolCallObservedForSession(QJsonObject,QString)), this, SIGNAL(toolCallObservedForSession(QJsonObject,QString)));
    connect(m_protokol, SIGNAL(toolCallObservedForSession(QJsonObject,QString)), this, SLOT(onToolCallObservedForSession(QJsonObject,QString)));
    connect(m_protokol, SIGNAL(promptResponded(QString)), this, SIGNAL(promptResponded(QString)));
    connect(m_protokol, SIGNAL(diffContent(QString,QString)), this, SLOT(onDiffContent(QString,QString)));
    connect(m_protokol, SIGNAL(outputContent(QString)), this, SLOT(onOutputContent(QString)));
    connect(m_protokol, SIGNAL(roundEnded()), this, SLOT(onRoundEnded()));
    connect(m_protokol, SIGNAL(configOptionResponded(QJsonObject)), this, SIGNAL(configOptionResponded(QJsonObject)));
}

AcpClient::~AcpClient()
{
    stopAcpOptagelse();
    m_process->stopAgent();
}

void AcpClient::setConversationModel(ConversationModel* model)
{
    m_conversation = model;
    if (m_conversation)
        connect(m_conversation, SIGNAL(changed()), this, SIGNAL(conversationChanged()));
}

void AcpClient::setToolCallModel(ToolCallModel* model)
{
    m_toolCallModel = model;
    if (m_toolCallModel)
        connect(m_toolCallModel, SIGNAL(changed()), this, SIGNAL(toolCallsChanged()));
}

void AcpClient::setPermissionModel(PermissionModel* model)
{
    m_permissionModel = model;
    if (m_permissionModel)
        connect(m_permissionModel, SIGNAL(changed()), this, SIGNAL(permissionChanged()));
}

void AcpClient::setDiffModel(DiffModel* model)
{
    m_diff = model;
    if (m_diff) {
        connect(m_diff, SIGNAL(changed()), this, SIGNAL(diffsChanged()));
        connect(m_diff, SIGNAL(changed()), this, SIGNAL(outputsChanged()));
    }
}

void AcpClient::setConfigurationModel(ConfigurationModel* model)
{
    m_configModel = model;
    if (m_configModel)
        connect(m_configModel, SIGNAL(changed()), this, SIGNAL(configChanged()));
}

bool AcpClient::startAgent()
{
    if (terminalPolicyAktiv() && m_aktiveredeAgentVaerktoejer.isEmpty())
        setAktiveredeAgentVaerktoejer(QStringList() << "bash" << "read_file");
    if (!m_process->start()) {
        m_lastError = m_process->lastError();
        emit agentError(m_lastError);
        return false;
    }
    sendInitialize();
    return true;
}

bool AcpClient::startAcpOptagelse(const QString& udfil)
{
    if (m_optagelse || udfil.isEmpty())
        return false;
    m_optagelse = new AcpOptagelse(udfil, this);
    return true;
}

bool AcpClient::stopAcpOptagelse()
{
    if (!m_optagelse)
        return true;
    bool ok = m_optagelse->skriv();
    m_optagelse = 0;
    return ok;
}

void AcpClient::sendInitialize()
{
    m_session->initialize();
}

void AcpClient::startSession()
{
    m_session->startSession();
}

void AcpClient::sendSessionNew(const QString& cwd)
{
    m_session->sendSessionNew(cwd);
}

void AcpClient::sendSessionPrompt(const QString& prompt)
{
    if (m_conversation)
        m_conversation->addUserMessage(prompt);
    m_session->sendSessionPrompt(prompt);
}

void AcpClient::sendSessionPromptMedBillede(const QString& prompt, const QByteArray& billedePng)
{
    if (m_conversation)
        m_conversation->addUserMessage(prompt);
    m_session->sendSessionPrompt(prompt, billedePng);
}

void AcpClient::sendSessionPromptMedBilledeFraFil(const QString& prompt, const QString& billedeFil)
{
    if (m_conversation)
        m_conversation->addUserMessage(prompt);
    QFile f(billedeFil);
    if (!f.open(QIODevice::ReadOnly)) {
        m_session->sendSessionPrompt(prompt);
        return;
    }
    m_session->sendSessionPrompt(prompt, f.readAll());
}

ConversationModel* AcpClient::conversationModel() const
{
    return m_conversation;
}

ToolCallModel* AcpClient::toolCallModel() const
{
    return m_toolCallModel;
}

QVariantList AcpClient::toolCalls() const
{
    return m_toolCallModel ? m_toolCallModel->toolCalls() : QVariantList();
}

QString AcpClient::conversationText() const
{
    return m_conversation ? m_conversation->lastText() : QString();
}

QVariantList AcpClient::conversationMessages() const
{
    return m_conversation ? m_conversation->messages() : QVariantList();
}

int AcpClient::conversationRound() const
{
    return m_conversation ? m_conversation->round() : 0;
}

QString AcpClient::conversationStatus() const
{
    return m_conversation ? m_conversation->status() : QString();
}

void AcpClient::acknowledgeToolCall(const QString& toolCallId)
{
    if (m_toolCallModel)
        m_toolCallModel->acknowledge(toolCallId);
}

bool AcpClient::answerPermission(const QString& optionId)
{
    if (!m_permissionModel || !m_permissionModel->isPending())
        return false;
    const QString toolCallId = m_pendingPermissionParams.value("toolCall")
                               .toObject().value("toolCallId").toString();
    const QJsonObject initial = m_toolCallInitial.value(toolCallId);
    const QString toolName = TerminalPolicy::toolName(initial);
    const bool terminalTool = toolName == "bash" || toolName == "read_file"
                              || m_permissionModel->pendingKind().startsWith("terminal/");
    if (terminalPolicyAktiv() || terminalTool
        || Konfiguration::instance()->terminalAnmodet()) {
        QString validatedOption;
        QString reason;
        const bool valid = terminalPolicyAktiv() && optionId == "allow_once"
                           && !m_allowOnceToolCalls.contains(toolCallId)
                           && !m_toolCallViolations.contains(toolCallId)
                           && m_terminalPolicy.validatePermission(
                               initial, m_pendingPermissionParams, m_session->sessionId(),
                               validatedOption, reason)
                           && validatedOption == "allow_once";
        if (!valid) {
            if (!reason.isEmpty())
                emit terminalPolicyViolation(reason);
            declinePermission();
            return false;
        }
        QJsonObject outcome;
        outcome.insert("outcome", "selected");
        outcome.insert("optionId", "allow_once");
        QJsonObject result;
        result.insert("outcome", outcome);
        sendMessage(AcpMessage::response(m_permissionModel->requestId(), result));
        m_permissionModel->setAnswered();
        m_allowOnceToolCalls.insert(toolCallId);
        return true;
    }
    QJsonObject outcome;
    outcome.insert("outcome", "selected");
    outcome.insert("optionId", optionId);
    QJsonObject result;
    result.insert("outcome", outcome);
    sendMessage(AcpMessage::response(m_permissionModel->requestId(), result));
    m_permissionModel->setAnswered();
    return true;
}

bool AcpClient::declinePermission()
{
    if (!m_permissionModel || !m_permissionModel->isPending())
        return false;
    QJsonObject outcome;
    outcome.insert("outcome", "cancelled");
    QJsonObject result;
    result.insert("outcome", outcome);
    sendMessage(AcpMessage::response(m_permissionModel->requestId(), result));
    m_permissionModel->setAnswered();
    return true;
}

void AcpClient::sessionCancel()
{
    m_session->sessionCancel();
}

void AcpClient::stopAgent()
{
    if (!m_process->stopAgent())
        emit agentError(m_process->lastError());
}

void AcpClient::setKlientFiladgangAktiveret(bool aktiv)
{
    m_klientFiladgangAktiveret = aktiv;
    m_session->setKlientFiladgangAktiveret(aktiv);
}

void AcpClient::setAktiveredeAgentVaerktoejer(const QStringList& vaerktoejer)
{
    m_aktiveredeAgentVaerktoejer = vaerktoejer;
    m_process->setAktiveredeVaerktoejer(vaerktoejer);
}

void AcpClient::setTerminalPolicyAktiv(bool aktiv)
{
    m_terminalPolicyAktiv = aktiv;
    m_terminalPolicyExplicit = true;
}

void AcpClient::setTerminalApprovedRoot(const QString& path)
{
    m_terminalPolicy.setApprovedRoot(path);
}

bool AcpClient::terminalPolicyAktiv() const
{
    if (m_terminalPolicyExplicit)
        return m_terminalPolicyAktiv;
    return Konfiguration::instance()->terminalAktivPaaEnhed();
}

void AcpClient::svarFilrequest(qint64 id, const QJsonObject& result,
                               int fejlKode, const QString& fejl)
{
    m_filrequestBesvaret = true;
    if (fejlKode == 0)
        sendMessage(AcpMessage::response(id, result));
    else
        sendMessage(AcpMessage::errorResponse(id, fejlKode, fejl));
}

PermissionModel* AcpClient::permissionModel() const
{
    return m_permissionModel;
}

QVariantMap AcpClient::pendingPermission() const
{
    return m_permissionModel ? m_permissionModel->pendingPermission() : QVariantMap();
}

int AcpClient::permissionCount() const
{
    return m_permissionModel ? m_permissionModel->requests() : 0;
}

DiffModel* AcpClient::diffModel() const
{
    return m_diff;
}

QVariantList AcpClient::diffs() const
{
    return m_diff ? m_diff->diffs() : QVariantList();
}

QVariantList AcpClient::outputs() const
{
    return m_diff ? m_diff->outputs() : QVariantList();
}

ConfigurationModel* AcpClient::configurationModel() const
{
    return m_configModel;
}

void AcpClient::setConfigOption(const QString& configId, const QVariant& value)
{
    QJsonObject params;
    params.insert("sessionId", m_session->sessionId());
    params.insert("configId", configId);
    params.insert("value", QJsonValue::fromVariant(value));
    sendRequest(AcpProtokol::kSetConfigOption, params);
}

void AcpClient::clearStoredSessionForSelvtest()
{
    if (m_session)
        m_session->clearStoredSession();
}

bool AcpClient::answerPermissionSelvtest(const QString& optionId)
{
    if (terminalPolicyAktiv())
        return answerPermission(optionId);
    if (!m_permissionModel || !m_permissionModel->isPending())
        return false;
    QJsonObject outcome;
    outcome.insert("outcome", "selected");
    outcome.insert("optionId", optionId);
    QJsonObject result;
    result.insert("outcome", outcome);
    sendMessage(AcpMessage::response(m_permissionModel->requestId(), result));
    m_permissionModel->setAnswered();
    return true;
}

QString AcpClient::agentPath() const
{
    return m_process->agentPath();
}

void AcpClient::setAgentsti(const QString& path)
{
    m_process->setAgentPath(path);
    emit agentPathChanged();
}

QString AcpClient::sessionId() const
{
    return m_session->sessionId();
}

QString AcpClient::stopReason() const
{
    return m_session->stopReason();
}

bool AcpClient::hadRestoredHistory() const
{
    return m_session->hadRestoredHistory();
}

QString AcpClient::lastError() const
{
    return m_lastError;
}

AgentProcess* AcpClient::agentProcess() const
{
    return m_process;
}

QVariantList AcpClient::configOptions() const
{
    return m_configOptions;
}

qint64 AcpClient::sendRequest(const QString& method, const QJsonObject& params)
{
    qint64 id = m_protokol->registerRequest(method);
    sendMessage(AcpMessage::request(id, method, params));
    return id;
}

void AcpClient::sendMessage(const AcpMessage& message)
{
    write(message.tilJson() + "\n", message);
}

void AcpClient::write(const QByteArray& line, const AcpMessage& message)
{
    QIODevice* ud = m_udEnhed ? m_udEnhed : m_process->process();
    if (ud && ud->isOpen()) {
        ud->write(line);
        if (m_optagelse)
            m_optagelse->optagUdsendt(message);
        emit messageSent(line);
    }
}

void AcpClient::receiveLine(const QByteArray& line)
{
    bool ok = false;
    AcpMessage message = AcpMessage::fraJson(line, &ok);
    if (ok) {
        if (m_optagelse)
            m_optagelse->optagModtaget(message);
        LogFile::instance()->writeDiagnose("modtaget: " + QString::fromUtf8(line.left(200)));
        m_protokol->handleMessage(message);
    } else {
        LogFile::instance()->writeLine(QString("kasseret hale (ugyldig json): %1 bytes").arg(line.size()));
    }
}

void AcpClient::onMessageOut(const AcpMessage& message)
{
    LogFile::instance()->writeDiagnose("sendt: " + QString::fromUtf8(message.tilJson().left(200)));
    sendMessage(message);
}

void AcpClient::onResponseError(const QString& method, const QString& message)
{
    Q_UNUSED(method);
    m_lastError = message;
    emit agentError(m_lastError);
}

void AcpClient::onInitializeResponded(const QJsonObject& result)
{
    QJsonArray options = result.value("configOptions").toArray();
    m_configOptions.clear();
    for (int i = 0; i < options.size(); ++i)
        m_configOptions.append(options.at(i).toObject().toVariantMap());
    if (m_configModel)
        m_configModel->setConfigOptions(m_configOptions);
    emit initializeResponse(result);
    emit agentReady();
}

void AcpClient::onPromptStarted()
{
    m_toolCallInitial.clear();
    m_toolCallSamlet.clear();
    m_allowOnceToolCalls.clear();
    m_toolCallViolations.clear();
    m_pendingPermissionParams = QJsonObject();
    if (m_conversation)
        m_conversation->startRound();
}

void AcpClient::onPermissionRequest(qint64 requestId, const QJsonObject& params)
{
    m_pendingPermissionParams = params;
    QJsonObject visible = params;
    const QJsonObject request = params.value("toolCall").toObject();
    const QString toolCallId = request.value("toolCallId").toString();
    visible.insert("toolCall", fletClientToolCall(m_toolCallInitial.value(toolCallId), request));
    if (terminalPolicyAktiv()) {
        visible.insert("terminalPolicyAktiv", true);
        QJsonArray allowOnce;
        const QJsonArray options = params.value("options").toArray();
        for (int i = 0; i < options.size(); ++i) {
            const QJsonObject option = options.at(i).toObject();
            if (option.value("optionId").toString() == "allow_once"
                && option.value("kind").toString() == "allow_once")
                allowOnce.append(option);
        }
        visible.insert("options", allowOnce);
    }
    if (m_permissionModel)
        m_permissionModel->setRequest(requestId, visible);
    emit permissionRequested();
}

void AcpClient::onFsReadTextFileRequest(qint64 requestId, const QJsonObject& params)
{
    m_filrequestBesvaret = false;
    emit fsReadTextFileRequested(requestId, params);
    if (!m_klientFiladgangAktiveret && !m_filrequestBesvaret)
        svarFilrequest(requestId, QJsonObject(), -32601, "klientfiladgang er ikke aktiveret");
}

void AcpClient::onFsWriteTextFileRequest(qint64 requestId, const QJsonObject& params)
{
    m_filrequestBesvaret = false;
    emit fsWriteTextFileRequested(requestId, params);
    if (!m_klientFiladgangAktiveret && !m_filrequestBesvaret)
        svarFilrequest(requestId, QJsonObject(), -32601, "klientfiladgang er ikke aktiveret");
}

void AcpClient::onAgentMessageChunk(const QString& text)
{
    if (m_conversation)
        m_conversation->addChunk(text);
}

void AcpClient::onToolCallObservedForSession(const QJsonObject& update, const QString& sessionId)
{
    if (sessionId != m_session->sessionId())
        return;
    const QString id = update.value("toolCallId").toString();
    const QString art = update.value("sessionUpdate").toString();
    if (id.isEmpty())
        return;
    if (art == "tool_call") {
        if (m_toolCallInitial.contains(id)) {
            if (terminalPolicyAktiv()) {
                m_toolCallViolations.insert(id);
                emit terminalPolicyViolation("flere initiale tool call med samme ID");
            }
            return;
        }
        m_toolCallInitial.insert(id, update);
        m_toolCallSamlet.insert(id, update);
        if (terminalPolicyAktiv()) {
            QString reason;
            if (!m_terminalPolicy.validateToolCall(update, reason)) {
                m_toolCallViolations.insert(id);
                emit terminalPolicyViolation(reason);
            }
        }
        return;
    }
    if (art != "tool_call_update")
        return;
    if (!m_toolCallInitial.contains(id)) {
        if (terminalPolicyAktiv()) {
            m_toolCallViolations.insert(id);
            emit terminalPolicyViolation("tool-opdatering uden initialt tool call");
        }
        return;
    }
    m_toolCallSamlet.insert(id, fletClientToolCall(m_toolCallSamlet.value(id), update));
    if (terminalPolicyAktiv()) {
        QString reason;
        if (!m_terminalPolicy.validateUpdate(m_toolCallInitial.value(id), update,
                                             m_allowOnceToolCalls.contains(id), reason)) {
            m_toolCallViolations.insert(id);
            emit terminalPolicyViolation(reason);
        }
    }
}

void AcpClient::onToolCallAdded(const QString& toolCallId, const QString& title, const QString& status)
{
    if (m_toolCallModel)
        m_toolCallModel->addToolCall(toolCallId, title, status);
}

void AcpClient::onToolCallUpdated(const QString& toolCallId, const QString& status, const QString& title)
{
    if (m_toolCallModel)
        m_toolCallModel->updateToolCall(toolCallId, status, title);
}

void AcpClient::onDiffContent(const QString& path, const QString& diff)
{
    if (m_diff)
        m_diff->addDiff(path, diff);
}

void AcpClient::onOutputContent(const QString& text)
{
    if (m_diff)
        m_diff->addOutput(text);
}

void AcpClient::onRoundEnded()
{
    if (m_conversation)
        m_conversation->endRound();
    emit roundFinished();
}

void AcpClient::onLineDropped(const QByteArray& line, const QString& reason)
{
    LogFile::instance()->writeLine(QString("lineDropped (%1): %2 bytes").arg(reason).arg(line.size()));
}

void AcpClient::onHaleReady(const QByteArray& hale)
{
    LogFile::instance()->writeLine(QString("haleReady ved EOF: %1 bytes").arg(hale.size()));
}

void AcpClient::receiveAgentError(const QString& error)
{
    m_lastError = error;
    emit agentError(error);
}

void AcpClient::processFinished(int exitKode)
{
    emit agentDied(exitKode);
}
