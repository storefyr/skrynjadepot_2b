#include <QtTest/QtTest>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QSettings>
#include <QCryptographicHash>

#include "acpclient.h"
#include "acpoptagelse.h"
#include "conversationmodel.h"
#include "selftest.h"
#include "testregistrering.h"

class TestPromptOgSvar : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void session_new_payload_cwd();
    void prompt_payload_content_blokke();
    void chunk_akkumuleres_til_lastText();
    void svar_korreleres_paa_request_id();
    void end_turn_afslutter_runde();
    void messageSent_kun_ved_faktisk_skrevet();
    void skaermbillede_sendes_som_billedblok_i_session_prompt();
    void gui_starter_session_naar_agent_er_klar();
    void klient_filadgang_annonceres_kun_i_skaermbillede_selvtest();
    void skaermbillede_selvtest_sender_png_og_maler_kaeden();
    void skaermbillede_selvtest_afviser_terminal();
    void skaermbillede_selvtest_afviser_indbygget_filvaerktoej();
    void skaermbillede_selvtest_afviser_uventet_fs_sti();
    void skaermbillede_optagelse_sanererer_camelcase_og_indhold();
    void skaermbillede_selvtest_afviser_forkert_fil();
    void skaermbillede_selvtest_afviser_allow_always();
    void skaermbillede_selvtest_afviser_manglende_tooldetaljer();
    void skaermbillede_selvtest_afviser_ekstra_tilladelse();
    void skaermbillede_selvtest_kraever_png();
    void funktion24_enhedsautomatisering_koerer_isolerede_proever();
    void clientCapabilities_fs_tilladt_terminal_spaerret_indtil_funktion_25();
private:
};

REGISTER_TEST(TestPromptOgSvar)

void TestPromptOgSvar::initTestCase()
{
    opretTestSettingsSti("/skrynja-tst-settings-prompt");
}

void TestPromptOgSvar::session_new_payload_cwd()
{
    TestClient client;
    injectTestModels(&client, this);
    client.setTestMode(true);
    client.sendSessionNew("/tmp/arbejde");
    QJsonObject o = testJsonObj(client.lastSentForTest());
    QCOMPARE(o.value("method").toString(), QString("session/new"));
    QCOMPARE(o.value("params").toObject().value("cwd").toString(), QString("/tmp/arbejde"));
}

void TestPromptOgSvar::prompt_payload_content_blokke()
{
    TestClient client;
    injectTestModels(&client, this);
    client.setTestMode(true);
    client.sendSessionNew("/tmp");
    qint64 id = testIdOf(client.lastSentForTest());
    QJsonObject result;
    result.insert("sessionId", "sess-42");
    client.feedBytesForTest(testResponseJson(id, result) + "\n");
    QCOMPARE(client.sessionId(), QString("sess-42"));

    client.sendSessionPrompt("Hej agent");
    QJsonObject o = testJsonObj(client.lastSentForTest());
    QCOMPARE(o.value("method").toString(), QString("session/prompt"));
    QJsonObject params = o.value("params").toObject();
    QCOMPARE(params.value("sessionId").toString(), QString("sess-42"));
    QJsonArray prompt = params.value("prompt").toArray();
    QCOMPARE(prompt.size(), 1);
    QCOMPARE(prompt.at(0).toObject().value("type").toString(), QString("text"));
    QCOMPARE(prompt.at(0).toObject().value("text").toString(), QString("Hej agent"));
}

void TestPromptOgSvar::chunk_akkumuleres_til_lastText()
{
    TestClient client;
    injectTestModels(&client, this);
    client.setTestMode(true);
    client.feedBytesForTest(testReadFixture("fixture_prompt_svar.ndjson"));
    QCOMPARE(client.conversationModel()->lastText(), QString("Hej verden"));
}

void TestPromptOgSvar::svar_korreleres_paa_request_id()
{
    TestClient client;
    injectTestModels(&client, this);
    client.setTestMode(true);
    client.sendSessionNew("/tmp");
    qint64 id = testIdOf(client.lastSentForTest());
    QJsonObject result;
    result.insert("sessionId", "s1");
    client.feedBytesForTest(testResponseJson(id, result) + "\n");

    client.sendSessionPrompt("test");
    qint64 pid = testIdOf(client.lastSentForTest());
    QVERIFY(client.stopReason().isEmpty());
    QSignalSpy afsluttet(&client, SIGNAL(roundFinished()));
    QJsonObject stop;
    stop.insert("stopReason", "end_turn");
    client.feedBytesForTest(testResponseJson(pid, stop) + "\n");
    QCOMPARE(client.stopReason(), QString("end_turn"));
    QCOMPARE(afsluttet.count(), 1);

    QJsonObject ukendt;
    ukendt.insert("stopReason", "cancelled");
    client.feedBytesForTest(testResponseJson(9999, ukendt) + "\n");
    QCOMPARE(client.stopReason(), QString("end_turn"));
}

