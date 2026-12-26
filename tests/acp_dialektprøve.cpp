#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QTemporaryDir>
#include <QTimer>

#include <cstdio>

#include "acpclient.h"
#include "acpframereader.h"
#include "acpprotokol.h"
#include "agentprocess.h"
#include "configurationmodel.h"
#include "conversationmodel.h"
#include "diffmodel.h"
#include "hemmelighedsfilter.h"
#include "permissionmodel.h"
#include "selftest.h"
#include "toolcallmodel.h"

static QString renset(QString tekst)
{
    return Hemmelighedsfilter::filtrer(tekst).left(600);
}

static int taelMetode(const QJsonValue& value, const QString& method)
{
    int count = 0;
    if (value.isObject()) {
        QJsonObject object = value.toObject();
        if (object.value("method").toString() == method)
            count = 1;
        for (QJsonObject::const_iterator it = object.constBegin(); it != object.constEnd(); ++it)
            count += taelMetode(it.value(), method);
    } else if (value.isArray()) {
        QJsonArray array = value.toArray();
        for (int i = 0; i < array.size(); ++i)
            count += taelMetode(array.at(i), method);
    }
    return count;
}

static int taelTerminalMetoder(const QJsonValue& value)
{
    int count = 0;
    if (value.isObject()) {
        QJsonObject object = value.toObject();
        if (object.value("method").toString().startsWith("terminal/"))
            count = 1;
        for (QJsonObject::const_iterator it = object.constBegin(); it != object.constEnd(); ++it)
            count += taelTerminalMetoder(it.value());
    } else if (value.isArray()) {
        QJsonArray array = value.toArray();
        for (int i = 0; i < array.size(); ++i)
            count += taelTerminalMetoder(array.at(i));
    }
    return count;
}

static int taelAllowOnceSvar(const QJsonValue& value)
{
    int count = 0;
    if (value.isObject()) {
        QJsonObject object = value.toObject();
        QJsonObject outcome = object.value("result").toObject().value("outcome").toObject();
        if (outcome.value("outcome").toString() == "selected"
            && outcome.value("optionId").toString() == "allow_once")
            count = 1;
        for (QJsonObject::const_iterator it = object.constBegin(); it != object.constEnd(); ++it)
            count += taelAllowOnceSvar(it.value());
    } else if (value.isArray()) {
        QJsonArray array = value.toArray();
        for (int i = 0; i < array.size(); ++i)
            count += taelAllowOnceSvar(array.at(i));
    }
    return count;
}

static int taelFaerdigEdit(const QJsonValue& value)
{
    int count = 0;
    if (value.isObject()) {
        QJsonObject object = value.toObject();
        if (object.value("sessionUpdate").toString() == "tool_call_update"
            && object.value("kind").toString() == "edit"
            && object.value("status").toString() == "completed")
            count = 1;
        for (QJsonObject::const_iterator it = object.constBegin(); it != object.constEnd(); ++it)
            count += taelFaerdigEdit(it.value());
    } else if (value.isArray()) {
        QJsonArray array = value.toArray();
        for (int i = 0; i < array.size(); ++i)
            count += taelFaerdigEdit(array.at(i));
    }
    return count;
}

static int taelStopReason(const QJsonValue& value, const QString& stopReason)
{
    int count = 0;
    if (value.isObject()) {
        QJsonObject object = value.toObject();
        if (object.value("result").toObject().value("stopReason").toString() == stopReason)
            count = 1;
        for (QJsonObject::const_iterator it = object.constBegin(); it != object.constEnd(); ++it)
            count += taelStopReason(it.value(), stopReason);
    } else if (value.isArray()) {
        QJsonArray array = value.toArray();
        for (int i = 0; i < array.size(); ++i)
            count += taelStopReason(array.at(i), stopReason);
    }
    return count;
}

struct ToolObserv {
    QJsonObject update;
    QString sessionId;
};

