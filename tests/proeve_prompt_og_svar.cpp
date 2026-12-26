#include <QtTest/QtTest>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QSettings>
#include <QTemporaryDir>
#include <QSignalSpy>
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
    void traad_beholder_beskeder_i_raekkefolge();
    void svar_korreleres_paa_request_id();
    void end_turn_afslutter_runde();
    void messageSent_kun_ved_faktisk_skrevet();
    void skaermbillede_sendes_som_billedblok_i_session_prompt();
    void gui_starter_session_naar_agent_er_klar();
    void edit_selvtest_annoncerer_ikke_klientfiladgang();
    void skaermbillede_selvtest_sender_png_og_maler_kaeden();
    void skaermbillede_selvtest_afviser_terminal_og_andre_vaerktoejer();
    void skaermbillede_selvtest_afviser_uventet_edit_input();
    void skaermbillede_selvtest_afviser_skrivning_foer_tilladelse();
    void skaermbillede_selvtest_afviser_forkert_tilladelse_og_session();
    void skaermbillede_selvtest_afviser_manglende_tooldetaljer();
    void skaermbillede_selvtest_afviser_ekstra_tilladelse_og_edit();
    void skaermbillede_selvtest_afviser_klient_fs();
    void skaermbillede_selvtest_kraever_faerdig_edit_og_end_turn();
    void skaermbillede_selvtest_kraever_png();
    void funktion24_dialektproeve_kraever_strukturelt_edit_bevis();
    void skaermbillede_optagelse_sanererer_camelcase_og_indhold();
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

void TestPromptOgSvar::traad_beholder_beskeder_i_raekkefolge()
{
    const auto chunk = [](const QString& tekst) -> QByteArray {
        QJsonObject content;
        content.insert("type", "text");
        content.insert("text", tekst);
        QJsonObject update;
        update.insert("sessionUpdate", "agent_message_chunk");
        update.insert("content", content);
        QJsonObject params;
        params.insert("update", update);
        QJsonObject message;
        message.insert("jsonrpc", "2.0");
        message.insert("method", "session/update");
        message.insert("params", params);
        return QJsonDocument(message).toJson(QJsonDocument::Compact) + "\n";
    };

    TestClient client;
    injectTestModels(&client, this);
    client.setTestMode(true);
    client.sendSessionPrompt("Første spørgsmål");
    QVariantList messages = client.conversationMessages();
    QCOMPARE(messages.size(), 1);
    QCOMPARE(messages.at(0).toMap().value("role").toString(), QString("user"));
    QCOMPARE(messages.at(0).toMap().value("text").toString(), QString("Første spørgsmål"));

    client.feedBytesForTest(chunk("Første "));
    client.feedBytesForTest(chunk("svar"));
    messages = client.conversationMessages();
    QCOMPARE(messages.size(), 2);
    QCOMPARE(messages.at(1).toMap().value("role").toString(), QString("agent"));
    QCOMPARE(messages.at(1).toMap().value("text").toString(), QString("Første svar"));
    QCOMPARE(client.conversationText(), QString("Første svar"));

    client.sendSessionPrompt("Andet spørgsmål");
    QVERIFY(client.conversationText().isEmpty());
    client.feedBytesForTest(chunk("Andet svar"));
    messages = client.conversationMessages();
    QCOMPARE(messages.size(), 4);
    QStringList roller;
    QStringList tekster;
    for (int i = 0; i < messages.size(); ++i) {
        const QVariantMap message = messages.at(i).toMap();
        roller.append(message.value("role").toString());
        tekster.append(message.value("text").toString());
    }
    QCOMPARE(roller, QStringList() << "user" << "agent" << "user" << "agent");
    QCOMPARE(tekster, QStringList() << "Første spørgsmål" << "Første svar"
                                   << "Andet spørgsmål" << "Andet svar");
    QCOMPARE(client.conversationText(), QString("Andet svar"));

    QTemporaryDir mappe;
    QVERIFY(mappe.isValid());
    const QString billedeSti = mappe.path() + "/billede.png";
    QFile billede(billedeSti);
    QVERIFY(billede.open(QIODevice::WriteOnly));
    billede.write("png");
    billede.close();
    client.sendSessionPromptMedBilledeFraFil("Billede spørgsmål", billedeSti);
    messages = client.conversationMessages();
    QCOMPARE(messages.size(), 5);
    QCOMPARE(messages.at(4).toMap().value("role").toString(), QString("user"));
    QCOMPARE(messages.at(4).toMap().value("text").toString(), QString("Billede spørgsmål"));
    QCOMPARE(client.conversationRound(), 3);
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
    QString sti = QDir::tempPath() + "/skrynja-funktion24-edit-" + navn;
    QDir(sti).removeRecursively();
    QDir().mkpath(sti);
    return sti;
}