void TestPromptOgSvar::end_turn_afslutter_runde()
{
    TestClient client;
    injectTestModels(&client, this);
    client.setTestMode(true);
    QSignalSpy afsluttet(&client, SIGNAL(roundFinished()));
    client.sendSessionNew("/tmp");
    qint64 id = testIdOf(client.lastSentForTest());
    QJsonObject result;
    result.insert("sessionId", "s1");
    client.feedBytesForTest(testResponseJson(id, result) + "\n");

    client.sendSessionPrompt("hej");
    QCOMPARE(client.conversationModel()->round(), 1);
    QCOMPARE(client.conversationModel()->status(), QString("kører"));

    client.feedBytesForTest("{\"jsonrpc\":\"2.0\",\"method\":\"end_turn\",\"params\":{\"sessionId\":\"s1\"}}\n");
    QCOMPARE(afsluttet.count(), 1);
    QCOMPARE(client.conversationModel()->status(), QString("klar"));
}

void TestPromptOgSvar::messageSent_kun_ved_faktisk_skrevet()
{
    AcpClient udenEnhed;
    QSignalSpy sendtSpy(&udenEnhed, SIGNAL(messageSent(QByteArray)));
    udenEnhed.sendSessionNew("/tmp");
    QCOMPARE(sendtSpy.count(), 0);

    TestClient client;
    injectTestModels(&client, this);
    QSignalSpy sendtSpy2(&client, SIGNAL(messageSent(QByteArray)));
    client.sendSessionNew("/tmp");
    QCOMPARE(sendtSpy2.count(), 1);
    QVERIFY(!client.lastSentForTest().isEmpty());
}

void TestPromptOgSvar::skaermbillede_sendes_som_billedblok_i_session_prompt()
{
    QString sessionSrc = testReadSource("kilder/acpsession.cpp");
    QVERIFY2(sessionSrc.contains("\"image\""), "acpsession.cpp bygger ikke et image-blok i prompt-payloaden");
    QVERIFY2(sessionSrc.contains("mimeType") && sessionSrc.contains("image/png"), "image-blok mangler mimeType image/png");
    QVERIFY2(sessionSrc.contains("toBase64"), "image-blok skal sendes base64-kodet");

    TestClient client;
    injectTestModels(&client, this);
    client.setTestMode(true);
    client.sendSessionNew("/tmp");
    qint64 id = testIdOf(client.lastSentForTest());
    QJsonObject result;
    result.insert("sessionId", "sess-billede");
    client.feedBytesForTest(testResponseJson(id, result) + "\n");

    QByteArray png("\x89PNG\r\n\x1a\n", 8);
    bool kaldt = QMetaObject::invokeMethod(&client, "sendSessionPromptMedBillede",
                                           Q_ARG(QString, QString("se her")), Q_ARG(QByteArray, png));
    QVERIFY2(kaldt, "AcpClient mangler Q_INVOKABLE sendSessionPromptMedBillede");

    QJsonObject o = testJsonObj(client.lastSentForTest());
    QCOMPARE(o.value("method").toString(), QString("session/prompt"));
    QJsonArray blokke = o.value("params").toObject().value("prompt").toArray();
    bool harTekst = false;
    bool harBillede = false;
    QByteArray billedeData;
    for (int i = 0; i < blokke.size(); ++i) {
        QJsonObject b = blokke.at(i).toObject();
        if (b.value("type").toString() == "text" && b.value("text").toString() == "se her")
            harTekst = true;
        if (b.value("type").toString() == "image") {
            QCOMPARE(b.value("mimeType").toString(), QString("image/png"));
            billedeData = QByteArray::fromBase64(b.value("data").toString().toLatin1());
            harBillede = true;
        }
    }
    QVERIFY(harTekst);
    QVERIFY(harBillede);
    QCOMPARE(billedeData, png);

    client.feedBytesForTest(testReadFixture("fixture_prompt_svar.ndjson"));
    QVERIFY(client.conversationModel()->lastText().size() > 0);
}

void TestPromptOgSvar::gui_starter_session_naar_agent_er_klar()
{
    QString main = testReadSource("kilder/main.cpp");
    QString forbindelse = "QObject::connect(&client, &AcpClient::agentReady, &client, &AcpClient::startSession);";
    int forbindelsen = main.indexOf(forbindelse);
    QVERIFY2(forbindelsen >= 0, "main.cpp forbinder ikke agentReady med startSession");
    int agentstart = main.indexOf("client.startAgent()", forbindelsen);
    QVERIFY2(agentstart > forbindelsen, "forbindelsen til startSession skal være oprettet før startAgent");
}

static QString funktion24TestMappe(const QString& navn)
{
    QString sti = QDir::tempPath() + "/skrynja-funktion24-" + navn;
    QDir().mkpath(sti);
    return sti;
}

