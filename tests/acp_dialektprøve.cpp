#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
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
#include "selftest.h"
#include "toolcallmodel.h"

static QString renset(QString tekst)
{
    tekst.replace(QRegExp("ghp_[A-Za-z0-9]{20,}"), "[FILTRERET]");
    tekst.replace(QRegExp("gho_[A-Za-z0-9]{20,}"), "[FILTRERET]");
    tekst.replace(QRegExp("sk-[A-Za-z0-9]{20,}"), "[FILTRERET]");
    tekst.replace(QRegExp("Bearer\\s+[A-Za-z0-9._-]+"), "Bearer [FILTRERET]");
    return tekst.left(600);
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
    bool klientfilModus = argument == "--selvtest-skaermbillede-med-klientfiladgang";
    if (argc < 2 || argc > 3 || (argc == 3 && !kunGenoptagelse && !klientfilModus)) {
        std::fprintf(stderr, "ACP_DIALEKT_FEJL: angiv absolut agentsti og eventuelt --kun-genoptagelse eller --selvtest-skaermbillede-med-klientfiladgang\n");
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

    if (klientfilModus) {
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
            QByteArray optagData;
            if (optagFil.open(QIODevice::ReadOnly))
                optagData = optagFil.readAll();
            bool bevis = verdict.value("klient_fs_skrivning").toBool()
                         && optagData.contains("session/request_permission")
                         && optagData.contains("fs/write_text_file");
            if (kode == 0 && bevis) {
                std::fprintf(stdout, "ACP_DIALEKT_SKAERMBILLEDE_KLIENTFIL_OK\n");
                app.exit(0);
                return;
            }
            QString aarsag = verdict.value("årsag").toString();
            if (aarsag.isEmpty())
                aarsag = QString("selvtest eller klientfil-bevis fejlede med kode %1").arg(kode);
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
        if (stopReason != "end_turn") {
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