static QByteArray funktion24Png()
{
    return QByteArray::fromBase64(
        "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR4nGNQcEj4DwADBAHAgChw2gAAAABJRU5ErkJggg==");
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
        m_selvtest->setSkaermbillede(m_png);
    }
private:
    SelfTest* m_selvtest;
    QByteArray m_png;
};

static void aktiverFunktion24Selvtest(SelfTest& selvtest, const QByteArray& png,
                                      const QString& billedeSti, const QString& filSti)
{
    selvtest.setSkaermbilledeModus(true);
    selvtest.setBilledeSti(billedeSti);
    selvtest.setFilSti(filSti);
    Funktion24BilledeKilde* kilde = new Funktion24BilledeKilde(&selvtest, png, &selvtest);
    QObject::connect(&selvtest, SIGNAL(skaermbilledeAfterspurgt()), kilde, SLOT(leverBillede()));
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

static QJsonObject funktion24EditInput(const QString& sti, const QString& nyTekst = "funktion 24 OK",
                                       const QString& gammelTekst = "UDGANGSPUNKT")
{
    QJsonObject raw;
    raw.insert("filePath", sti);
    raw.insert("oldString", gammelTekst);
    raw.insert("newString", nyTekst);
    raw.insert("replaceAll", false);
    return raw;
}

static void feedFunktion24Update(TestClient& client, const QJsonObject& update,
                                 const QString& sessionId = "session-funktion24")
{
    QJsonObject params;
    params.insert("sessionId", sessionId);
    params.insert("update", update);
    QJsonObject besked;
    besked.insert("jsonrpc", "2.0");
    besked.insert("method", "session/update");
    besked.insert("params", params);
    client.feedBytesForTest(QJsonDocument(besked).toJson(QJsonDocument::Compact) + "\n");
}

static void feedFunktion24ToolCall(TestClient& client, const QString& sti,
                                   const QString& toolName = "edit", const QString& kind = "edit",
                                   const QString& nyTekst = "funktion 24 OK",
                                   const QString& gammelTekst = "UDGANGSPUNKT",
                                   const QString& toolCallId = "toolskald-funktion24")
{
    QJsonObject meta;
    meta.insert("tool_name", toolName);
    QJsonObject update;
    update.insert("sessionUpdate", "tool_call");
    update.insert("toolCallId", toolCallId);
    update.insert("kind", kind);
    update.insert("title", "Skriv funktion24");
    update.insert("status", "in_progress");
    if (kind == "execute")
        update.insert("rawInput", QJsonObject{{"command", "printf funktion24"}});
    else
        update.insert("rawInput", funktion24EditInput(sti, nyTekst, gammelTekst));
    update.insert("_meta", meta);
    feedFunktion24Update(client, update);
}

static void feedFunktion24Completed(TestClient& client, const QString& status = "completed",
                                    const QString& toolCallId = "toolskald-funktion24")
{
    QJsonObject meta;
    meta.insert("tool_name", "edit");
    QJsonObject update;
    update.insert("sessionUpdate", "tool_call_update");
    update.insert("toolCallId", toolCallId);
    update.insert("kind", "edit");
    update.insert("status", status);
    update.insert("_meta", meta);
    feedFunktion24Update(client, update);
}

static void feedFunktion24Permission(TestClient& client, const QString& optionType = "allow_once",
                                     const QString& sessionId = "session-funktion24",
                                     const QString& toolCallId = "toolskald-funktion24",
                                     qint64 requestId = 50)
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
    toolCall.insert("toolCallId", toolCallId);
    QJsonObject params;
    params.insert("sessionId", sessionId);
    params.insert("toolCall", toolCall);
    QJsonArray optioner;
    optioner.append(allow);
    if (optionType == "allow_once")
        optioner.append(reject);
    params.insert("options", optioner);
    QJsonObject besked;
    besked.insert("jsonrpc", "2.0");
    besked.insert("id", QJsonValue(requestId));
    besked.insert("method", "session/request_permission");
    besked.insert("params", params);
    client.feedBytesForTest(QJsonDocument(besked).toJson(QJsonDocument::Compact) + "\n");
}