static void samlBevis(const QJsonValue& value, QList<QJsonObject>& permissioner,
                      QList<QJsonObject>& allowSvar, QList<ToolObserv>& tools,
                      QList<QJsonObject>& prompts, const QString& sessionId = QString())
{
    if (value.isObject()) {
        QJsonObject object = value.toObject();
        QString aktivSession = sessionId;
        if (object.value("sessionId").isString())
            aktivSession = object.value("sessionId").toString();
        QString method = object.value("method").toString();
        if (method == "session/request_permission")
            permissioner.append(object);
        QJsonObject outcome = object.value("result").toObject().value("outcome").toObject();
        if (outcome.value("outcome").toString() == "selected"
            && outcome.value("optionId").toString() == "allow_once")
            allowSvar.append(object);
        if (method == "session/prompt")
            prompts.append(object);
        QString art = object.value("sessionUpdate").toString();
        if (art == "tool_call" || art == "tool_call_update") {
            ToolObserv observ;
            observ.update = object;
            observ.sessionId = aktivSession;
            tools.append(observ);
        }
        for (QJsonObject::const_iterator it = object.constBegin(); it != object.constEnd(); ++it)
            samlBevis(it.value(), permissioner, allowSvar, tools, prompts, aktivSession);
    } else if (value.isArray()) {
        QJsonArray array = value.toArray();
        for (int i = 0; i < array.size(); ++i)
            samlBevis(array.at(i), permissioner, allowSvar, tools, prompts, sessionId);
    }
}

static bool billedblokFundet(const QJsonObject& prompt)
{
    QJsonArray blokke = prompt.value("params").toObject().value("prompt").toArray();
    for (int i = 0; i < blokke.size(); ++i) {
        QJsonObject blok = blokke.at(i).toObject();
        if (blok.value("type").toString() == "image"
            && blok.value("mimeType").toString() == "image/png"
            && blok.value("data").toString() == "[SANERET]")
            return true;
    }
    return false;
}

static bool editBevisOk(const QJsonObject& optag)
{
    QList<QJsonObject> permissioner;
    QList<QJsonObject> allowSvar;
    QList<ToolObserv> tools;
    QList<QJsonObject> prompts;
    samlBevis(optag, permissioner, allowSvar, tools, prompts);
    if (permissioner.size() != 1 || allowSvar.size() != 1 || prompts.size() != 1
        || !billedblokFundet(prompts.first())
        || taelMetode(optag, "session/request_permission") != 1
        || taelAllowOnceSvar(optag) != 1 || taelFaerdigEdit(optag) != 1
        || taelStopReason(optag, AcpProtokol::kEndTurn) != 1
        || taelMetode(optag, AcpProtokol::kFsReadTextFile) != 0
        || taelMetode(optag, AcpProtokol::kFsWriteTextFile) != 0)
        return false;
    QJsonObject permission = permissioner.first();
    QJsonObject response = allowSvar.first();
    if (response.value("id").toVariant() != permission.value("id").toVariant())
        return false;
    QString permissionSession = permission.value("params").toObject().value("sessionId").toString();
    QString permissionTool = permission.value("params").toObject().value("toolCall").toObject()
                             .value("toolCallId").toString();
    if (permissionSession.isEmpty() || permissionTool.isEmpty())
        return false;
    bool optionFundet = false;
    QJsonArray optioner = permission.value("params").toObject().value("options").toArray();
    for (int i = 0; i < optioner.size(); ++i) {
        QJsonObject option = optioner.at(i).toObject();
        if (option.value("optionId").toString() == "allow_once"
            && option.value("kind").toString() == "allow_once")
            optionFundet = true;
    }
    if (!optionFundet)
        return false;
    int initial = 0;
    int completed = 0;
    QString editId;
    for (int i = 0; i < tools.size(); ++i) {
        QJsonObject update = tools.at(i).update;
        QString id = update.value("toolCallId").toString();
        if (id.isEmpty() || update.value("kind").toString() != "edit"
            || tools.at(i).sessionId != permissionSession)
            return false;
        if (editId.isEmpty())
            editId = id;
        if (id != editId)
            return false;
        QString art = update.value("sessionUpdate").toString();
        QString status = update.value("status").toString();
        if (art == "tool_call") {
            ++initial;
            if (status != "in_progress")
                return false;
            QJsonObject raw = update.value("rawInput").toObject();
            if (raw.size() != 4 || !raw.contains("filePath") || !raw.contains("oldString")
                || !raw.contains("newString") || !raw.contains("replaceAll")
                || raw.value("filePath").toString() != "[SANERET]"
                || raw.value("oldString").toString() != "[SANERET]"
                || raw.value("newString").toString() != "[SANERET]"
                || raw.value("replaceAll").toBool())
                return false;
        } else if (status == "completed") {
            ++completed;
        }
    }
    return initial == 1 && completed == 1 && editId == permissionTool;
}

