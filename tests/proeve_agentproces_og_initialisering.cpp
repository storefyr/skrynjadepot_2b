#include <QtTest/QtTest>
#include <QDir>
#include <QElapsedTimer>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcessEnvironment>
#include <QSettings>

#include "acpclient.h"
#include "agentprocess.h"
#include "testregistrering.h"

class TestAgentprocesOgInitialisering : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void standard_agentsti_er_vibe_acp();
    void initialize_payload_protocolversion_1();
    void initialize_payload_fs_tilladt_terminal_spaerret();
    void initialize_svar_parses_og_giver_config_options();
    void startfejl_giver_lastError_uden_haeng();
    void procesmiljoe_begraenser_kun_naar_filter_saettes();
    void terminal_policy_miljoe_tvinger_read_only_kald_til_ask();
};

REGISTER_TEST(TestAgentprocesOgInitialisering)

void TestAgentprocesOgInitialisering::initTestCase()
{
    opretTestSettingsSti("/skrynja-tst-settings-agent");
}

void TestAgentprocesOgInitialisering::standard_agentsti_er_vibe_acp()
{
    QCOMPARE(testStandardAgentsti(), QString("/home/defaultuser/.local/bin/vibe-acp"));
}

void TestAgentprocesOgInitialisering::initialize_payload_protocolversion_1()
{
    TestClient client;
    injectTestModels(&client, this);
    client.setTestMode(true);
    client.sendInitialize();
    QJsonObject obj = QJsonDocument::fromJson(client.lastSentForTest()).object();
    QCOMPARE(obj.value("method").toString(), QString("initialize"));
    QCOMPARE(obj.value("params").toObject().value("protocolVersion").toInt(), 1);
}

void TestAgentprocesOgInitialisering::initialize_payload_fs_tilladt_terminal_spaerret()
{
    TestClient client;
    injectTestModels(&client, this);
    QJsonObject cap = testInitializeParams(client).value("clientCapabilities").toObject();
    QCOMPARE(cap.value("fs").toObject().value("available").toBool(), true);
    QVERIFY(!cap.contains("terminal"));
}

void TestAgentprocesOgInitialisering::initialize_svar_parses_og_giver_config_options()
{
    TestClient client;
    injectTestModels(&client, this);
    client.setTestMode(true);
    QSignalSpy klar(&client, SIGNAL(agentReady()));
    client.sendInitialize();
    qint64 id = testIdOf(client.lastSentForTest());
    QJsonObject result;
    result.insert("protocolVersion", 1);
    QJsonArray options;
    QJsonObject opt;
    opt.insert("configId", "model");
    opt.insert("name", "Model");
    opt.insert("value", "vibe-large");
    options.append(opt);
    result.insert("configOptions", options);
    QJsonObject response;
    response.insert("jsonrpc", "2.0");
    response.insert("id", QJsonValue(id));
    response.insert("result", result);
    client.feedBytesForTest(QJsonDocument(response).toJson(QJsonDocument::Compact) + "\n");
    QCOMPARE(klar.count(), 1);
    QCOMPARE(client.configOptions().size(), 1);
    QCOMPARE(client.configOptions().at(0).toMap().value("configId").toString(), QString("model"));
}

void TestAgentprocesOgInitialisering::startfejl_giver_lastError_uden_haeng()
{
    AgentProcess process;
    process.setAgentPath("/definitivt/ikke/eksisterende-agent");
    QElapsedTimer ur;
    ur.start();
    QVERIFY(!process.start());
    QVERIFY(ur.elapsed() < 2000);
    QVERIFY(!process.lastError().isEmpty());
    QVERIFY(!process.isRunning());

    AcpClient client;
    client.agentProcess()->setAgentPath("/definitivt/ikke/eksisterende-agent");
    QVERIFY(!client.startAgent());
    QVERIFY(!client.lastError().isEmpty());
}

