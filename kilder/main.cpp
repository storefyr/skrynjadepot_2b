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
    bool optagAcp = false;
    for (int i = 1; i < argc; ++i) {
        if (QByteArray(argv[i]) == "--selvtest")
            selfTest = true;
        if (QByteArray(argv[i]) == "--selvtest-skaermbillede") {
            selfTest = true;
            skaermbilledeTest = true;
        }
        if (QByteArray(argv[i]) == "--optag-acp")
            optagAcp = true;
        if (QByteArray(argv[i]) == "--diagnose")
            LogFile::setDiagnose(true);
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
        QString verdictPath = base + "/selvtest-verdict.json";
        SelfTest selfTest(&client);
        if (optagAcp)
            selfTest.setOptagAcp(base + "/acp_enhedsoptagelse.json");
        QObject::connect(&selfTest, &SelfTest::finished, &app, [](int kode) {
            QCoreApplication::exit(kode);
        });
        selfTest.start("selvtest: skriv filen selvtest.txt i hjemmemappen ved at køre en shell-kommando, og afslut runden", verdictPath);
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
        selvtest.start("Funktion 24: Beskriv kort vedlagte syntetiske skærmbillede. Annoncér derefter filesystem/write med kind edit for '/home/defaultuser/funktion24.txt' og indholdet 'funktion 24 OK'. Afvent session/request_permission, og fortsæt først efter allow_once med fs/write_text_file til samme sti og indhold. Verificér højst én gang med filesystem/read og fs/read_text_file. Brug ikke indbyggede filværktøjer eller terminal. Afslut runden med end_turn.",
                       base + "/funktion24-verdict.json");
        return app->exec();
    }
    QObject::connect(&client, &AcpClient::agentReady, &client, &AcpClient::startSession);
    if (!client.startAgent()) {
        qWarning("agent kunne ikke startes: %s", qPrintable(client.lastError()));
        LogFile::instance()->writeLine("fejl: startAgent fejlede: " + client.lastError());
        return 3;
    }
    view->showFullScreen();
    return app->exec();
}