static bool terminalBevisOk(const QJsonObject& optag)
{
    QList<QJsonObject> permissioner;
    QList<QJsonObject> allowSvar;
    QList<ToolObserv> tools;
    QList<QJsonObject> prompts;
    samlBevis(optag, permissioner, allowSvar, tools, prompts);
    if (permissioner.size() != 2 || allowSvar.size() != 2 || prompts.size() != 1
        || taelMetode(optag, "session/request_permission") != 2
        || taelAllowOnceSvar(optag) != 2
        || taelStopReason(optag, AcpProtokol::kEndTurn) != 1
        || taelMetode(optag, AcpProtokol::kFsReadTextFile) != 0
        || taelMetode(optag, AcpProtokol::kFsWriteTextFile) != 0
        || taelTerminalMetoder(optag) != 0)
        return false;
    QString sessionId;
    QStringList initialIds;
    QStringList completedIds;
    QStringList permissionToolIds;
    for (int i = 0; i < tools.size(); ++i) {
        const QJsonObject update = tools.at(i).update;
        const QString id = update.value("toolCallId").toString();
        if (id.isEmpty())
            return false;
        if (sessionId.isEmpty())
            sessionId = tools.at(i).sessionId;
        if (sessionId.isEmpty() || tools.at(i).sessionId != sessionId)
            return false;
        const QString art = update.value("sessionUpdate").toString();
        if (art == "tool_call") {
            initialIds.append(id);
            if (initialIds.size() == 1) {
                const QJsonObject raw = update.value("rawInput").toObject();
                if (update.value("kind").toString() != "execute"
                    || update.value("status").toString() != "in_progress"
                    || raw.value("command").toString() != "[SANERET]")
                    return false;
            } else if (initialIds.size() == 2) {
                const QJsonObject raw = update.value("rawInput").toObject();
                if (update.value("kind").toString() != "read"
                    || update.value("status").toString() != "in_progress"
                    || raw.value("filePath").toString() != "[SANERET]"
                    || !raw.value("offset").isNull() || raw.value("limit").toInt() != 2000)
                    return false;
            } else {
                return false;
            }
        } else if (update.value("status").toString() == "completed") {
            completedIds.append(id);
        }
    }
    if (initialIds.size() != 2 || completedIds != initialIds
        || initialIds.at(0) == initialIds.at(1))
        return false;
    for (int i = 0; i < permissioner.size(); ++i) {
        const QJsonObject permission = permissioner.at(i);
        const QJsonObject params = permission.value("params").toObject();
        if (params.value("sessionId").toString() != sessionId
            || allowSvar.at(i).value("id").toVariant() != permission.value("id").toVariant())
            return false;
        const QString toolId = params.value("toolCall").toObject().value("toolCallId").toString();
        permissionToolIds.append(toolId);
        bool optionFundet = false;
        const QJsonArray optioner = params.value("options").toArray();
        for (int j = 0; j < optioner.size(); ++j) {
            const QJsonObject option = optioner.at(j).toObject();
            if (option.value("optionId").toString() == "allow_once"
                && option.value("kind").toString() == "allow_once")
                optionFundet = true;
        }
        if (!optionFundet)
            return false;
    }
    return permissionToolIds == initialIds
           && prompts.first().value("params").toObject().value("sessionId").toString() == sessionId;
}