class MiljoeBevarelse
{
public:
    MiljoeBevarelse()
    {
        const QStringList navne = QStringList() << "VIBE_ENABLED_TOOLS"
                                                << "VIBE_ENABLE_MCP"
                                                << "VIBE_ENABLE_CONNECTORS"
                                                << "VIBE_TOOLS__BASH__PERMISSION"
                                                << "VIBE_TOOLS__BASH__ALLOWLIST"
                                                << "VIBE_TOOLS__BASH__ALLOWLIST_EXTRA"
                                                << "VIBE_TOOLS__READ_FILE__PERMISSION"
                                                << "VIBE_TOOLS__READ_FILE__ALLOWLIST"
                                                << "VIBE_TOOLS__READ_FILE__ALLOWLIST_EXTRA"
                                                << "GIT_PAGER"
                                                << "PAGER"
                                                << "GIT_TERMINAL_PROMPT"
                                                << "GH_PROMPT_DISABLED";
        for (int i = 0; i < navne.size(); ++i) {
            const QString& navn = navne.at(i);
            const QByteArray kode = navn.toLatin1();
            m_navne.append(navn);
            m_havde.insert(navn, qEnvironmentVariableIsSet(kode.constData()));
            m_vaerdier.insert(navn, qgetenv(kode.constData()));
            qunsetenv(kode.constData());
        }
    }
    ~MiljoeBevarelse()
    {
        for (int i = 0; i < m_navne.size(); ++i) {
            const QString& navn = m_navne.at(i);
            const QByteArray kode = navn.toLatin1();
            if (m_havde.value(navn))
                qputenv(kode.constData(), m_vaerdier.value(navn));
            else
                qunsetenv(kode.constData());
        }
    }
private:
    QStringList m_navne;
    QHash<QString, bool> m_havde;
    QHash<QString, QByteArray> m_vaerdier;
};

void TestAgentprocesOgInitialisering::procesmiljoe_begraenser_kun_naar_filter_saettes()
{
    MiljoeBevarelse bevarelse;
    AgentProcess standard("/bin/sh", QStringList() << "-c" << "sleep 1");
    QVERIFY(standard.start());
    QVERIFY(!standard.process()->processEnvironment().contains("VIBE_ENABLED_TOOLS"));
    QVERIFY(!standard.process()->processEnvironment().contains("VIBE_ENABLE_MCP"));
    QVERIFY(!standard.process()->processEnvironment().contains("VIBE_ENABLE_CONNECTORS"));
    QVERIFY(standard.stopAgent());

    AgentProcess filtreret("/bin/sh", QStringList() << "-c" << "sleep 1");
    filtreret.setAktiveredeVaerktoejer(QStringList() << "edit" << "file_system.edit");
    QVERIFY(filtreret.start());
    QCOMPARE(filtreret.process()->processEnvironment().value("VIBE_ENABLED_TOOLS"),
             QString("[\"edit\",\"file_system.edit\"]"));
    QCOMPARE(filtreret.process()->processEnvironment().value("VIBE_ENABLE_MCP"), QString("false"));
    QCOMPARE(filtreret.process()->processEnvironment().value("VIBE_ENABLE_CONNECTORS"), QString("false"));
    QVERIFY(filtreret.stopAgent());
}

void TestAgentprocesOgInitialisering::terminal_policy_miljoe_tvinger_read_only_kald_til_ask()
{
    MiljoeBevarelse bevarelse;
    AgentProcess process("/bin/sh", QStringList() << "-c" << "sleep 1");
    process.setAktiveredeVaerktoejer(QStringList() << "bash" << "read_file");
    QVERIFY(process.start());
    const QProcessEnvironment miljoe = process.process()->processEnvironment();
    QVERIFY(process.stopAgent());
    QCOMPARE(miljoe.value("VIBE_ENABLED_TOOLS"), QString("[\"bash\",\"read_file\"]"));
    QCOMPARE(miljoe.value("VIBE_TOOLS__BASH__PERMISSION"), QString("\"ask\""));
    QCOMPARE(miljoe.value("VIBE_TOOLS__BASH__ALLOWLIST"), QString("[]"));
    QCOMPARE(miljoe.value("VIBE_TOOLS__BASH__ALLOWLIST_EXTRA"), QString("[]"));
    QCOMPARE(miljoe.value("VIBE_TOOLS__READ_FILE__PERMISSION"), QString("\"ask\""));
    QCOMPARE(miljoe.value("VIBE_TOOLS__READ_FILE__ALLOWLIST"), QString("[]"));
    QCOMPARE(miljoe.value("VIBE_TOOLS__READ_FILE__ALLOWLIST_EXTRA"), QString("[]"));
    QCOMPARE(miljoe.value("GIT_PAGER"), QString("cat"));
    QCOMPARE(miljoe.value("PAGER"), QString("cat"));
    QCOMPARE(miljoe.value("GIT_TERMINAL_PROMPT"), QString("0"));
    QCOMPARE(miljoe.value("GH_PROMPT_DISABLED"), QString("1"));
}

#include "proeve_agentproces_og_initialisering.moc"
