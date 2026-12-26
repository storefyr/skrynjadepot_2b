#include "agentprocess.h"

#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QProcessEnvironment>

#include "konfiguration.h"

AgentProcess::AgentProcess(QObject* parent)
    : QObject(parent)
    , m_process(new QProcess(this))
{
    connect(m_process, SIGNAL(errorOccurred(QProcess::ProcessError)),
            this, SLOT(processError(QProcess::ProcessError)));
    connect(m_process, SIGNAL(finished(int,QProcess::ExitStatus)),
            this, SLOT(processFinished(int,QProcess::ExitStatus)));
}

AgentProcess::AgentProcess(const QString& program, const QStringList& args, QObject* parent)
    : QObject(parent)
    , m_process(new QProcess(this))
    , m_program(program)
    , m_args(args)
{
    connect(m_process, SIGNAL(errorOccurred(QProcess::ProcessError)),
            this, SLOT(processError(QProcess::ProcessError)));
    connect(m_process, SIGNAL(finished(int,QProcess::ExitStatus)),
            this, SLOT(processFinished(int,QProcess::ExitStatus)));
}

QString AgentProcess::agentPath() const
{
    return Konfiguration::instance()->agentPath();
}

void AgentProcess::setAgentPath(const QString& path)
{
    Konfiguration::instance()->setAgentPath(path);
}

void AgentProcess::setAktiveredeVaerktoejer(const QStringList& vaerktoejer)
{
    m_aktiveredeVaerktoejer = vaerktoejer;
}

bool AgentProcess::start()
{
    m_lastError.clear();
    QString program = m_program.isEmpty() ? agentPath() : m_program;
    if (!QFileInfo::exists(program)) {
        m_lastError = "agent ikke fundet: " + program;
        emit error(m_lastError);
        return false;
    }
    if (m_process->state() != QProcess::NotRunning)
        return true;
    if (!m_aktiveredeVaerktoejer.isEmpty()) {
        QJsonArray vaerktoejer;
        for (int i = 0; i < m_aktiveredeVaerktoejer.size(); ++i)
            vaerktoejer.append(m_aktiveredeVaerktoejer.at(i));
        QProcessEnvironment miljoe = QProcessEnvironment::systemEnvironment();
        miljoe.insert("VIBE_ENABLED_TOOLS",
                      QString::fromUtf8(QJsonDocument(vaerktoejer).toJson(QJsonDocument::Compact)));
        miljoe.insert("VIBE_ENABLE_MCP", "false");
        miljoe.insert("VIBE_ENABLE_CONNECTORS", "false");
        if (m_aktiveredeVaerktoejer.contains("bash")
            || m_aktiveredeVaerktoejer.contains("read_file")) {
            miljoe.insert("VIBE_TOOLS__BASH__PERMISSION", "\"ask\"");
            miljoe.insert("VIBE_TOOLS__BASH__ALLOWLIST", "[]");
            miljoe.insert("VIBE_TOOLS__BASH__ALLOWLIST_EXTRA", "[]");
            miljoe.insert("VIBE_TOOLS__READ_FILE__PERMISSION", "\"ask\"");
            miljoe.insert("VIBE_TOOLS__READ_FILE__ALLOWLIST", "[]");
            miljoe.insert("VIBE_TOOLS__READ_FILE__ALLOWLIST_EXTRA", "[]");
            miljoe.insert("GIT_PAGER", "cat");
            miljoe.insert("PAGER", "cat");
            miljoe.insert("GIT_TERMINAL_PROMPT", "0");
            miljoe.insert("GH_PROMPT_DISABLED", "1");
        }
        m_process->setProcessEnvironment(miljoe);
    }
    m_process->setProgram(program);
    m_process->setArguments(m_args);
    m_process->start();
    if (!m_process->waitForStarted(3000)) {
        m_lastError = "agent kunne ikke startes: " + program;
        emit error(m_lastError);
        return false;
    }
    return true;
}

bool AgentProcess::stopAgent()
{
    if (m_process->state() != QProcess::Running)
        return true;
    m_process->terminate();
    if (!m_process->waitForFinished(2000)) {
        m_process->kill();
        if (!m_process->waitForFinished(2000)) {
            m_lastError = "agent overlevede kill: " + m_process->program();
            emit error(m_lastError);
            return false;
        }
    }
    return true;
}

bool AgentProcess::isRunning() const
{
    return m_process->state() == QProcess::Running;
}

QString AgentProcess::lastError() const
{
    return m_lastError;
}

QProcess* AgentProcess::process() const
{
    return m_process;
}

void AgentProcess::processError(QProcess::ProcessError errorCode)
{
    Q_UNUSED(errorCode);
    if (m_process->error() == QProcess::FailedToStart)
        m_lastError = "agent kunne ikke startes: " + m_process->program();
    else
        m_lastError = "agentproces fejlede";
    emit error(m_lastError);
}

void AgentProcess::processFinished(int exitKode, QProcess::ExitStatus status)
{
    Q_UNUSED(status);
    emit finished(exitKode);
}
