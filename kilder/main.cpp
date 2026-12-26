#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QQmlContext>
#include <QQuickView>
#include <QScopedPointer>
#include <QStandardPaths>
#include <QStringList>
#include <QUrl>

#include <sailfishapp.h>

#include "acpclient.h"
#include "diffmodel.h"
#include "configurationmodel.h"
#include "logfile.h"
#include "selftest.h"
#include "conversationmodel.h"
#include "permissionmodel.h"
#include "toolcallmodel.h"

static void injectModels(AcpClient& client, ConversationModel* samtale, ToolCallModel* vaerktoejskald,
                         PermissionModel* tilladelse, DiffModel* diff, ConfigurationModel* konfiguration)
{
    client.setConversationModel(samtale);
    client.setToolCallModel(vaerktoejskald);
    client.setPermissionModel(tilladelse);
    client.setDiffModel(diff);
    client.setConfigurationModel(konfiguration);
}

int main(int argc, char *argv[])
{
    bool selfTest = false;
    bool skaermbilledeTest = false;
    bool terminalTest = false;
    bool optagAcp = false;
    for (int i = 1; i < argc; ++i) {
        if (QByteArray(argv[i]) == "--selvtest")
            selfTest = true;
        if (QByteArray(argv[i]) == "--selvtest-terminal") {
            selfTest = true;
            terminalTest = true;
        }
        if (QByteArray(argv[i]) == "--selvtest-skaermbillede-med-edit"
            || QByteArray(argv[i]) == "--selvtest-skaermbillede") {
            selfTest = true;
            skaermbilledeTest = true;
        }
        if (QByteArray(argv[i]) == "--optag-acp")
            optagAcp = true;
        if (QByteArray(argv[i]) == "--diagnose")
            LogFile::setDiagnose(true);
    }
    if (terminalTest && skaermbilledeTest) {
        qWarning("--selvtest-terminal kan ikke kombineres med skærmbilledselvtest");
        return 2;
    }
    if (optagAcp && !selfTest) {
        qWarning("--optag-acp kræver --selvtest");
        return 2;
    }
    if (selfTest && !skaermbilledeTest) {
        QCoreApplication app(argc, argv);
        QCoreApplication::setOrganizationName("harbour");
        QCoreApplication::setApplicationName("harbour-skrynja-2");
        LogFile::instance()->writeLine("selfTest");
        ConversationModel samtale;
        ToolCallModel vaerktoejskald;
        PermissionModel tilladelse;
        DiffModel diff;
        ConfigurationModel konfiguration;
        AcpClient client;
        injectModels(client, &samtale, &vaerktoejskald, &tilladelse, &diff, &konfiguration);
        QString base = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        if (base.isEmpty())
            base = QDir::tempPath();
        QString verdictPath = terminalTest ? base + "/funktion25-verdict.json"
                                           : base + "/selvtest-verdict.json";
        SelfTest selfTest(&client);
        QString prompt = "selvtest: skriv filen selvtest.txt i hjemmemappen ved at køre en shell-kommando, og afslut runden";
        if (terminalTest) {
            const QString filSti = QDir::homePath() + "/funktion25-readonly.txt";
            selfTest.setTerminalModus(true);
            selfTest.setFilSti(filSti);
            prompt = SelfTest::funktion25Prompt(filSti);
        }
        if (optagAcp)
            selfTest.setOptagAcp(terminalTest ? base + "/funktion25-acp.json"
                                              : base + "/acp_enhedsoptagelse.json");
        QObject::connect(&selfTest, &SelfTest::finished, &app, [](int kode) {
            QCoreApplication::exit(kode);
        });
        selfTest.start(prompt, verdictPath);
        return app.exec();
    }

    QScopedPointer<QGuiApplication> app(SailfishApp::application(argc, argv));
    QCoreApplication::setOrganizationName("harbour");
    QCoreApplication::setApplicationName("harbour-skrynja-2");

    LogFile::instance()->writeLine("start");

    ConversationModel samtale;
    ToolCallModel vaerktoejskald;
    PermissionModel tilladelse;
    DiffModel diff;
    ConfigurationModel konfiguration;
    AcpClient client;
    injectModels(client, &samtale, &vaerktoejskald, &tilladelse, &diff, &konfiguration);

    QString qmlFil = skaermbilledeTest ? QString("Funktion24Selvtest.qml")
                                       : QString("harbour-skrynja-2.qml");
    QString qmlPath = QCoreApplication::applicationDirPath()
                     + "/../share/harbour-skrynja-2/qml/" + qmlFil;
    if (!QFileInfo::exists(qmlPath))
        qmlPath = QCoreApplication::applicationDirPath() + "/qml/" + qmlFil;
    if (!QFileInfo::exists(qmlPath))
        qmlPath = "qml/" + qmlFil;

    if (!QFileInfo::exists(qmlPath)) {
        qWarning("QML-fil ikke fundet: %s", qPrintable(qmlPath));
        LogFile::instance()->writeLine("fejl: QML-fil mangler: " + qmlPath);
        return 2;
    }

    QScopedPointer<QQuickView> view(SailfishApp::createView());
    view->rootContext()->setContextProperty("acp", &client);
    view->setSource(QUrl::fromLocalFile(qmlPath));
    if (view->status() == QQuickView::Error) {
        qWarning("QML kunne ikke indlæses: %s", qPrintable(qmlPath));
        LogFile::instance()->writeLine("fejl: QML kunne ikke indlæses: " + qmlPath);
        return 1;
    }
    if (skaermbilledeTest) {
        QString base = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        if (base.isEmpty())
            base = QDir::tempPath();
        QString billedeSti = "/tmp/skrynja-2-skaermbillede.png";
        SelfTest selvtest(&client);
        selvtest.setSkaermbilledeModus(true);
        selvtest.setBilledeSti(billedeSti);
        if (optagAcp)
            selvtest.setOptagAcp(base + "/funktion24-acp.json");
        QQuickView* vindue = view.data();
        SelfTest* test = &selvtest;
        QObject::connect(&selvtest, &SelfTest::skaermbilledeAfterspurgt, app.data(),
                         [vindue, test, billedeSti]() {
                             QByteArray png;
                             QImage billede = vindue->grabWindow();
                             if (!billede.isNull() && billede.save(billedeSti, "PNG")) {
                                 QFile fil(billedeSti);
                                 if (fil.open(QIODevice::ReadOnly))
                                     png = fil.readAll();
                             }
                             test->setSkaermbillede(png);
                         });
        QObject::connect(&selvtest, &SelfTest::finished, app.data(), [](int kode) {
            QCoreApplication::exit(kode);
        });
        view->showFullScreen();
        selvtest.start(SelfTest::funktion24Prompt("/home/defaultuser/funktion24.txt"),
                       base + "/funktion24-verdict.json");
        return app->exec();
    }
    QObject::connect(&client, &AcpClient::agentReady, &client, &AcpClient::startSession);
    QObject::connect(&client, &AcpClient::terminalPolicyViolation, &client,
                     [&client](const QString& reason) {
                         LogFile::instance()->writeLine("terminalpolitik: " + reason);
                         client.stopAgent();
                     });
    if (!client.startAgent()) {
        qWarning("agent kunne ikke startes: %s", qPrintable(client.lastError()));
        LogFile::instance()->writeLine("fejl: startAgent fejlede: " + client.lastError());
        return 3;
    }
    view->showFullScreen();
    return app->exec();
}