static void feedFunktion24FsWrite(TestClient& client, const QString& sti, qint64 id = 60)
{
    QJsonObject params;
    params.insert("sessionId", "session-funktion24");
    params.insert("path", sti);
    params.insert("content", "funktion 24 OK");
    QJsonObject besked;
    besked.insert("jsonrpc", "2.0");
    besked.insert("id", QJsonValue(id));
    besked.insert("method", "fs/write_text_file");
    besked.insert("params", params);
    client.feedBytesForTest(QJsonDocument(besked).toJson(QJsonDocument::Compact) + "\n");
}

static bool skrivFunktion24Fil(const QString& sti, const QString& indhold)
{
    QFile fil(sti);
    if (!fil.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text))
        return false;
    return fil.write(indhold.toUtf8()) == indhold.toUtf8().size();
}

static void feedFunktion24AgentTextAndStop(TestClient& client, qint64 promptId,
                                           const QString& stopReason = "end_turn",
                                           const QString& tekst = "Edit udført.")
{
    QJsonObject indhold;
    indhold.insert("type", "text");
    indhold.insert("text", tekst);
    QJsonObject update;
    update.insert("sessionUpdate", "agent_message_chunk");
    update.insert("content", indhold);
    feedFunktion24Update(client, update);
    QJsonObject stop;
    stop.insert("stopReason", stopReason);
    client.feedBytesForTest(testResponseJson(promptId, stop) + "\n");
}

struct Funktion24Fixture {
    QTemporaryDir mappe;
    TestClient client;
    TestSelfTest selvtest;
    QSignalSpy afsluttet;
    QString filSti;
    QString verdictSti;
    qint64 promptId;

    explicit Funktion24Fixture(bool optag = false)
        : selvtest(&client), afsluttet(&selvtest, SIGNAL(finished(int))), promptId(-1)
    {
        injectTestModels(&client, &client);
        client.setTestMode(true);
        filSti = mappe.path() + "/funktion24.txt";
        verdictSti = mappe.path() + "/verdict.json";
        aktiverFunktion24Selvtest(selvtest, funktion24Png(), mappe.path() + "/skaermbillede.png", filSti);
        if (optag)
            selvtest.setOptagAcp(mappe.path() + "/acp.json");
        selvtest.start(SelfTest::funktion24Prompt(filSti), verdictSti);
        promptId = feedFunktion24Session(client, &modelVaerdi);
    }

    QString modelVaerdi;

    QJsonObject verdict() const
    {
        return selvtest.verdict();
    }
};

static int taelMetode(const QJsonValue& value, const QString& method)
{
    int antal = 0;
    if (value.isObject()) {
        QJsonObject objekt = value.toObject();
        if (objekt.value("method").toString() == method)
            ++antal;
        for (QJsonObject::const_iterator it = objekt.constBegin(); it != objekt.constEnd(); ++it)
            antal += taelMetode(it.value(), method);
    } else if (value.isArray()) {
        QJsonArray array = value.toArray();
        for (int i = 0; i < array.size(); ++i)
            antal += taelMetode(array.at(i), method);
    }
    return antal;
}

static int taelAllowOnceSvar(const QJsonValue& value)
{
    int antal = 0;
    if (value.isObject()) {
        QJsonObject objekt = value.toObject();
        QJsonObject outcome = objekt.value("result").toObject().value("outcome").toObject();
        if (outcome.value("outcome").toString() == "selected"
            && outcome.value("optionId").toString() == "allow_once")
            ++antal;
        for (QJsonObject::const_iterator it = objekt.constBegin(); it != objekt.constEnd(); ++it)
            antal += taelAllowOnceSvar(it.value());
    } else if (value.isArray()) {
        QJsonArray array = value.toArray();
        for (int i = 0; i < array.size(); ++i)
            antal += taelAllowOnceSvar(array.at(i));
    }
    return antal;
}