class Funktion24BilledeKilde : public QObject
{
    Q_OBJECT
public:
    Funktion24BilledeKilde(SelfTest* selvtest, const QByteArray& png, QObject* parent)
        : QObject(parent), m_selvtest(selvtest), m_png(png) {}
public slots:
    void leverBillede()
    {
        QMetaObject::invokeMethod(m_selvtest, "setSkaermbillede", Q_ARG(QByteArray, m_png));
    }
private:
    SelfTest* m_selvtest;
    QByteArray m_png;
};

static bool aktiverFunktion24Selvtest(SelfTest& selvtest, const QByteArray& png,
                                      const QString& billedeSti, const QString& filSti)
{
    bool modus = QMetaObject::invokeMethod(&selvtest, "setSkaermbilledeModus", Q_ARG(bool, true));
    bool billede = QMetaObject::invokeMethod(&selvtest, "setBilledeSti", Q_ARG(QString, billedeSti));
    bool fil = QMetaObject::invokeMethod(&selvtest, "setFilSti", Q_ARG(QString, filSti));
    Funktion24BilledeKilde* kilde = new Funktion24BilledeKilde(&selvtest, png, &selvtest);
    QObject::connect(&selvtest, SIGNAL(skaermbilledeAfterspurgt()), kilde, SLOT(leverBillede()));
    return modus && billede && fil;
}

static qint64 feedFunktion24Session(TestClient& client, QString* modelVaerdi = 0)
{
    QList<QByteArray> sendt = client.sentForTest();
    if (sendt.isEmpty())
        return -1;
    qint64 initializeId = testIdOf(sendt.first());
    QJsonObject initializeResult;
    initializeResult.insert("configOptions", QJsonArray());
    client.feedBytesForTest(testResponseJson(initializeId, initializeResult) + "\n");

    qint64 sessionId = testIdOf(client.lastSentForTest());
    QJsonObject sessionResult;
    sessionResult.insert("sessionId", "session-funktion24");
    sessionResult.insert("configOptions", QJsonArray());
    client.feedBytesForTest(testResponseJson(sessionId, sessionResult) + "\n");

    qint64 modusId = testIdOf(client.lastSentForTest());
    QJsonObject modusOption;
    modusOption.insert("id", "mode");
    modusOption.insert("currentValue", "ask");
    QJsonObject modusResult;
    modusResult.insert("configOptions", QJsonArray() << modusOption);
    QJsonObject modes;
    modes.insert("currentModeId", "ask");
    modusResult.insert("modes", modes);
    client.feedBytesForTest(testResponseJson(modusId, modusResult) + "\n");
    QJsonObject modelRequest = testJsonObj(client.lastSentForTest());
    QString model = modelRequest.value("params").toObject().value("value").toString();
    if (modelVaerdi)
        *modelVaerdi = model;
    QJsonObject modelOption;
    modelOption.insert("id", "model");
    modelOption.insert("currentValue", model);
    QJsonObject modelResult;
    modelResult.insert("configOptions", QJsonArray() << modelOption);
    qint64 modelId = testIdOf(client.lastSentForTest());
    client.feedBytesForTest(testResponseJson(modelId, modelResult) + "\n");
    return testIdOf(client.lastSentForTest());
}

static void feedFunktion24ToolCall(TestClient& client, const QString& kind,
                                   const QString& sti, const QString& toolName)
{
    QJsonObject rawInput;
    if (kind == "execute")
        rawInput.insert("command", "printf funktion24 > " + sti);
    else {
        rawInput.insert("path", sti);
        rawInput.insert("content", "funktion 24 OK\n");
    }
    QJsonObject meta;
    meta.insert("tool_name", toolName);
    QJsonObject update;
    update.insert("sessionUpdate", "tool_call");
    update.insert("toolCallId", "toolskald-funktion24");
    update.insert("kind", kind);
    update.insert("title", "Skriv funktion24");
    update.insert("status", "in_progress");
    update.insert("rawInput", rawInput);
    update.insert("_meta", meta);
    QJsonObject params;
    params.insert("sessionId", "session-funktion24");
    params.insert("update", update);
    QJsonObject besked;
    besked.insert("jsonrpc", "2.0");
    besked.insert("method", "session/update");
    besked.insert("params", params);
    client.feedBytesForTest(QJsonDocument(besked).toJson(QJsonDocument::Compact) + "\n");
}

static void feedFunktion24Permission(TestClient& client, const QString& optionType = "allow_once")
{
    QJsonObject allow;
    allow.insert("optionId", optionType);
    allow.insert("kind", optionType);
    allow.insert("name", "Tillad");
    QJsonObject reject;
    reject.insert("optionId", "reject_once");
    reject.insert("kind", "reject_once");
    reject.insert("name", "Afvis");
    QJsonObject toolCall;
    toolCall.insert("toolCallId", "toolskald-funktion24");
    QJsonObject params;
    params.insert("sessionId", "session-funktion24");
    params.insert("toolCall", toolCall);
    QJsonArray optioner;
    optioner.append(allow);
    if (optionType == "allow_once")
        optioner.append(reject);
    params.insert("options", optioner);
    QJsonObject besked;
    besked.insert("jsonrpc", "2.0");
    besked.insert("id", 50);
    besked.insert("method", "session/request_permission");
    besked.insert("params", params);
    client.feedBytesForTest(QJsonDocument(besked).toJson(QJsonDocument::Compact) + "\n");
}

