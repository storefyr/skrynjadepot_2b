#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QProcess>
#include <QRegExp>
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
#include "permissionmodel.h"
#include "toolcallmodel.h"

static QString renset(QString tekst)
{
    tekst.replace(QRegExp("ghp_[A-Za-z0-9]{20,}"), "[FILTRERET]");
    tekst.replace(QRegExp("gho_[A-Za-z0-9]{20,}"), "[FILTRERET]");
    tekst.replace(QRegExp("sk-[A-Za-z0-9]{20,}"), "[FILTRERET]");
    tekst.replace(QRegExp("Bearer\\s+[A-Za-z0-9._-]+"), "Bearer [FILTRERET]");
    return tekst.left(600);
}

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    bool kunGenoptagelse = argc == 3 && QString::fromLocal8Bit(argv[2]) == "--kun-genoptagelse";
    if ((argc != 2 && !kunGenoptagelse) || argc > 3) {
        std::fprintf(stderr, "ACP_DIALEKT_FEJL: angiv absolut agentsti og eventuelt --kun-genoptagelse\n");
        return 2;
    }
    QString agentSti = QFileInfo(QString::fromLocal8Bit(argv[1])).absoluteFilePath();
    QTemporaryDir arbejdsmappe;
    if (!arbejdsmappe.isValid()) {
        std::fprintf(stderr, "ACP_DIALEKT_FEJL: midlertidig arbejdsmappe kunne ikke oprettes\n");
        return 2;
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

    AcpProtokol* protokol = client.findChild<AcpProtokol*>();
    AcpFrameReader* reader = client.findChild<AcpFrameReader*>();
    if (!protokol || !reader) {
        std::fprintf(stderr, "ACP_DIALEKT_FEJL: appens ACP-klasser kunne ikke findes\n");
        return 2;
    }

    bool færdig = false;
    bool promptSendt = false;
    bool loadSendt = false;
    QTimer watchdog;
    watchdog.setSingleShot(true);
    auto fejl = [&](const QString& besked) {
        if (færdig)
            return;
        færdig = true;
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
        if (!færdig)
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
            færdig = true;
            watchdog.stop();
            std::fprintf(stdout, "ACP_GENOPTAGELSE_OK session/load=OK\n");
            client.stopAgent();
            app.exit(0);
            return;
        }
        client.setConfigOption("mode", QString("ask"));
    });
    QObject::connect(&client, &AcpClient::configOptionResponded, [&](const QJsonObject& result) {
        if (promptSendt || færdig)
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
        if (færdig)
            return;
        if (stopReason != "end_turn") {
            fejl("uventet stopReason: " + stopReason);
            return;
        }
        færdig = true;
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
