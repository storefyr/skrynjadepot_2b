#ifndef SELFTEST_H
#define SELFTEST_H

#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>

#include "terminalpolicy.h"

class AcpClient;
class QTimer;

class SelfTest : public QObject
{
    Q_OBJECT
public:
    explicit SelfTest(AcpClient* client, QObject* parent = 0);

    void start(const QString& prompt, const QString& verdictPath);
    void setOptagAcp(const QString& udfil);
    Q_INVOKABLE void setSkaermbilledeModus(bool aktiv);
    Q_INVOKABLE void setTerminalModus(bool aktiv);
    Q_INVOKABLE void setBilledeSti(const QString& sti);
    Q_INVOKABLE void setFilSti(const QString& sti);
    Q_INVOKABLE void setSkaermbillede(const QByteArray& png);
    static QString funktion24Prompt(const QString& filSti);
    static QString funktion25Prompt(const QString& filSti);
    bool verdictWritten() const;
    QJsonObject verdict() const;
    QString verdictPath() const;

signals:
    void finished(int exitKode);
    void skaermbilledeAfterspurgt();

private slots:
    void onAgentReady();
    void onSessionCreated(const QString& sessionId);
    void onConfigOptionResponded(QJsonObject result);
    void onPermissionRequested();
    void onPromptResponded(const QString& stopReason);
    void onRoundFinished();
    void onAgentError(const QString& error);
    void onAgentDied(int kode);
    void onMessageSent(const QByteArray& line);
    void onToolCallObservedForSession(const QJsonObject& update, const QString& sessionId);
    void onFsReadTextFileRequested(qint64 requestId, const QJsonObject& params);
    void onFsWriteTextFileRequested(qint64 requestId, const QJsonObject& params);
    void onUnsupportedRequestReceived(qint64 requestId, const QString& method);
    void onDiffsChanged();
    void onWatchdogTimeout();

protected:
    int m_watchdogMs;

private:
    void writeVerdict(bool pass, const QString& reason);
    void finish(bool pass, const QString& reason);
    bool forventetFilTilladelse(QString& optionId, QString& reason) const;
    bool laesForventetFil() const;
    bool filUendretFoerTilladelse() const;
    void kontrollerFilFoerTilladelse();
    bool validerEditInput(const QJsonObject& toolCall, QString& reason) const;
    void afvisFilrequest(qint64 requestId, const QString& reason);
    void onTerminalToolCall(const QJsonObject& update, const QString& sessionId);
    void onTerminalPermission();
    bool terminalToolExpected(const QJsonObject& toolCall, QString& reason) const;
    bool terminalFileContent() const;
    bool terminalConfigOk() const;

    AcpClient* m_client;
    QString m_prompt;
    QString m_verdictPath;
    QString m_optagAcpUdfil;
    bool m_optagAcpStartet;
    bool m_optagAcpSkrevet;
    bool m_verdictWritten;
    bool m_promptSent;
    bool m_permissionAnswered;
    bool m_fileWritten;
    bool m_skaermbilledeModus;
    bool m_terminalModus;
    bool m_editStarted;
    bool m_editCompleted;
    bool m_forTidligFilAendring;
    QString m_editToolCallId;
    QString m_udgangsIndhold;
    bool m_billedeSendt;
    bool m_agentResponsModtaget;
    bool m_roundEnded;
    int m_configOptionSvar;
    QString m_billedeSti;
    QString m_filSti;
    QString m_tilladelse;
    QStringList m_configHistorik;
    QByteArray m_billedePng;
    QHash<QString, QJsonObject> m_toolCallOpdateringer;
    TerminalPolicy m_terminalPolicy;
    QStringList m_terminalToolIds;
    QSet<QString> m_terminalAllowOnce;
    QSet<QString> m_terminalCompleted;
    bool m_terminalOutputBeforePermission;
    QTimer* m_watchdog;
};

#endif