static int taelFaerdigEdit(const QJsonValue& value)
{
    int antal = 0;
    if (value.isObject()) {
        QJsonObject objekt = value.toObject();
        if (objekt.value("sessionUpdate").toString() == "tool_call_update"
            && objekt.value("kind").toString() == "edit"
            && objekt.value("status").toString() == "completed")
            ++antal;
        for (QJsonObject::const_iterator it = objekt.constBegin(); it != objekt.constEnd(); ++it)
            antal += taelFaerdigEdit(it.value());
    } else if (value.isArray()) {
        QJsonArray array = value.toArray();
        for (int i = 0; i < array.size(); ++i)
            antal += taelFaerdigEdit(array.at(i));
    }
    return antal;
}

void TestPromptOgSvar::edit_selvtest_annoncerer_ikke_klientfiladgang()
{
    TestClient normal;
    injectTestModels(&normal, this);
    normal.setTestMode(true);
    normal.sendInitialize();
    QJsonObject normalFs = testJsonObj(normal.lastSentForTest()).value("params").toObject()
                              .value("clientCapabilities").toObject().value("fs").toObject();
    QCOMPARE(normalFs.value("available").toBool(), true);
    QVERIFY(!normalFs.contains("readTextFile"));
    QVERIFY(!normalFs.contains("writeTextFile"));

    Funktion24Fixture f;
    QJsonObject fs = testJsonObj(f.client.sentForTest().first()).value("params").toObject()
                        .value("clientCapabilities").toObject().value("fs").toObject();
    QCOMPARE(fs.value("available").toBool(), true);
    QVERIFY(!fs.contains("readTextFile"));
    QVERIFY(!fs.contains("writeTextFile"));
    QFile basis(f.filSti);
    QVERIFY(basis.open(QIODevice::ReadOnly));
    QCOMPARE(QString::fromUtf8(basis.readAll()), QString("UDGANGSPUNKT"));
    QString kilde = testReadSource("kilder/selftest.cpp");
    QVERIFY(kilde.contains("\"edit\""));
    QVERIFY(kilde.contains("\"file_system.edit\""));
    QVERIFY(!kilde.contains("setAktiveredeAgentVaerktoejer(QStringList() << \"filesystem/write\""));
}