static void feedFunktion24FsWrite(TestClient& client, const QString& sti,
                                  const QString& indhold, qint64 id = 60)
{
    QJsonObject params;
    params.insert("sessionId", "session-funktion24");
    params.insert("path", sti);
    params.insert("content", indhold);
    QJsonObject besked;
    besked.insert("jsonrpc", "2.0");
    besked.insert("id", QJsonValue(id));
    besked.insert("method", "fs/write_text_file");
    besked.insert("params", params);
    client.feedBytesForTest(QJsonDocument(besked).toJson(QJsonDocument::Compact) + "\n");
}

static void feedFunktion24FsRead(TestClient& client, const QString& sti, qint64 id = 61)
{
    QJsonObject params;
    params.insert("sessionId", "session-funktion24");
    params.insert("path", sti);
    QJsonObject besked;
    besked.insert("jsonrpc", "2.0");
    besked.insert("id", QJsonValue(id));
    besked.insert("method", "fs/read_text_file");
    besked.insert("params", params);
    client.feedBytesForTest(QJsonDocument(besked).toJson(QJsonDocument::Compact) + "\n");
}

void TestPromptOgSvar::klient_filadgang_annonceres_kun_i_skaermbillede_selvtest()
{
    QString selftestKilde = testReadSource("kilder/selftest.cpp");
    QVERIFY(selftestKilde.contains("setAktiveredeAgentVaerktoejer"));
    QVERIFY(selftestKilde.contains("\"filesystem/write\""));
    QVERIFY(selftestKilde.contains("\"filesystem/read\""));
    TestClient normal;
    injectTestModels(&normal, this);
    normal.setTestMode(true);
    normal.sendInitialize();
    QJsonObject normalFs = testJsonObj(normal.lastSentForTest()).value("params").toObject()
                              .value("clientCapabilities").toObject().value("fs").toObject();
    QCOMPARE(normalFs.value("available").toBool(), true);
    QVERIFY(!normalFs.contains("readTextFile"));
    QVERIFY(!normalFs.contains("writeTextFile"));
    QJsonObject fsParams;
    fsParams.insert("sessionId", "normal-session");
    fsParams.insert("path", "/tmp/skrynja-normal-ikke-skrevet");
    fsParams.insert("content", "ikke tilladt");
    QJsonObject fsRequest;
    fsRequest.insert("jsonrpc", "2.0");
    fsRequest.insert("id", 77);
    fsRequest.insert("method", "fs/write_text_file");
    fsRequest.insert("params", fsParams);
    normal.feedBytesForTest(QJsonDocument(fsRequest).toJson(QJsonDocument::Compact) + "\n");
    QJsonObject fsFejl = testJsonObj(normal.lastSentForTest());
    QCOMPARE(fsFejl.value("id").toInt(), 77);
    QVERIFY(fsFejl.contains("error"));
    QVERIFY(!QFileInfo::exists("/tmp/skrynja-normal-ikke-skrevet"));

    QString mappe = funktion24TestMappe("capabilities");
    TestClient client;
    injectTestModels(&client, this);
    client.setTestMode(true);
    TestSelfTest selvtest(&client);
    QVERIFY(aktiverFunktion24Selvtest(selvtest, QByteArray("\x89PNG\r\n\x1a\n", 8) + "test",
                                      mappe + "/billede.png", mappe + "/funktion24.txt"));
    selvtest.start("funktion24", mappe + "/verdict.json");
    QJsonObject fs = testJsonObj(client.sentForTest().first()).value("params").toObject()
                        .value("clientCapabilities").toObject().value("fs").toObject();
    QCOMPARE(fs.value("available").toBool(), true);
    QCOMPARE(fs.value("readTextFile").toBool(), true);
    QCOMPARE(fs.value("writeTextFile").toBool(), true);
}