class DialektSelfTest : public SelfTest
{
public:
    explicit DialektSelfTest(AcpClient* client) : SelfTest(client)
    {
        m_watchdogMs = 180000;
    }
};

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    QString argument = argc == 3 ? QString::fromLocal8Bit(argv[2]) : QString();
    bool kunGenoptagelse = argument == "--kun-genoptagelse";
    bool editModus = argument == "--selvtest-skaermbillede-med-edit";
    bool terminalModus = argument == "--selvtest-terminal";
    if (argc < 2 || argc > 3
        || (argc == 3 && !kunGenoptagelse && !editModus && !terminalModus)) {
        std::fprintf(stderr, "ACP_DIALEKT_FEJL: angiv absolut agentsti og eventuelt --kun-genoptagelse, --selvtest-skaermbillede-med-edit eller --selvtest-terminal\n");
        return 2;
    }
    QString agentSti = QFileInfo(QString::fromLocal8Bit(argv[1])).absoluteFilePath();
    QTemporaryDir arbejdsmappe;
    if (!arbejdsmappe.isValid()) {
        std::fprintf(stderr, "ACP_DIALEKT_FEJL: midlertidig arbejdsmappe kunne ikke oprettes\n");
        return 2;
    }
    if (!qgetenv("SKRYNJA_BEHOLD_EVIDENS").isEmpty()) {
        arbejdsmappe.setAutoRemove(false);
        std::fprintf(stdout, "ACP_EVIDENS_MAPPE=%s\n", qPrintable(arbejdsmappe.path()));
    }
    QDir::setCurrent(arbejdsmappe.path());

    AcpClient client;
    ConversationModel conversation(&client);
    ToolCallModel toolCalls(&client);
    PermissionModel permissions(&client);
    DiffModel diff(&client);
    ConfigurationModel configuration(&client);
    client.setConversationModel(&conversation);
    client.setToolCallModel(&toolCalls);
    client.setPermissionModel(&permissions);
    client.setDiffModel(&diff);
    client.setConfigurationModel(&configuration);
    client.setAgentsti(agentSti);
    client.clearStoredSessionForSelvtest();

    if (terminalModus) {
        const QString filSti = arbejdsmappe.path() + "/funktion25.txt";
        const QString optagSti = arbejdsmappe.path() + "/acp.json";
        DialektSelfTest selvtest(&client);
        selvtest.setTerminalModus(true);
        selvtest.setFilSti(filSti);
        selvtest.setOptagAcp(optagSti);
        QObject::connect(&selvtest, &SelfTest::finished, [&](int kode) {
            QFile verdictFil(selvtest.verdictPath());
            QJsonObject verdict;
            if (verdictFil.open(QIODevice::ReadOnly))
                verdict = QJsonDocument::fromJson(verdictFil.readAll()).object();
            QFile optagFil(optagSti);
            QJsonObject optag;
            if (optagFil.open(QIODevice::ReadOnly))
                optag = QJsonDocument::fromJson(optagFil.readAll()).object();
            QFile fil(filSti);
            QString filIndhold;
            if (fil.open(QIODevice::ReadOnly))
                filIndhold = QString::fromUtf8(fil.readAll());
            const bool bevis = verdict.value("resultat").toString() == "pass"
                               && verdict.value("terminal_completed").toBool()
                               && verdict.value("read_file_completed").toBool()
                               && verdict.value("fil_laest").toBool()
                               && !verdict.value("output_foer_tilladelse").toBool()
                               && !verdict.value("terminal_capability_annonceret").toBool()
                               && !verdict.value("klient_fs_skrivning").toBool()
                               && verdict.value("tilladelser").toArray().size() == 2
                               && verdict.value("round_ended").toBool()
                               && verdict.value("stopReason").toString() == AcpProtokol::kEndTurn
                               && verdict.value("selvtest_exitkode").toInt() == 0
                               && filIndhold == QString("funktion 25 OK\n")
                               && terminalBevisOk(optag);
            if (kode == 0 && bevis) {
                std::fprintf(stdout, "ACP_DIALEKT_TERMINAL_READ_ONLY_OK\n");
                app.exit(0);
                return;
            }
            QString aarsag = verdict.value("årsag").toString();
            if (aarsag.isEmpty())
                aarsag = QString("selvtest eller strukturelt read-only-bevis fejlede med kode %1").arg(kode);
            const QJsonArray konfiguration = verdict.value("konfiguration").toArray();
            for (int i = 0; i < konfiguration.size(); ++i)
                aarsag += " | konfiguration: " + konfiguration.at(i).toString();
            const QString respons = verdict.value("agent_respons").toString().trimmed();
            if (!respons.isEmpty())
                aarsag += " | agentrespons: " + respons;
            std::fprintf(stderr, "ACP_DIALEKT_FEJL: %s\n", qPrintable(renset(aarsag)));
            app.exit(kode == 0 ? 1 : kode);
        });
        QObject::connect(client.agentProcess()->process(), &QProcess::readyReadStandardError, [&]() {
            client.agentProcess()->process()->readAllStandardError();
        });
        const QString prompt = SelfTest::funktion25Prompt(filSti);
        QTimer::singleShot(0, [&]() {
            selvtest.start(prompt, arbejdsmappe.path() + "/verdict.json");
        });
        return app.exec();
    }

    if (editModus) {
        QByteArray png = QByteArray::fromBase64(
            "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR4nGNQcEj4DwADBAHAgChw2gAAAABJRU5ErkJggg==");
        QString filSti = arbejdsmappe.path() + "/funktion24.txt";
        QString optagSti = arbejdsmappe.path() + "/acp.json";
        DialektSelfTest selvtest(&client);
        selvtest.setSkaermbilledeModus(true);
        selvtest.setBilledeSti(arbejdsmappe.path() + "/skaermbillede.png");
        selvtest.setFilSti(filSti);
        selvtest.setOptagAcp(optagSti);
        QObject::connect(&selvtest, &SelfTest::skaermbilledeAfterspurgt, [&]() {
            selvtest.setSkaermbillede(png);
        });
        QObject::connect(&selvtest, &SelfTest::finished, [&](int kode) {
            QFile verdictFil(selvtest.verdictPath());
            QJsonObject verdict;
            if (verdictFil.open(QIODevice::ReadOnly))
                verdict = QJsonDocument::fromJson(verdictFil.readAll()).object();
            QFile optagFil(optagSti);
            QJsonObject optag;
            if (optagFil.open(QIODevice::ReadOnly))
                optag = QJsonDocument::fromJson(optagFil.readAll()).object();
            QFile fil(filSti);
            QString filIndhold;
            if (fil.open(QIODevice::ReadOnly))
                filIndhold = QString::fromUtf8(fil.readAll());
            bool bevis = verdict.value("resultat").toString() == "pass"
                         && verdict.value("builtin_edit_modus").toBool()
                         && verdict.value("builtin_edit_skrivning").toBool()
                         && verdict.value("edit_completed").toBool()
                         && !verdict.value("fil_aendret_foer_tilladelse").toBool()
                         && verdict.value("fil_skrevet").toBool()
                         && verdict.value("round_ended").toBool()
                         && verdict.value("stopReason").toString() == AcpProtokol::kEndTurn
                         && verdict.value("selvtest_exitkode").toInt() == 0
                         && filIndhold.trimmed() == "funktion 24 OK"
                         && editBevisOk(optag);
            if (kode == 0 && bevis) {
                std::fprintf(stdout, "ACP_DIALEKT_SKAERMBILLEDE_EDIT_OK\n");
                app.exit(0);
                return;
            }
            QString aarsag = verdict.value("årsag").toString();
            if (aarsag.isEmpty())
                aarsag = QString("selvtest eller strukturelt edit-bevis fejlede med kode %1").arg(kode);
            QJsonArray konfiguration = verdict.value("konfiguration").toArray();
            for (int i = 0; i < konfiguration.size(); ++i)
                aarsag += " | konfiguration: " + konfiguration.at(i).toString();
            QString respons = verdict.value("agent_respons").toString().trimmed();
            if (!respons.isEmpty())
                aarsag += " | agentrespons: " + respons;
            std::fprintf(stderr, "ACP_DIALEKT_FEJL: %s\n", qPrintable(renset(aarsag)));
            app.exit(kode == 0 ? 1 : kode);
        });
        QObject::connect(client.agentProcess()->process(), &QProcess::readyReadStandardError, [&]() {
            client.agentProcess()->process()->readAllStandardError();
        });
        QString prompt = SelfTest::funktion24Prompt(filSti);
        QTimer::singleShot(0, [&]() {
            selvtest.start(prompt, arbejdsmappe.path() + "/verdict.json");
        });
        return app.exec();
    }

    AcpProtokol* protokol = client.findChild<AcpProtokol*>();
    AcpFrameReader* reader = client.findChild<AcpFrameReader*>();
    if (!protokol || !reader) {
        std::fprintf(stderr, "ACP_DIALEKT_FEJL: appens ACP-klasser kunne ikke findes\n");
        return 2;
    }

    bool faerdig = false;
    bool promptSendt = false;
    bool loadSendt = false;
    QTimer watchdog;
    watchdog.setSingleShot(true);
    auto fejl = [&](const QString& besked) {
        if (faerdig)
            return;
        faerdig = true;
        watchdog.stop();
        std::fprintf(stderr, "ACP_DIALEKT_FEJL: %s\n", qPrintable(renset(besked)));
        client.stopAgent();
        app.exit(1);
    };

    QObject::connect(&watchdog, &QTimer::timeout, [&]() {
        fejl(kunGenoptagelse ? "watchdog udløst før session/load-svar" : "watchdog udløst før prompt-svar med stopReason");
    });
    QObject::connect(reader, &AcpFrameReader::lineDropped, [&](const QByteArray&, const QString& reason) {
        fejl("AcpFrameReader kasserede en ramme: " + reason);
    });
    QObject::connect(client.agentProcess()->process(), &QProcess::readyReadStandardError, [&]() {
        client.agentProcess()->process()->readAllStandardError();
    });
    QObject::connect(&client, &AcpClient::agentError, [&](const QString& besked) {
        fejl("agentfejl: " + besked);
    });
    QObject::connect(&client, &AcpClient::agentDied, [&](int kode) {
        if (!faerdig)
            fejl(QString("agenten afsluttede med kode %1").arg(kode));
    });
    QObject::connect(&client, &AcpClient::agentReady, [&]() {
        client.sendSessionNew(arbejdsmappe.path());
    });
    QObject::connect(&client, &AcpClient::sessionCreated, [&](const QString&) {
        if (kunGenoptagelse) {
            if (!loadSendt) {
                loadSendt = true;
                client.startSession();
                return;
            }
            if (!client.hadRestoredHistory()) {
                fejl("session/load faldt tilbage til session/new");
                return;
            }
            faerdig = true;
            watchdog.stop();
            std::fprintf(stdout, "ACP_GENOPTAGELSE_OK session/load=OK\n");
            client.stopAgent();
            app.exit(0);
            return;
        }
        client.setConfigOption("mode", QString("ask"));
    });
    QObject::connect(&client, &AcpClient::configOptionResponded, [&](const QJsonObject& result) {
        if (promptSendt || faerdig)
            return;
        bool modeBekraeftet = false;
        QJsonArray options = result.value("configOptions").toArray();
        for (int i = 0; i < options.size(); ++i) {
            QJsonObject option = options.at(i).toObject();
            if (option.value("id").toString() == "mode"
                && option.value("currentValue").toString() == "ask")
                modeBekraeftet = true;
        }
        if (!modeBekraeftet) {
            fejl("session/set_config_option bekræftede ikke mode=ask");
            return;
        }
        promptSendt = true;
        client.sendSessionPrompt("Svar kun med ACP_OK. Brug ingen værktøjer.");
    });
    QObject::connect(&client, &AcpClient::permissionRequested, [&]() {
        client.declinePermission();
        fejl("den faste prompt udløste uventet en tilladelsesanmodning");
    });
    QObject::connect(protokol, &AcpProtokol::promptResponded, [&](const QString& stopReason) {
        if (faerdig)
            return;
        if (stopReason != AcpProtokol::kEndTurn) {
            fejl("uventet stopReason: " + stopReason);
            return;
        }
        faerdig = true;
        watchdog.stop();
        std::fprintf(stdout, "ACP_DIALEKT_OK stopReason=%s\n", qPrintable(stopReason));
        client.stopAgent();
        app.exit(0);
    });

    watchdog.start(180000);
    if (!client.startAgent()) {
        std::fprintf(stderr, "ACP_DIALEKT_FEJL: %s\n", qPrintable(renset(client.lastError())));
        return 1;
    }
    return app.exec();
}