void TestPromptOgSvar::skaermbillede_selvtest_sender_png_og_maler_kaeden()
{
    QString selftestKilde = testReadSource("kilder/selftest.cpp");
    QVERIFY(!selftestKilde.contains("mistral-large-4-0"));
    QVERIFY(selftestKilde.count("QString(\"mistral-5-0-flash\")") >= 2);
    QVERIFY(testReadSource("kilder/main.cpp").contains("SelfTest::funktion24Prompt"));
    QVERIFY(testReadSource("tests/acp_dialektprøve.cpp").contains("SelfTest::funktion24Prompt"));
    QString faellesPrompt = SelfTest::funktion24Prompt("/tmp/funktion24.txt");
    QVERIFY(faellesPrompt.contains("uden at nøjes med en beskrivelse"));
    QVERIFY(faellesPrompt.contains("Første værktøjskald skal være edit"));
    QVERIFY(faellesPrompt.contains("oldString 'UDGANGSPUNKT'"));
    QVERIFY(faellesPrompt.contains("newString 'funktion 24 OK'"));
    QVERIFY(faellesPrompt.contains("replaceAll false"));
    QVERIFY(faellesPrompt.contains("vibe.todo"));
    QVERIFY(faellesPrompt.contains("Klienten verificerer filindholdet"));
    QVERIFY(faellesPrompt.contains("du skal ikke læse filen"));
    QVERIFY(!faellesPrompt.contains("filen er verificeret"));
    QVERIFY(faellesPrompt.contains("/tmp/funktion24.txt"));

    Funktion24Fixture f(true);
    QCOMPARE(f.promptId > 0, true);
    QCOMPARE(f.modelVaerdi, QString("mistral-5-0-flash"));
    QJsonObject prompt = testJsonObj(f.client.lastSentForTest());
    QCOMPARE(prompt.value("method").toString(), QString("session/prompt"));
    QCOMPARE(prompt.value("params").toObject().value("sessionId").toString(), QString("session-funktion24"));
    QJsonArray blokke = prompt.value("params").toObject().value("prompt").toArray();
    bool harTekst = false;
    bool harBillede = false;
    for (int i = 0; i < blokke.size(); ++i) {
        QJsonObject blok = blokke.at(i).toObject();
        harTekst = harTekst || (blok.value("type").toString() == "text"
                               && !blok.value("text").toString().trimmed().isEmpty());
        if (blok.value("type").toString() == "image") {
            harBillede = true;
            QCOMPARE(blok.value("mimeType").toString(), QString("image/png"));
            QCOMPARE(QByteArray::fromBase64(blok.value("data").toString().toLatin1()), funktion24Png());
        }
    }
    QVERIFY(harTekst);
    QVERIFY(harBillede);

    feedFunktion24ToolCall(f.client, f.filSti);
    QCOMPARE(f.afsluttet.count(), 0);
    feedFunktion24Permission(f.client);
    QJsonObject tilladelsessvar = testJsonObj(f.client.lastSentForTest());
    QCOMPARE(tilladelsessvar.value("id").toInt(), 50);
    QCOMPARE(tilladelsessvar.value("result").toObject().value("outcome").toObject()
                 .value("optionId").toString(), QString("allow_once"));
    QVERIFY(skrivFunktion24Fil(f.filSti, "funktion 24 OK"));
    feedFunktion24Completed(f.client);
    QCOMPARE(f.afsluttet.count(), 0);
    feedFunktion24AgentTextAndStop(f.client, f.promptId);

    QCOMPARE(f.afsluttet.count(), 1);
    QCOMPARE(f.afsluttet.first().first().toInt(), 0);
    QJsonObject verdict = f.verdict();
    QCOMPARE(verdict.value("resultat").toString(), QString("pass"));
    QCOMPARE(verdict.value("funktion").toString(), QString("skærmbillede_i_session"));
    QCOMPARE(verdict.value("skærmbillede_sendt").toBool(), true);
    QCOMPARE(verdict.value("tilladelse").toString(), QString("allow_once"));
    QJsonArray konfiguration = verdict.value("konfiguration").toArray();
    QVERIFY(konfiguration.contains(QString("mode=ask")));
    QVERIFY(konfiguration.contains(QString("model=mistral-5-0-flash")));
    QCOMPARE(verdict.value("fil_skrevet").toBool(), true);
    QCOMPARE(verdict.value("builtin_edit_modus").toBool(), true);
    QCOMPARE(verdict.value("builtin_edit_skrivning").toBool(), true);
    QCOMPARE(verdict.value("edit_completed").toBool(), true);
    QCOMPARE(verdict.value("fil_aendret_foer_tilladelse").toBool(), false);
    QCOMPARE(verdict.value("stopReason").toString(), QString("end_turn"));
    QCOMPARE(verdict.value("round_ended").toBool(), true);
    QCOMPARE(verdict.value("selvtest_exitkode").toInt(), 0);
    QCOMPARE(verdict.value("selvtest_resultat").toString(), QString("pass"));
    QCOMPARE(verdict.value("vurdering").toString(), QString("pass"));
    QVERIFY(!verdict.value("agent_respons").toString().trimmed().isEmpty());
    QCOMPARE(verdict.value("skærmbillede_sha256").toString(),
             QString(QCryptographicHash::hash(funktion24Png(), QCryptographicHash::Sha256).toHex()));
    QFile optagFil(f.mappe.path() + "/acp.json");
    QVERIFY(optagFil.open(QIODevice::ReadOnly));
    QJsonObject optag = testJsonObj(optagFil.readAll());
    QCOMPARE(taelMetode(optag, "session/request_permission"), 1);
    QCOMPARE(taelAllowOnceSvar(optag), 1);
    QCOMPARE(taelFaerdigEdit(optag), 1);
    QCOMPARE(taelMetode(optag, "fs/write_text_file"), 0);
    QCOMPARE(taelMetode(optag, "fs/read_text_file"), 0);
    QByteArray optagData = QJsonDocument(optag).toJson(QJsonDocument::Compact);
    QVERIFY(!optagData.contains(funktion24Png().toBase64()));
    QVERIFY(!optagData.contains(f.filSti.toUtf8()));
    QVERIFY(!optagData.contains("funktion 24 OK"));
    QVERIFY(!optagData.contains("UDGANGSPUNKT"));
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
    params.insert("oldString", "UDGANGSPUNKT");
    params.insert("newString", "funktion 24 OK");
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
    QVERIFY(!data.contains("UDGANGSPUNKT"));
    QVERIFY(!data.contains("funktion 24 OK"));
    QVERIFY(data.contains("[SANERET]"));
}