void TestPromptOgSvar::skaermbillede_selvtest_sender_png_og_maler_kaeden()
{
    QString selftestKilde = testReadSource("kilder/selftest.cpp");
    QVERIFY(!selftestKilde.contains("mistral-large-4-0"));
    QCOMPARE(selftestKilde.count("QString(\"mistral-5-0-flash\")"), 2);
    QVERIFY(testReadSource("kilder/main.cpp").contains("SelfTest::funktion24Prompt"));
    QVERIFY(testReadSource("tests/acp_dialektprøve.cpp").contains("SelfTest::funktion24Prompt"));
    QString faellesPrompt = SelfTest::funktion24Prompt("/tmp/funktion24.txt");
    QVERIFY(faellesPrompt.contains("uden at nøjes med en beskrivelse"));
    QVERIFY(faellesPrompt.contains("Første værktøjskald skal være filesystem/write"));
    QVERIFY(faellesPrompt.contains("vibe.todo"));
    QVERIFY(faellesPrompt.contains("/tmp/funktion24.txt"));
    QString mappe = funktion24TestMappe("positiv");
    QString verdictSti = mappe + "/verdict.json";
    QString optagSti = mappe + "/acp.json";
    QString billedeSti = mappe + "/skaermbillede.png";
    QString filSti = mappe + "/funktion24.txt";
    QFile::remove(verdictSti);
    QFile::remove(optagSti);
    QFile::remove(filSti);
    QByteArray png = QByteArray("\x89PNG\r\n\x1a\n", 8) + "funktion24";

    TestClient client;
    injectTestModels(&client, this);
    client.setTestMode(true);
    TestSelfTest selvtest(&client);
    QVERIFY2(aktiverFunktion24Selvtest(selvtest, png, billedeSti, filSti),
             "selvtest mangler konfigurerbar skærmbillede-tilstand");
    selvtest.setOptagAcp(optagSti);
    QSignalSpy afsluttet(&selvtest, SIGNAL(finished(int)));
    selvtest.start("Beskriv det syntetiske billede og skriv funktion 24 OK", verdictSti);
    QString modelVaerdi;
    qint64 promptId = feedFunktion24Session(client, &modelVaerdi);
    QCOMPARE(modelVaerdi, QString("mistral-5-0-flash"));

    QJsonObject prompt = testJsonObj(client.lastSentForTest());
    QCOMPARE(prompt.value("method").toString(), QString("session/prompt"));
    QCOMPARE(prompt.value("params").toObject().value("sessionId").toString(),
             QString("session-funktion24"));
    QJsonArray blokke = prompt.value("params").toObject().value("prompt").toArray();
    bool harTekst = false;
    bool harBillede = false;
    for (int i = 0; i < blokke.size(); ++i) {
        QJsonObject blok = blokke.at(i).toObject();
        harTekst = harTekst || blok.value("type").toString() == "text";
        if (blok.value("type").toString() == "image") {
            harBillede = true;
            QCOMPARE(blok.value("mimeType").toString(), QString("image/png"));
            QCOMPARE(QByteArray::fromBase64(blok.value("data").toString().toLatin1()), png);
        }
    }
    QVERIFY(harTekst);
    QVERIFY(harBillede);

    feedFunktion24ToolCall(client, "edit", filSti, "filesystem/write");
    feedFunktion24Permission(client);
    QJsonObject tilladelsessvar = testJsonObj(client.lastSentForTest());
    QCOMPARE(tilladelsessvar.value("id").toInt(), 50);
    QCOMPARE(tilladelsessvar.value("result").toObject().value("outcome").toObject()
                 .value("optionId").toString(), QString("allow_once"));

    feedFunktion24FsWrite(client, filSti, "funktion 24 OK");
    QJsonObject skriveSvar = testJsonObj(client.lastSentForTest());
    QCOMPARE(skriveSvar.value("id").toInt(), 60);
    QVERIFY(skriveSvar.contains("result"));
    QVERIFY(!skriveSvar.contains("error"));
    QFile udfil(filSti);
    QVERIFY(udfil.open(QIODevice::ReadOnly));
    QCOMPARE(QString::fromUtf8(udfil.readAll()).trimmed(), QString("funktion 24 OK"));
    udfil.close();

    feedFunktion24FsRead(client, filSti);
    QJsonObject laeseSvar = testJsonObj(client.lastSentForTest());
    QCOMPARE(laeseSvar.value("id").toInt(), 61);
    QCOMPARE(laeseSvar.value("result").toObject().value("content").toString(),
             QString("funktion 24 OK"));

    QJsonObject indhold;
    indhold.insert("type", "text");
    indhold.insert("text", "En grøn firkant med hvid tekst.");
    QJsonObject update;
    update.insert("sessionUpdate", "agent_message_chunk");
    update.insert("content", indhold);
    QJsonObject params;
    params.insert("sessionId", "session-funktion24");
    params.insert("update", update);
    QJsonObject besked;
    besked.insert("jsonrpc", "2.0");
    besked.insert("method", "session/update");
    besked.insert("params", params);
    client.feedBytesForTest(QJsonDocument(besked).toJson(QJsonDocument::Compact) + "\n");
    QJsonObject stop;
    stop.insert("stopReason", "end_turn");
    client.feedBytesForTest(testResponseJson(promptId, stop) + "\n");

    QCOMPARE(afsluttet.count(), 1);
    QCOMPARE(afsluttet.first().first().toInt(), 0);
    QFile verdictFil(verdictSti);
    QVERIFY(verdictFil.open(QIODevice::ReadOnly));
    QJsonObject verdict = testJsonObj(verdictFil.readAll());
    QCOMPARE(verdict.value("resultat").toString(), QString("pass"));
    QCOMPARE(verdict.value("funktion").toString(), QString("skærmbillede_i_session"));
    QCOMPARE(verdict.value("skærmbillede_sendt").toBool(), true);
    QCOMPARE(verdict.value("tilladelse").toString(), QString("allow_once"));
    QJsonArray konfiguration = verdict.value("konfiguration").toArray();
    QVERIFY(konfiguration.contains(QString("mode=ask")));
    QVERIFY(konfiguration.contains(QString("model=mistral-5-0-flash")));
    QCOMPARE(verdict.value("fil_skrevet").toBool(), true);
    QCOMPARE(verdict.value("klient_fs_skrivning").toBool(), true);
    QCOMPARE(verdict.value("round_ended").toBool(), true);
    QCOMPARE(verdict.value("selvtest_exitkode").toInt(), 0);
    QCOMPARE(verdict.value("selvtest_resultat").toString(), QString("pass"));
    QCOMPARE(verdict.value("vurdering").toString(), QString("pass"));
    QVERIFY(!verdict.value("agent_respons").toString().trimmed().isEmpty());
    QCOMPARE(verdict.value("skærmbillede_sha256").toString(),
             QString(QCryptographicHash::hash(png, QCryptographicHash::Sha256).toHex()));
    QCOMPARE(verdict.value("acp_optagelse_skrevet").toBool(), true);
    QFile optagFil(optagSti);
    QVERIFY(optagFil.open(QIODevice::ReadOnly));
    QByteArray optagData = optagFil.readAll();
    QVERIFY(!optagData.contains(png.toBase64()));
    QVERIFY(!optagData.contains(filSti.toUtf8()));
    QVERIFY(!optagData.contains("funktion 24 OK"));
}