void TestPromptOgSvar::skaermbillede_selvtest_afviser_terminal_og_andre_vaerktoejer()
{
    Funktion24Fixture terminal;
    feedFunktion24ToolCall(terminal.client, terminal.filSti, "bash", "execute");
    QCOMPARE(terminal.afsluttet.count(), 1);
    QCOMPARE(terminal.afsluttet.first().first().toInt(), 1);
    QCOMPARE(terminal.verdict().value("resultat").toString(), QString("fail"));

    Funktion24Fixture ukendt;
    feedFunktion24ToolCall(ukendt.client, ukendt.filSti, "write_file", "edit");
    QCOMPARE(ukendt.afsluttet.count(), 1);
    QCOMPARE(ukendt.afsluttet.first().first().toInt(), 1);
    QCOMPARE(ukendt.verdict().value("resultat").toString(), QString("fail"));
}

void TestPromptOgSvar::skaermbillede_selvtest_afviser_uventet_edit_input()
{
    Funktion24Fixture forkertSti;
    feedFunktion24ToolCall(forkertSti.client, forkertSti.mappe.path() + "/andet.txt");
    QCOMPARE(forkertSti.afsluttet.count(), 1);
    QCOMPARE(forkertSti.verdict().value("resultat").toString(), QString("fail"));

    Funktion24Fixture forkertIndhold;
    feedFunktion24ToolCall(forkertIndhold.client, forkertIndhold.filSti, "edit", "edit", "forkert");
    QCOMPARE(forkertIndhold.afsluttet.count(), 1);
    QCOMPARE(forkertIndhold.verdict().value("resultat").toString(), QString("fail"));

    Funktion24Fixture forkertBasis;
    feedFunktion24ToolCall(forkertBasis.client, forkertBasis.filSti, "edit", "edit",
                           "funktion 24 OK", "ANDET");
    QCOMPARE(forkertBasis.afsluttet.count(), 1);
    QCOMPARE(forkertBasis.verdict().value("resultat").toString(), QString("fail"));

    Funktion24Fixture manglerReplaceAll;
    QJsonObject meta{{"tool_name", "edit"}};
    QJsonObject raw = funktion24EditInput(manglerReplaceAll.filSti);
    raw.remove("replaceAll");
    QJsonObject update{{"sessionUpdate", "tool_call"}, {"toolCallId", "toolskald-funktion24"},
                       {"kind", "edit"}, {"status", "in_progress"}, {"rawInput", raw}, {"_meta", meta}};
    feedFunktion24Update(manglerReplaceAll.client, update);
    QCOMPARE(manglerReplaceAll.afsluttet.count(), 1);
    QCOMPARE(manglerReplaceAll.verdict().value("resultat").toString(), QString("fail"));

    Funktion24Fixture ekstraNoegle;
    raw = funktion24EditInput(ekstraNoegle.filSti);
    raw.insert("unexpected", "værdi");
    update.insert("rawInput", raw);
    feedFunktion24Update(ekstraNoegle.client, update);
    QCOMPARE(ekstraNoegle.afsluttet.count(), 1);
    QCOMPARE(ekstraNoegle.verdict().value("resultat").toString(), QString("fail"));
}