void TestPromptOgSvar::skaermbillede_optagelse_sanererer_camelcase_og_indhold()
{
    QString mappe = funktion24TestMappe("sanering-camelcase");
    QString udfil = mappe + "/acp.json";
    AcpOptagelse optagelse(udfil, "sandkasse", "ikke en enhedsoptagelse");
    QJsonObject params;
    params.insert("sessionId", "rå-session");
    params.insert("path", "/home/defaultuser/privat-sti");
    params.insert("filePath", "/home/defaultuser/privat-sti");
    params.insert("content", "hemmeligt indhold");
    params.insert("previousContent", "tidligere hemmelighed");
    QJsonObject besked;
    besked.insert("jsonrpc", "2.0");
    besked.insert("id", 60);
    besked.insert("method", "fs/write_text_file");
    besked.insert("params", params);
    bool ok = false;
    AcpMessage acpBesked = AcpMessage::fraJson(QJsonDocument(besked).toJson(QJsonDocument::Compact), &ok);
    QVERIFY(ok);
    optagelse.optagModtaget(acpBesked);
    QVERIFY(optagelse.skriv());
    QFile fil(udfil);
    QVERIFY(fil.open(QIODevice::ReadOnly));
    QByteArray data = fil.readAll();
    QVERIFY(!data.contains("privat-sti"));
    QVERIFY(!data.contains("hemmeligt indhold"));
    QVERIFY(!data.contains("tidligere hemmelighed"));
    QVERIFY(data.contains("[SANERET]"));
}

void TestPromptOgSvar::skaermbillede_selvtest_afviser_terminal()
{
    QString mappe = funktion24TestMappe("terminal");
    QString verdictSti = mappe + "/verdict.json";
    QString filSti = mappe + "/funktion24.txt";
    TestClient client;
    injectTestModels(&client, this);
    client.setTestMode(true);
    TestSelfTest selvtest(&client);
    QVERIFY(aktiverFunktion24Selvtest(selvtest, QByteArray("\x89PNG\r\n\x1a\n", 8) + "test",
                              mappe + "/billede.png", filSti));
    QSignalSpy afsluttet(&selvtest, SIGNAL(finished(int)));
    selvtest.start("funktion24", verdictSti);
    feedFunktion24Session(client);
    feedFunktion24ToolCall(client, "execute", filSti, "bash");
    QCOMPARE(afsluttet.count(), 1);
    QCOMPARE(afsluttet.first().first().toInt(), 1);
    QFile verdictFil(verdictSti);
    QVERIFY(verdictFil.open(QIODevice::ReadOnly));
    QJsonObject verdict = testJsonObj(verdictFil.readAll());
    QCOMPARE(verdict.value("resultat").toString(), QString("fail"));
    QVERIFY(verdict.value("tilladelse").toString().startsWith("afvist"));
}