void TestPromptOgSvar::skaermbillede_selvtest_afviser_skrivning_foer_tilladelse()
{
    Funktion24Fixture f;
    feedFunktion24ToolCall(f.client, f.filSti);
    QVERIFY(skrivFunktion24Fil(f.filSti, "funktion 24 OK"));
    feedFunktion24Permission(f.client);
    QCOMPARE(f.afsluttet.count(), 1);
    QCOMPARE(f.afsluttet.first().first().toInt(), 1);
    QJsonObject svar = testJsonObj(f.client.lastSentForTest());
    QCOMPARE(svar.value("result").toObject().value("outcome").toObject()
                 .value("outcome").toString(), QString("cancelled"));
    QJsonObject verdict = f.verdict();
    QCOMPARE(verdict.value("resultat").toString(), QString("fail"));
    QCOMPARE(verdict.value("fil_aendret_foer_tilladelse").toBool(), true);

    Funktion24Fixture afsluttetFoerTilladelse;
    feedFunktion24ToolCall(afsluttetFoerTilladelse.client, afsluttetFoerTilladelse.filSti);
    QVERIFY(skrivFunktion24Fil(afsluttetFoerTilladelse.filSti, "funktion 24 OK"));
    feedFunktion24Completed(afsluttetFoerTilladelse.client);
    QCOMPARE(afsluttetFoerTilladelse.afsluttet.count(), 1);
    QCOMPARE(afsluttetFoerTilladelse.verdict().value("resultat").toString(), QString("fail"));
}

void TestPromptOgSvar::skaermbillede_selvtest_afviser_forkert_tilladelse_og_session()
{
    Funktion24Fixture always;
    feedFunktion24ToolCall(always.client, always.filSti);
    feedFunktion24Permission(always.client, "allow_always");
    QCOMPARE(always.afsluttet.count(), 1);
    QJsonObject svar = testJsonObj(always.client.lastSentForTest());
    QCOMPARE(svar.value("result").toObject().value("outcome").toObject()
                 .value("outcome").toString(), QString("cancelled"));

    Funktion24Fixture session;
    feedFunktion24ToolCall(session.client, session.filSti);
    feedFunktion24Permission(session.client, "allow_once", "anden-session");
    QCOMPARE(session.afsluttet.count(), 1);
    QCOMPARE(session.verdict().value("resultat").toString(), QString("fail"));

    Funktion24Fixture persisted;
    feedFunktion24ToolCall(persisted.client, persisted.filSti);
    feedFunktion24Permission(persisted.client, "allow_permanent_exact");
    QCOMPARE(persisted.afsluttet.count(), 1);
    QCOMPARE(persisted.verdict().value("resultat").toString(), QString("fail"));
}

void TestPromptOgSvar::skaermbillede_selvtest_afviser_manglende_tooldetaljer()
{
    Funktion24Fixture f;
    feedFunktion24Permission(f.client);
    QCOMPARE(f.afsluttet.count(), 1);
    QCOMPARE(f.afsluttet.first().first().toInt(), 1);
    QJsonObject verdict = f.verdict();
    QCOMPARE(verdict.value("resultat").toString(), QString("fail"));
    QVERIFY(verdict.value("årsag").toString().contains("detaljer"));
}

void TestPromptOgSvar::skaermbillede_selvtest_afviser_ekstra_tilladelse_og_edit()
{
    Funktion24Fixture tilladelse;
    feedFunktion24ToolCall(tilladelse.client, tilladelse.filSti);
    feedFunktion24Permission(tilladelse.client);
    QCOMPARE(tilladelse.afsluttet.count(), 0);
    feedFunktion24Permission(tilladelse.client, "allow_once", "session-funktion24",
                             "toolskald-funktion24", 51);
    QCOMPARE(tilladelse.afsluttet.count(), 1);
    QCOMPARE(tilladelse.afsluttet.first().first().toInt(), 1);
    QVERIFY(tilladelse.verdict().value("tilladelse").toString().contains("flere"));

    Funktion24Fixture edit;
    feedFunktion24ToolCall(edit.client, edit.filSti);
    feedFunktion24ToolCall(edit.client, edit.filSti, "edit", "edit", "funktion 24 OK",
                           "UDGANGSPUNKT", "andet-toolskald");
    QCOMPARE(edit.afsluttet.count(), 1);
    QCOMPARE(edit.verdict().value("resultat").toString(), QString("fail"));
}

void TestPromptOgSvar::skaermbillede_selvtest_afviser_klient_fs()
{
    Funktion24Fixture f;
    feedFunktion24ToolCall(f.client, f.filSti);
    feedFunktion24Permission(f.client);
    feedFunktion24FsWrite(f.client, f.filSti);
    QCOMPARE(f.afsluttet.count(), 1);
    QCOMPARE(f.afsluttet.first().first().toInt(), 1);
    QJsonObject svar = testJsonObj(f.client.lastSentForTest());
    QCOMPARE(svar.value("id").toInt(), 60);
    QVERIFY(svar.contains("error"));
    QCOMPARE(f.verdict().value("resultat").toString(), QString("fail"));
}

void TestPromptOgSvar::skaermbillede_selvtest_kraever_faerdig_edit_og_end_turn()
{
    Funktion24Fixture manglerCompleted;
    feedFunktion24ToolCall(manglerCompleted.client, manglerCompleted.filSti);
    feedFunktion24Permission(manglerCompleted.client);
    QVERIFY(skrivFunktion24Fil(manglerCompleted.filSti, "funktion 24 OK"));
    feedFunktion24AgentTextAndStop(manglerCompleted.client, manglerCompleted.promptId);
    QCOMPARE(manglerCompleted.afsluttet.count(), 1);
    QCOMPARE(manglerCompleted.afsluttet.first().first().toInt(), 1);
    QCOMPARE(manglerCompleted.verdict().value("edit_completed").toBool(), false);

    Funktion24Fixture forkertStop;
    feedFunktion24ToolCall(forkertStop.client, forkertStop.filSti);
    feedFunktion24Permission(forkertStop.client);
    QVERIFY(skrivFunktion24Fil(forkertStop.filSti, "funktion 24 OK"));
    feedFunktion24Completed(forkertStop.client);
    feedFunktion24AgentTextAndStop(forkertStop.client, forkertStop.promptId, "cancelled");
    QCOMPARE(forkertStop.afsluttet.count(), 1);
    QCOMPARE(forkertStop.afsluttet.first().first().toInt(), 1);
    QCOMPARE(forkertStop.verdict().value("resultat").toString(), QString("fail"));

    Funktion24Fixture forkertSlutindhold;
    feedFunktion24ToolCall(forkertSlutindhold.client, forkertSlutindhold.filSti);
    feedFunktion24Permission(forkertSlutindhold.client);
    QVERIFY(skrivFunktion24Fil(forkertSlutindhold.filSti, "andet indhold"));
    feedFunktion24Completed(forkertSlutindhold.client);
    QCOMPARE(forkertSlutindhold.afsluttet.count(), 1);
    QCOMPARE(forkertSlutindhold.verdict().value("resultat").toString(), QString("fail"));
}

void TestPromptOgSvar::skaermbillede_selvtest_kraever_png()
{
    QString mappe = funktion24TestMappe("tom-png");
    TestClient client;
    injectTestModels(&client, this);
    client.setTestMode(true);
    TestSelfTest selvtest(&client);
    aktiverFunktion24Selvtest(selvtest, QByteArray(), mappe + "/billede.png", mappe + "/funktion24.txt");
    QSignalSpy afsluttet(&selvtest, SIGNAL(finished(int)));
    selvtest.start("funktion24", mappe + "/verdict.json");
    feedFunktion24Session(client);
    QCOMPARE(afsluttet.count(), 1);
    QCOMPARE(afsluttet.first().first().toInt(), 1);
    QVERIFY(testJsonObj(client.lastSentForTest()).value("method").toString() != "session/prompt");
    QCOMPARE(selvtest.verdict().value("resultat").toString(), QString("fail"));
}

void TestPromptOgSvar::funktion24_dialektproeve_kraever_strukturelt_edit_bevis()
{
    QString kilde = testReadSource("tests/acp_dialektprøve.cpp");
    QVERIFY(kilde.contains("--selvtest-skaermbillede-med-edit"));
    QVERIFY(kilde.contains("builtin_edit_skrivning"));
    QVERIFY(kilde.contains("edit_completed"));
    QVERIFY(kilde.contains("taelMetode"));
    QVERIFY(kilde.contains("taelAllowOnceSvar"));
    QVERIFY(kilde.contains("taelFaerdigEdit"));
    QVERIFY(!kilde.contains("optagData.contains"));
    QString mainKilde = testReadSource("kilder/main.cpp");
    QVERIFY(mainKilde.contains("--selvtest-skaermbillede-med-edit"));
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