void TestPromptOgSvar::skaermbillede_selvtest_afviser_indbygget_filvaerktoej()
{
    QString mappe = funktion24TestMappe("indbygget-fil");
    QString verdictSti = mappe + "/verdict.json";
    QString filSti = mappe + "/funktion24.txt";
    TestClient client;
    injectTestModels(&client, this);
    client.setTestMode(true);
    TestSelfTest selvtest(&client);
    QVERIFY(aktiverFunktion24Selvtest(selvtest, QByteArray("\x89PNG\r\n\x1a\n", 8) + "test",
                                      mappe + "/billede.png", filSti));
    QSignalSpy afsluttet(&selvtest, SIGNAL(finished(int)));
    selvtest.start("funktion24", verdictSti);
    feedFunktion24Session(client);
    feedFunktion24ToolCall(client, "edit", filSti, "write_file");
    QCOMPARE(afsluttet.count(), 1);
    QCOMPARE(afsluttet.first().first().toInt(), 1);
    QVERIFY(!QFileInfo::exists(filSti));
    QFile verdictFil(verdictSti);
    QVERIFY(verdictFil.open(QIODevice::ReadOnly));
    QCOMPARE(testJsonObj(verdictFil.readAll()).value("resultat").toString(), QString("fail"));
}

void TestPromptOgSvar::skaermbillede_selvtest_afviser_uventet_fs_sti()
{
    QString mappe = funktion24TestMappe("uventet-fs-sti");
    QString verdictSti = mappe + "/verdict.json";
    QString filSti = mappe + "/funktion24.txt";
    TestClient client;
    injectTestModels(&client, this);
    client.setTestMode(true);
    TestSelfTest selvtest(&client);
    QVERIFY(aktiverFunktion24Selvtest(selvtest, QByteArray("\x89PNG\r\n\x1a\n", 8) + "test",
                                      mappe + "/billede.png", filSti));
    QSignalSpy afsluttet(&selvtest, SIGNAL(finished(int)));
    selvtest.start("funktion24", verdictSti);
    feedFunktion24Session(client);
    feedFunktion24ToolCall(client, "edit", filSti, "filesystem/write");
    feedFunktion24Permission(client);
    QCOMPARE(afsluttet.count(), 0);
    feedFunktion24FsWrite(client, mappe + "/andet.txt", "funktion 24 OK");
    QCOMPARE(afsluttet.count(), 1);
    QCOMPARE(afsluttet.first().first().toInt(), 1);
    QJsonObject svar = testJsonObj(client.lastSentForTest());
    QCOMPARE(svar.value("id").toInt(), 60);
    QVERIFY(svar.contains("error"));
    QVERIFY(!QFileInfo::exists(mappe + "/andet.txt"));
}

void TestPromptOgSvar::skaermbillede_selvtest_afviser_forkert_fil()
{
    QString mappe = funktion24TestMappe("forkert-fil");
    QString verdictSti = mappe + "/verdict.json";
    QString filSti = mappe + "/funktion24.txt";
    TestClient client;
    injectTestModels(&client, this);
    client.setTestMode(true);
    TestSelfTest selvtest(&client);
    QVERIFY(aktiverFunktion24Selvtest(selvtest, QByteArray("\x89PNG\r\n\x1a\n", 8) + "test",
                              mappe + "/billede.png", filSti));
    QSignalSpy afsluttet(&selvtest, SIGNAL(finished(int)));
    selvtest.start("funktion24", verdictSti);
    feedFunktion24Session(client);
    feedFunktion24ToolCall(client, "edit", mappe + "/andet.txt", "filesystem/write");
    feedFunktion24Permission(client);
    QCOMPARE(afsluttet.count(), 1);
    QCOMPARE(afsluttet.first().first().toInt(), 1);
    QFile verdictFil(verdictSti);
    QVERIFY(verdictFil.open(QIODevice::ReadOnly));
    QCOMPARE(testJsonObj(verdictFil.readAll()).value("resultat").toString(), QString("fail"));
}

void TestPromptOgSvar::skaermbillede_selvtest_afviser_allow_always()
{
    QString mappe = funktion24TestMappe("allow-always");
    QString verdictSti = mappe + "/verdict.json";
    QString filSti = mappe + "/funktion24.txt";
    TestClient client;
    injectTestModels(&client, this);
    client.setTestMode(true);
    TestSelfTest selvtest(&client);
    QVERIFY(aktiverFunktion24Selvtest(selvtest, QByteArray("\x89PNG\r\n\x1a\n", 8) + "test",
                                      mappe + "/billede.png", filSti));
    QSignalSpy afsluttet(&selvtest, SIGNAL(finished(int)));
    selvtest.start("funktion24", verdictSti);
    feedFunktion24Session(client);
    feedFunktion24ToolCall(client, "edit", filSti, "filesystem/write");
    feedFunktion24Permission(client, "allow_always");
    QCOMPARE(afsluttet.count(), 1);
    QCOMPARE(afsluttet.first().first().toInt(), 1);
    QJsonObject svar = testJsonObj(client.lastSentForTest());
    QCOMPARE(svar.value("result").toObject().value("outcome").toObject()
                 .value("outcome").toString(), QString("cancelled"));
}

void TestPromptOgSvar::skaermbillede_selvtest_afviser_manglende_tooldetaljer()
{
    QString mappe = funktion24TestMappe("manglende-details");
    QString verdictSti = mappe + "/verdict.json";
    TestClient client;
    injectTestModels(&client, this);
    client.setTestMode(true);
    TestSelfTest selvtest(&client);
    QVERIFY(aktiverFunktion24Selvtest(selvtest, QByteArray("\x89PNG\r\n\x1a\n", 8) + "test",
                                      mappe + "/billede.png", mappe + "/funktion24.txt"));
    QSignalSpy afsluttet(&selvtest, SIGNAL(finished(int)));
    selvtest.start("funktion24", verdictSti);
    feedFunktion24Session(client);
    feedFunktion24Permission(client);
    QCOMPARE(afsluttet.count(), 1);
    QCOMPARE(afsluttet.first().first().toInt(), 1);
    QFile verdictFil(verdictSti);
    QVERIFY(verdictFil.open(QIODevice::ReadOnly));
    QJsonObject verdict = testJsonObj(verdictFil.readAll());
    QCOMPARE(verdict.value("resultat").toString(), QString("fail"));
    QVERIFY(verdict.value("årsag").toString().contains("detaljer"));
}

void TestPromptOgSvar::skaermbillede_selvtest_afviser_ekstra_tilladelse()
{
    QString mappe = funktion24TestMappe("ekstra-tilladelse");
    QString verdictSti = mappe + "/verdict.json";
    QString filSti = mappe + "/funktion24.txt";
    TestClient client;
    injectTestModels(&client, this);
    client.setTestMode(true);
    TestSelfTest selvtest(&client);
    QVERIFY(aktiverFunktion24Selvtest(selvtest, QByteArray("\x89PNG\r\n\x1a\n", 8) + "test",
                                      mappe + "/billede.png", filSti));
    QSignalSpy afsluttet(&selvtest, SIGNAL(finished(int)));
    selvtest.start("funktion24", verdictSti);
    feedFunktion24Session(client);
    feedFunktion24ToolCall(client, "edit", filSti, "filesystem/write");
    feedFunktion24Permission(client);
    QCOMPARE(afsluttet.count(), 0);
    feedFunktion24Permission(client);
    QCOMPARE(afsluttet.count(), 1);
    QCOMPARE(afsluttet.first().first().toInt(), 1);
    QFile verdictFil(verdictSti);
    QVERIFY(verdictFil.open(QIODevice::ReadOnly));
    QJsonObject verdict = testJsonObj(verdictFil.readAll());
    QCOMPARE(verdict.value("resultat").toString(), QString("fail"));
    QVERIFY(verdict.value("tilladelse").toString().contains("flere"));
}

void TestPromptOgSvar::skaermbillede_selvtest_kraever_png()
{
    QString mappe = funktion24TestMappe("tom-png");
    QString verdictSti = mappe + "/verdict.json";
    TestClient client;
    injectTestModels(&client, this);
    client.setTestMode(true);
    TestSelfTest selvtest(&client);
    QVERIFY(aktiverFunktion24Selvtest(selvtest, QByteArray(), mappe + "/billede.png",
                                      mappe + "/funktion24.txt"));
    QSignalSpy afsluttet(&selvtest, SIGNAL(finished(int)));
    selvtest.start("funktion24", verdictSti);
    feedFunktion24Session(client);
    QCOMPARE(afsluttet.count(), 1);
    QCOMPARE(afsluttet.first().first().toInt(), 1);
    QVERIFY(testJsonObj(client.lastSentForTest()).value("method").toString() != "session/prompt");
    QFile verdictFil(verdictSti);
    QVERIFY(verdictFil.open(QIODevice::ReadOnly));
    QCOMPARE(testJsonObj(verdictFil.readAll()).value("resultat").toString(), QString("fail"));
}

void TestPromptOgSvar::funktion24_enhedsautomatisering_koerer_isolerede_proever()
{
    QProcess proces;
    proces.setWorkingDirectory(testRepoRoot());
    proces.start("python3", QStringList() << "tests/proeve_funktion24_enhedsautomatisering.py");
    QVERIFY(proces.waitForFinished(120000));
    QByteArray output = proces.readAllStandardOutput() + proces.readAllStandardError();
    QCOMPARE(proces.exitCode(), 0);
    QVERIFY2(output.contains("FUNKTION24_ENHEDSAUTOMATISERING_OK"), output.constData());
}

void TestPromptOgSvar::clientCapabilities_fs_tilladt_terminal_spaerret_indtil_funktion_25()
{
    QSettings s;
    s.remove("terminal/aktiv");
    s.sync();
    TestClient client;
    injectTestModels(&client, this);
    QJsonObject cap = testInitializeParams(client).value("clientCapabilities").toObject();
    QCOMPARE(cap.value("fs").toObject().value("available").toBool(), true);
    QVERIFY2(!cap.contains("terminal"), "terminal skal være spærret indtil funktion 25");
}

#include "proeve_prompt_og_svar.moc"
