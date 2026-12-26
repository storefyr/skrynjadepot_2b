#include <QtTest/QtTest>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QSettings>
#include <QTemporaryDir>
#include <QVariantList>
#include <QVariantMap>

#include "acpclient.h"
#include "terminalpolicy.h"
#include "testregistrering.h"
#include "logfile.h"
#include "permissionmodel.h"

class TestTilladelsesdialog : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void anmodning_parses_til_pendingPermission();
    void options_liste_med_optionId();
    void svar_payload_selected_optionId();
    void normal_gui_allow_once_for_andre_tools_er_uendraet();
    void afvisning_giver_outcome_cancelled();
    void ingen_dobbelt_svar();
    void fejl_paa_prompt_signaleres();
    void ukendt_svar_id_signaleres();
    void permissionRequested_forbundet_i_qml();
    void dialog_tjekker_svar_retvaerdi();
    void clientCapabilities_terminal_flag_udgaar_i_revideret_dialekt();
    void terminal_kald_uden_godkendt_tilladelse_afvises();
    void sparse_tilladelse_uden_tool_detaljer_afvises();
    void enhedsgate_kraever_praecis_maskinel_og_arkitektur();
    void enhedsgate_kraever_maalt_jolla_jp2601_identitet();
    void read_only_allowlist_afviser_shell_og_skrivekommandoer();
    void korreleret_bash_allow_once_accepteres();
    void korreleret_read_file_allow_once_accepteres();
    void allow_always_og_dubletanmodning_afvises();
    void output_foer_tilladelse_afvises();
    void uventet_tool_og_sti_afvises();
    void funktion25_selvtest_kraever_to_uafhaengige_tilladelser();
    void funktion25_selvtest_afviser_output_foer_tilladelse();
    void funktion25_selvtest_afviser_uventet_tool();
    void optagelseoprindelse_bruger_exact_enhedsspaerre();
    void funktion25_flagkombination_afvises();
    void funktion25_enhedsautomatisering_koerer_isolerede_proever();
    void hemmelighedsfilter_fanger_token_lignende_strenge_i_log();
private:
};

REGISTER_TEST(TestTilladelsesdialog)

static void feedSession(TestClient& client, const QString& sessionId)
{
    client.sendSessionNew("/tmp");
    qint64 id = testIdOf(client.lastSentForTest());
    QJsonObject result;
    result.insert("sessionId", sessionId);
    client.feedBytesForTest(testResponseJson(id, result) + "\n");
}

static void feedToolCall(TestClient& client, const QString& sessionId, const QString& toolCallId,
                         const QString& toolName, const QString& kind, const QJsonObject& rawInput)
{
    QJsonObject meta;
    meta.insert("tool_name", toolName);
    meta.insert("effect_kind", kind == "execute" ? "shell" : "file_read");
    QJsonObject update;
    update.insert("sessionUpdate", "tool_call");
    update.insert("toolCallId", toolCallId);
    update.insert("kind", kind);
    update.insert("status", "in_progress");
    update.insert("title", toolName);
    update.insert("_meta", meta);
    update.insert("rawInput", rawInput);
    QJsonObject params;
    params.insert("sessionId", sessionId);
    params.insert("update", update);
    QJsonObject notification;
    notification.insert("jsonrpc", "2.0");
    notification.insert("method", "session/update");
    notification.insert("params", params);
    client.feedBytesForTest(QJsonDocument(notification).toJson(QJsonDocument::Compact) + "\n");
}

static void feedToolUpdate(TestClient& client, const QString& sessionId, const QString& toolCallId,
                           const QString& toolName, const QString& kind, const QString& status,
                           const QJsonObject& rawOutput, const QString& contentText)
{
    QJsonObject meta;
    meta.insert("tool_name", toolName);
    QJsonObject update;
    update.insert("sessionUpdate", "tool_call_update");
    update.insert("toolCallId", toolCallId);
    update.insert("kind", kind);
    update.insert("status", status);
    update.insert("_meta", meta);
    if (!rawOutput.isEmpty())
        update.insert("rawOutput", rawOutput);
    if (!contentText.isEmpty()) {
        QJsonObject text;
        text.insert("type", "text");
        text.insert("text", contentText);
        QJsonObject content;
        content.insert("type", "content");
        content.insert("content", text);
        update.insert("content", QJsonArray() << content);
    }
    QJsonObject params;
    params.insert("sessionId", sessionId);
    params.insert("update", update);
    QJsonObject notification;
    notification.insert("jsonrpc", "2.0");
    notification.insert("method", "session/update");
    notification.insert("params", params);
    client.feedBytesForTest(QJsonDocument(notification).toJson(QJsonDocument::Compact) + "\n");
}

static void feedPermission(TestClient& client, qint64 requestId, const QString& sessionId,
                           const QString& toolCallId)
{
    QJsonObject toolCall;
    toolCall.insert("toolCallId", toolCallId);
    QJsonArray options;
    QJsonObject allowOnce;
    allowOnce.insert("optionId", "allow_once");
    allowOnce.insert("kind", "allow_once");
    options.append(allowOnce);
    QJsonObject allowAlways;
    allowAlways.insert("optionId", "allow_always");
    allowAlways.insert("kind", "allow_always");
    options.append(allowAlways);
    QJsonObject params;
    params.insert("sessionId", sessionId);
    params.insert("toolCall", toolCall);
    params.insert("options", options);
    QJsonObject request;
    request.insert("jsonrpc", "2.0");
    request.insert("id", QJsonValue(requestId));
    request.insert("method", "session/request_permission");
    request.insert("params", params);
    client.feedBytesForTest(QJsonDocument(request).toJson(QJsonDocument::Compact) + "\n");
}

static void feedConfig(TestClient& client, qint64 requestId, const QString& model)
{
    QJsonObject mode;
    mode.insert("id", "mode");
    mode.insert("currentValue", "ask");
    QJsonObject modelOption;
    modelOption.insert("id", "model");
    modelOption.insert("currentValue", model);
    QJsonObject result;
    result.insert("configOptions", QJsonArray() << mode << modelOption);
    client.feedBytesForTest(testResponseJson(requestId, result) + "\n");
}

static qint64 driveFunktion25Prompt(TestClient& client, const QString& sessionId)
{
    QJsonObject initialize;
    initialize.insert("protocolVersion", 1);
    client.feedBytesForTest(testResponseJson(testIdOf(client.lastSentForTest()), initialize) + "\n");
    QJsonObject session;
    session.insert("sessionId", sessionId);
    client.feedBytesForTest(testResponseJson(testIdOf(client.lastSentForTest()), session) + "\n");
    feedConfig(client, testIdOf(client.lastSentForTest()), "anden-model");
    feedConfig(client, testIdOf(client.lastSentForTest()), "mistral-5-0-flash");
    return testIdOf(client.lastSentForTest());
}

static void feedAgentText(TestClient& client, const QString& sessionId, const QString& text)
{
    QJsonObject content;
    content.insert("type", "text");
    content.insert("text", text);
    QJsonObject update;
    update.insert("sessionUpdate", "agent_message_chunk");
    update.insert("content", content);
    QJsonObject params;
    params.insert("sessionId", sessionId);
    params.insert("update", update);
    QJsonObject notification;
    notification.insert("jsonrpc", "2.0");
    notification.insert("method", "session/update");
    notification.insert("params", params);
    client.feedBytesForTest(QJsonDocument(notification).toJson(QJsonDocument::Compact) + "\n");
}

void TestTilladelsesdialog::initTestCase()
{
    opretTestSettingsSti("/skrynja-tst-settings-tilladelse");
}

void TestTilladelsesdialog::anmodning_parses_til_pendingPermission()
{
    TestClient client;
    injectTestModels(&client, this);
    client.setTestMode(true);
    QSignalSpy requested(&client, SIGNAL(permissionRequested()));
    client.feedBytesForTest(testReadFixture("fixture_tilladelse.ndjson"));
    QCOMPARE(requested.count(), 1);
    PermissionModel* model = client.permissionModel();
    QVERIFY(model->isPending());
    QVERIFY(!model->pendingPermission().isEmpty());
    QCOMPARE(model->requestId(), 100);
}

void TestTilladelsesdialog::options_liste_med_optionId()
{
    TestClient client;
    injectTestModels(&client, this);
    client.setTestMode(true);
    client.feedBytesForTest(testReadFixture("fixture_tilladelse.ndjson"));
    QVariantMap pending = client.permissionModel()->pendingPermission();
    QVariantList options = pending.value("options").toList();
    QCOMPARE(options.size(), 2);
    QCOMPARE(options.at(0).toMap().value("optionId").toString(), QString("allow"));
    QCOMPARE(options.at(1).toMap().value("optionId").toString(), QString("deny"));
    QCOMPARE(pending.value("toolCall").toMap().value("title").toString(), QString("Skriv fil"));
}

void TestTilladelsesdialog::svar_payload_selected_optionId()
{
    TestClient client;
    injectTestModels(&client, this);
    client.setTestMode(true);
    client.feedBytesForTest(testReadFixture("fixture_tilladelse.ndjson"));
    QVERIFY(client.answerPermission("allow"));
    QJsonObject o = testJsonObj(client.lastSentForTest());
    QCOMPARE(o.value("id").toVariant().toLongLong(), 100);
    QJsonObject outcome = o.value("result").toObject().value("outcome").toObject();
    QCOMPARE(outcome.value("outcome").toString(), QString("selected"));
    QCOMPARE(outcome.value("optionId").toString(), QString("allow"));
}

void TestTilladelsesdialog::normal_gui_allow_once_for_andre_tools_er_uendraet()
{
    QSettings s;
    s.remove("terminal/aktiv");
    s.sync();
    TestClient client;
    injectTestModels(&client, this);
    client.setTestMode(true);
    feedSession(client, "sess-normal");
    QJsonObject raw;
    raw.insert("filePath", "/tmp/funktion24.txt");
    feedToolCall(client, "sess-normal", "tc-edit", "edit", "edit", raw);
    feedPermission(client, 102, "sess-normal", "tc-edit");

    QVERIFY(!client.pendingPermission().contains("terminalPolicyAktiv"));
    QVERIFY(client.answerPermission("allow_once"));
    QJsonObject svar = testJsonObj(client.lastSentForTest());
    QJsonObject outcome = svar.value("result").toObject().value("outcome").toObject();
    QCOMPARE(outcome.value("outcome").toString(), QString("selected"));
    QCOMPARE(outcome.value("optionId").toString(), QString("allow_once"));
}

void TestTilladelsesdialog::afvisning_giver_outcome_cancelled()
{
    TestClient client;
    injectTestModels(&client, this);
    client.setTestMode(true);
    client.feedBytesForTest(testReadFixture("fixture_tilladelse.ndjson"));
    QVERIFY(client.declinePermission());
    QJsonObject o = testJsonObj(client.lastSentForTest());
    QJsonObject outcome = o.value("result").toObject().value("outcome").toObject();
    QCOMPARE(outcome.value("outcome").toString(), QString("cancelled"));
}

void TestTilladelsesdialog::ingen_dobbelt_svar()
{
    TestClient client;
    injectTestModels(&client, this);
    client.setTestMode(true);
    client.feedBytesForTest(testReadFixture("fixture_tilladelse.ndjson"));
    QCOMPARE(client.permissionModel()->requests(), 1);
    QVERIFY(client.answerPermission("allow"));
    QVERIFY(!client.answerPermission("deny"));
    QVERIFY(!client.declinePermission());
    int responseCount = 0;
    QList<QByteArray> sent = client.sentForTest();
    for (int i = 0; i < sent.size(); ++i) {
        QJsonObject o = testJsonObj(sent.at(i));
        if (o.contains("id") && o.value("id").toVariant().toLongLong() == 100 && o.contains("result"))
            ++responseCount;
    }
    QCOMPARE(responseCount, 1);
}

void TestTilladelsesdialog::fejl_paa_prompt_signaleres()
{
    TestClient client;
    injectTestModels(&client, this);
    client.setTestMode(true);
    QSignalSpy fejlSpy(&client, SIGNAL(agentError(QString)));
    client.sendSessionNew("/tmp");
    qint64 newId = testIdOf(client.lastSentForTest());
    QJsonObject newResult;
    newResult.insert("sessionId", "sess-1");
    client.feedBytesForTest(testResponseJson(newId, newResult) + "\n");
    client.sendSessionPrompt("Hej");
    qint64 promptId = testIdOf(client.lastSentForTest());
    client.feedBytesForTest(testErrorResponseJson(promptId, -32000, "prompt afbrudt") + "\n");
    QCOMPARE(client.lastError(), QString("prompt afbrudt"));
    QVERIFY2(fejlSpy.count() >= 1, "agentError ikke emitteret for fejl på session/prompt");
}

void TestTilladelsesdialog::ukendt_svar_id_signaleres()
{
    TestClient client;
    injectTestModels(&client, this);
    client.setTestMode(true);
    QSignalSpy fejlSpy(&client, SIGNAL(agentError(QString)));
    client.feedBytesForTest(testResponseJson(999, QJsonObject()) + "\n");
    QVERIFY2(fejlSpy.count() >= 1, "agentError ikke emitteret for ukendt svar-id");
}

void TestTilladelsesdialog::permissionRequested_forbundet_i_qml()
{
    QString qml = testReadSource("qml/harbour-skrynja-2.qml");
    QVERIFY(!qml.isEmpty());
    QVERIFY2(qml.contains("onPermissionRequested"), "permissionRequested ikke forbundet i QML");
    QVERIFY2(qml.contains("onAgentError"), "agentError ikke forbundet i QML");
}

void TestTilladelsesdialog::dialog_tjekker_svar_retvaerdi()
{
    QString qml = testReadSource("qml/pages/TilladelsesDialog.qml");
    QVERIFY(!qml.isEmpty());
    QVERIFY2(qml.contains("if (acp.answerPermission("), "dialog tjekker ikke answerPermission-returværdi");
    QVERIFY2(qml.contains("if (acp.declinePermission("), "dialog tjekker ikke declinePermission-returværdi");
}

void TestTilladelsesdialog::clientCapabilities_terminal_flag_udgaar_i_revideret_dialekt()
{
    QSettings s;
    s.remove("terminal/aktiv");
    s.sync();
    {
        TestClient client;
        injectTestModels(&client, this);
        QJsonObject cap0 = testInitializeParams(client).value("clientCapabilities").toObject();
        QCOMPARE(cap0.value("fs").toObject().value("available").toBool(), true);
        QVERIFY(!cap0.contains("terminal"));
    }
    s.setValue("terminal/aktiv", true);
    s.sync();
    {
        TestClient client;
        injectTestModels(&client, this);
        QJsonObject cap = testInitializeParams(client).value("clientCapabilities").toObject();
        QVERIFY2(!cap.contains("terminal"),
                 "latest vibe-acp bruger built-in bash/read_file; terminal-flaget må ikke annonceres");
        QVERIFY2(cap.value("fs").toObject().value("available").toBool(), "fs skal være tilgængelig");
        QCOMPARE(cap.value("fs").toObject().value("readTextFile").toBool(), false);
        QCOMPARE(cap.value("fs").toObject().value("writeTextFile").toBool(), false);
    }
    s.remove("terminal/aktiv");
    s.sync();
}

void TestTilladelsesdialog::terminal_kald_uden_godkendt_tilladelse_afvises()
{
    QSettings s;
    s.remove("terminal/aktiv");
    s.sync();

    TestClient client;
    injectTestModels(&client, this);
    client.setTestMode(true);
    feedSession(client, "sess-term");
    QJsonObject raw;
    raw.insert("command", "pwd");
    feedToolCall(client, "sess-term", "tc-t1", "bash", "execute", raw);
    feedPermission(client, 100, "sess-term", "tc-t1");

    QVERIFY(client.permissionModel()->isPending());
    QVERIFY2(!client.answerPermission("allow_once"),
             "bash-kald uden aktiveret enhedspolitik må ikke kunne tillades");
    QJsonObject svar = testJsonObj(client.lastSentForTest());
    QCOMPARE(svar.value("result").toObject().value("outcome").toObject()
             .value("outcome").toString(), QString("cancelled"));
}

void TestTilladelsesdialog::sparse_tilladelse_uden_tool_detaljer_afvises()
{
    QSettings s;
    s.setValue("terminal/aktiv", true);
    s.sync();

    TestClient client;
    injectTestModels(&client, this);
    client.setTestMode(true);
    feedSession(client, "sess-sparse");
    feedPermission(client, 101, "sess-sparse", "tc-uden-detaljer");

    QVERIFY(client.permissionModel()->isPending());
    QVERIFY2(!client.answerPermission("allow_once"),
             "en sparse tilladelse uden korreleret tool call må ikke godkendes");
    QJsonObject svar = testJsonObj(client.lastSentForTest());
    QCOMPARE(svar.value("result").toObject().value("outcome").toObject()
             .value("outcome").toString(), QString("cancelled"));
    s.remove("terminal/aktiv");
    s.sync();
}

void TestTilladelsesdialog::enhedsgate_kraever_praecis_maskinel_og_arkitektur()
{
    QVERIFY(TerminalPolicy::exactDevice("Jolla Phone 2026", "sailfishos",
                                        "aarch64-little_endian-lp64"));
    QVERIFY(TerminalPolicy::exactDevice("Jolla Phone 2026", "sailfishos", "arm64"));
    QVERIFY(!TerminalPolicy::exactDevice("Jolla Phone 2025", "sailfishos", "aarch64"));
    QVERIFY(!TerminalPolicy::exactDevice("Jolla Phone 2026", "debian", "aarch64"));
    QVERIFY(!TerminalPolicy::exactDevice("Jolla Phone 2026", "sailfishos", "x86_64"));
    QVERIFY(!TerminalPolicy::exactDevice("aarch64", "sailfishos", "aarch64"));
}

void TestTilladelsesdialog::enhedsgate_kraever_maalt_jolla_jp2601_identitet()
{
    QJsonObject identitet;
    identitet.insert("model", "MT6858");
    identitet.insert("os_id", "sailfishos");
    identitet.insert("abi", "aarch64-little_endian-lp64");
    identitet.insert("brand", "Jolla");
    identitet.insert("device", "JP2601");
    identitet.insert("manufacturer", "Jolla");
    identitet.insert("product_model", "JP2601");
    identitet.insert("hardware", "mt6858");
    identitet.insert("compatible", "mediatek,MT6858");
    QVERIFY(TerminalPolicy::exactDevice(identitet));
    QVERIFY(!TerminalPolicy::exactDevice("MT6858", "sailfishos", "aarch64"));

    const QStringList paakraevede = QStringList()
        << "brand" << "device" << "manufacturer" << "product_model" << "hardware" << "compatible";
    for (int i = 0; i < paakraevede.size(); ++i) {
        QJsonObject mangler = identitet;
        mangler.remove(paakraevede.at(i));
        QVERIFY2(!TerminalPolicy::exactDevice(mangler), qPrintable(paakraevede.at(i)));
    }

    QJsonObject forkertBrand = identitet;
    forkertBrand.insert("brand", "Anden");
    QVERIFY(!TerminalPolicy::exactDevice(forkertBrand));
    QJsonObject forkertDevice = identitet;
    forkertDevice.insert("device", "JP2602");
    QVERIFY(!TerminalPolicy::exactDevice(forkertDevice));
    QJsonObject forkertCompatible = identitet;
    forkertCompatible.insert("compatible", "mediatek,MT6857");
    QVERIFY(!TerminalPolicy::exactDevice(forkertCompatible));
    QJsonObject forkertOs = identitet;
    forkertOs.insert("os_id", "debian");
    QVERIFY(!TerminalPolicy::exactDevice(forkertOs));
    QJsonObject forkertAbi = identitet;
    forkertAbi.insert("abi", "x86_64-little_endian-lp64");
    QVERIFY(!TerminalPolicy::exactDevice(forkertAbi));
}

void TestTilladelsesdialog::read_only_allowlist_afviser_shell_og_skrivekommandoer()
{
    QVERIFY(TerminalPolicy::commandAllowed("pwd"));
    QVERIFY(TerminalPolicy::commandAllowed("git status --short"));
    QVERIFY(TerminalPolicy::commandAllowed("git log --oneline"));
    QVERIFY(TerminalPolicy::commandAllowed("gh pr list"));
    QVERIFY(!TerminalPolicy::commandAllowed("pwd; git push"));
    QVERIFY(!TerminalPolicy::commandAllowed("pwd && ls"));
    QVERIFY(!TerminalPolicy::commandAllowed("rm -rf /tmp/xxx"));
    QVERIFY(!TerminalPolicy::commandAllowed("git push"));
    QVERIFY(!TerminalPolicy::commandAllowed("make"));
    QVERIFY(!TerminalPolicy::commandAllowed("qmake"));
    QVERIFY(!TerminalPolicy::commandAllowed("pkcon install-local x.rpm"));
}

void TestTilladelsesdialog::korreleret_bash_allow_once_accepteres()
{
    TestClient client;
    injectTestModels(&client, this);
    client.setTerminalPolicyAktiv(true);
    feedSession(client, "sess-bash");
    QJsonObject raw;
    raw.insert("command", "pwd");
    feedToolCall(client, "sess-bash", "tc-bash", "bash", "execute", raw);
    feedPermission(client, 110, "sess-bash", "tc-bash");
    QVariantMap pending = client.pendingPermission();
    QCOMPARE(pending.value("toolCall").toMap().value("rawInput").toMap()
             .value("command").toString(), QString("pwd"));
    QCOMPARE(pending.value("options").toList().size(), 1);
    QCOMPARE(pending.value("terminalPolicyAktiv").toBool(), true);
    QVERIFY(client.answerPermission("allow_once"));
    QJsonObject svar = testJsonObj(client.lastSentForTest());
    QCOMPARE(svar.value("result").toObject().value("outcome").toObject()
             .value("optionId").toString(), QString("allow_once"));
}

void TestTilladelsesdialog::korreleret_read_file_allow_once_accepteres()
{
    QTemporaryDir mappe;
    QVERIFY(mappe.isValid());
    const QString sti = mappe.path() + "/funktion25.txt";
    QFile fil(sti);
    QVERIFY(fil.open(QIODevice::WriteOnly | QIODevice::Text));
    fil.write("funktion 25 OK\n");
    fil.close();

    TestClient client;
    injectTestModels(&client, this);
    client.setTerminalPolicyAktiv(true);
    client.setTerminalApprovedRoot(mappe.path());
    feedSession(client, "sess-read");
    QJsonObject raw;
    raw.insert("filePath", sti);
    raw.insert("offset", QJsonValue::Null);
    raw.insert("limit", 2000);
    feedToolCall(client, "sess-read", "tc-read", "read_file", "read", raw);
    feedPermission(client, 111, "sess-read", "tc-read");
    QVERIFY(client.answerPermission("allow_once"));
}

void TestTilladelsesdialog::allow_always_og_dubletanmodning_afvises()
{
    TestClient always;
    injectTestModels(&always, this);
    always.setTerminalPolicyAktiv(true);
    feedSession(always, "sess-always");
    QJsonObject raw;
    raw.insert("command", "pwd");
    feedToolCall(always, "sess-always", "tc-always", "bash", "execute", raw);
    feedPermission(always, 112, "sess-always", "tc-always");
    QVERIFY(!always.answerPermission("allow_always"));
    QCOMPARE(testJsonObj(always.lastSentForTest()).value("result").toObject()
             .value("outcome").toObject().value("outcome").toString(), QString("cancelled"));

    TestClient dublet;
    injectTestModels(&dublet, this);
    dublet.setTerminalPolicyAktiv(true);
    feedSession(dublet, "sess-dublet");
    feedToolCall(dublet, "sess-dublet", "tc-dublet", "bash", "execute", raw);
    feedPermission(dublet, 113, "sess-dublet", "tc-dublet");
    QVERIFY(dublet.answerPermission("allow_once"));
    feedPermission(dublet, 114, "sess-dublet", "tc-dublet");
    QVERIFY(!dublet.answerPermission("allow_once"));
    QCOMPARE(testJsonObj(dublet.lastSentForTest()).value("result").toObject()
             .value("outcome").toObject().value("outcome").toString(), QString("cancelled"));
}

void TestTilladelsesdialog::output_foer_tilladelse_afvises()
{
    TestClient client;
    injectTestModels(&client, this);
    client.setTerminalPolicyAktiv(true);
    feedSession(client, "sess-output");
    QJsonObject raw;
    raw.insert("command", "pwd");
    feedToolCall(client, "sess-output", "tc-output", "bash", "execute", raw);
    QSignalSpy violation(&client, SIGNAL(terminalPolicyViolation(QString)));
    feedToolUpdate(client, "sess-output", "tc-output", "bash", "execute", "in_progress",
                   QJsonObject(), "/tmp/foer-tilladelse\n");
    QVERIFY(violation.count() >= 1);
    feedPermission(client, 115, "sess-output", "tc-output");
    QVERIFY(!client.answerPermission("allow_once"));
    QCOMPARE(testJsonObj(client.lastSentForTest()).value("result").toObject()
             .value("outcome").toObject().value("outcome").toString(), QString("cancelled"));
}

void TestTilladelsesdialog::uventet_tool_og_sti_afvises()
{
    QTemporaryDir mappe;
    QVERIFY(mappe.isValid());
    const QString sti = mappe.path() + "/laes-mig.txt";
    QFile fil(sti);
    QVERIFY(fil.open(QIODevice::WriteOnly | QIODevice::Text));
    fil.write("ok\n");
    fil.close();
    TerminalPolicy policy;
    policy.setApprovedRoot(mappe.path());
    QVERIFY(policy.pathAllowed(sti));
    QVERIFY(!policy.pathAllowed(mappe.path() + "/mangler.txt"));
    QVERIFY(!policy.pathAllowed("/etc/passwd"));

    QJsonObject meta;
    meta.insert("tool_name", "bash");
    QJsonObject raw;
    raw.insert("command", "pwd; git push");
    QJsonObject tool;
    tool.insert("toolCallId", "tc-uventet");
    tool.insert("kind", "execute");
    tool.insert("_meta", meta);
    tool.insert("rawInput", raw);
    QString reason;
    QVERIFY(!policy.validateToolCall(tool, reason));
    QVERIFY(!reason.isEmpty());

    meta.insert("tool_name", "read_file");
    raw = QJsonObject();
    raw.insert("filePath", "/etc/passwd");
    raw.insert("offset", QJsonValue::Null);
    raw.insert("limit", 2000);
    tool.insert("kind", "read");
    tool.insert("_meta", meta);
    tool.insert("rawInput", raw);
    QVERIFY(!policy.validateToolCall(tool, reason));
}

void TestTilladelsesdialog::funktion25_selvtest_kraever_to_uafhaengige_tilladelser()
{
    QTemporaryDir mappe;
    QVERIFY(mappe.isValid());
    const QString sti = mappe.path() + "/funktion25.txt";
    TestClient client;
    injectTestModels(&client, this);
    TestSelfTest selftest(&client);
    selftest.setTerminalModus(true);
    selftest.setFilSti(sti);
    QSignalSpy finished(&selftest, SIGNAL(finished(int)));
    selftest.start(SelfTest::funktion25Prompt(sti), mappe.path() + "/verdict.json");
    const qint64 promptId = driveFunktion25Prompt(client, "sess-f25");

    QJsonObject bashRaw;
    bashRaw.insert("command", "pwd");
    feedToolCall(client, "sess-f25", "tc-f25-bash", "bash", "execute", bashRaw);
    feedPermission(client, 120, "sess-f25", "tc-f25-bash");
    QJsonObject bashOutput;
    bashOutput.insert("stdout", "/tmp\n");
    bashOutput.insert("stderr", "");
    bashOutput.insert("truncated", false);
    feedToolUpdate(client, "sess-f25", "tc-f25-bash", "bash", "execute", "completed",
                   bashOutput, QString());

    QJsonObject readRaw;
    readRaw.insert("filePath", sti);
    readRaw.insert("offset", QJsonValue::Null);
    readRaw.insert("limit", 2000);
    feedToolCall(client, "sess-f25", "tc-f25-read", "read_file", "read", readRaw);
    feedPermission(client, 121, "sess-f25", "tc-f25-read");
    QJsonObject readOutput;
    readOutput.insert("filePath", sti);
    readOutput.insert("content", "funktion 25 OK\n");
    readOutput.insert("numLines", 1);
    feedToolUpdate(client, "sess-f25", "tc-f25-read", "read_file", "read", "completed",
                   readOutput, QString());
    feedAgentText(client, "sess-f25", "Funktion 25 OK");
    QJsonObject promptResult;
    promptResult.insert("stopReason", "end_turn");
    client.feedBytesForTest(testResponseJson(promptId, promptResult) + "\n");

    QCOMPARE(finished.count(), 1);
    QCOMPARE(finished.first().first().toInt(), 0);
    const QJsonObject verdict = selftest.verdict();
    QCOMPARE(verdict.value("resultat").toString(), QString("pass"));
    QCOMPARE(verdict.value("funktion").toString(), QString("terminal_tilladelse_på_enhed"));
    QCOMPARE(verdict.value("tilladelser").toArray().size(), 2);
    QCOMPARE(verdict.value("terminal_completed").toBool(), true);
    QCOMPARE(verdict.value("read_file_completed").toBool(), true);
    QCOMPARE(verdict.value("fil_laest").toBool(), true);
    QCOMPARE(verdict.value("output_foer_tilladelse").toBool(), false);
    QCOMPARE(verdict.value("terminal_capability_annonceret").toBool(), false);
    const QJsonObject identitet = verdict.value("maskinel_identitet").toObject();
    QVERIFY(identitet.contains("model"));
    QVERIFY(identitet.contains("brand"));
    QVERIFY(identitet.contains("device"));
    QVERIFY(identitet.contains("manufacturer"));
    QVERIFY(identitet.contains("product_model"));
    QVERIFY(identitet.contains("hardware"));
    QVERIFY(identitet.contains("compatible"));
}

void TestTilladelsesdialog::funktion25_selvtest_afviser_output_foer_tilladelse()
{
    QTemporaryDir mappe;
    QVERIFY(mappe.isValid());
    const QString sti = mappe.path() + "/funktion25.txt";
    TestClient client;
    injectTestModels(&client, this);
    TestSelfTest selftest(&client);
    selftest.setTerminalModus(true);
    selftest.setFilSti(sti);
    QSignalSpy finished(&selftest, SIGNAL(finished(int)));
    selftest.start(SelfTest::funktion25Prompt(sti), mappe.path() + "/verdict.json");
    driveFunktion25Prompt(client, "sess-f25-output");
    QJsonObject raw;
    raw.insert("command", "pwd");
    feedToolCall(client, "sess-f25-output", "tc-f25-output", "bash", "execute", raw);
    feedToolUpdate(client, "sess-f25-output", "tc-f25-output", "bash", "execute", "in_progress",
                   QJsonObject(), "/tmp/foer-tilladelse\n");
    QCOMPARE(finished.count(), 1);
    QCOMPARE(finished.first().first().toInt(), 1);
    QCOMPARE(selftest.verdict().value("resultat").toString(), QString("fail"));
    QCOMPARE(selftest.verdict().value("output_foer_tilladelse").toBool(), true);
}

void TestTilladelsesdialog::funktion25_selvtest_afviser_uventet_tool()
{
    QTemporaryDir mappe;
    QVERIFY(mappe.isValid());
    const QString sti = mappe.path() + "/funktion25.txt";
    TestClient client;
    injectTestModels(&client, this);
    TestSelfTest selftest(&client);
    selftest.setTerminalModus(true);
    selftest.setFilSti(sti);
    QSignalSpy finished(&selftest, SIGNAL(finished(int)));
    selftest.start(SelfTest::funktion25Prompt(sti), mappe.path() + "/verdict.json");
    driveFunktion25Prompt(client, "sess-f25-tool");
    QJsonObject raw;
    raw.insert("filePath", sti);
    raw.insert("content", "uønsket");
    feedToolCall(client, "sess-f25-tool", "tc-f25-edit", "edit", "edit", raw);
    QCOMPARE(finished.count(), 1);
    QCOMPARE(finished.first().first().toInt(), 1);
    QCOMPARE(selftest.verdict().value("resultat").toString(), QString("fail"));
}

void TestTilladelsesdialog::optagelseoprindelse_bruger_exact_enhedsspaerre()
{
    const QString kilde = testReadSource("kilder/acpoptagelse.cpp");
    QVERIFY(kilde.contains("Konfiguration::instance()->exactDevicePresent()"));
    QVERIFY(testReadSource("kilder/konfiguration.cpp").contains("bool Konfiguration::exactDevicePresent() const"));
}

void TestTilladelsesdialog::funktion25_flagkombination_afvises()
{
    QVERIFY(testReadSource("kilder/main.cpp").contains("terminalTest && skaermbilledeTest"));
}

void TestTilladelsesdialog::funktion25_enhedsautomatisering_koerer_isolerede_proever()
{
    QProcess proces;
    proces.setWorkingDirectory(testRepoRoot());
    proces.start("python3", QStringList() << "tests/proeve_funktion25_enhedsautomatisering.py");
    QVERIFY(proces.waitForFinished(120000));
    const QByteArray output = proces.readAllStandardOutput() + proces.readAllStandardError();
    QCOMPARE(proces.exitCode(), 0);
    QVERIFY2(output.contains("FUNKTION25_ENHEDSAUTOMATISERING_OK"), output.constData());
}

void TestTilladelsesdialog::hemmelighedsfilter_fanger_token_lignende_strenge_i_log()
{
    QVERIFY(testReadSource("tests/acp_dialektprøve.cpp").contains("Hemmelighedsfilter::filtrer"));
    QString sti = QDir::tempPath() + "/skrynja-tst-hemmelighedsfilter.log";
    QFile::remove(sti);
    LogFile::instance()->setLogPath(sti);
    const QString ghToken = QString("ghp_") + "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
    const QString githubToken = QString("github_pat_") + "11ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789abcdefghij";
    const QString slackToken = QString("xox") + "b-123456789012-abcdefghijklmnop";
    const QString skToken = QString("sk-") + "proj-abcdefghijklmnopqrstuvwxyz012345";
    LogFile::instance()->writeLine("agent svarede med token " + ghToken + " her");
    LogFile::instance()->writeLine("almindelig loglinje uden hemmeligheder");
    LogFile::instance()->writeLine("Bearer eyJhbGciOiJIUzI1NiJ9.eyJzdWIiOiIxMjM0In0.dummysig");
    LogFile::instance()->writeLine(githubToken);
    LogFile::instance()->writeLine(slackToken);
    LogFile::instance()->writeLine(skToken);
    LogFile::instance()->writeLine("MISTRAL_API_KEY=hemmelig-testvaerdi");
    QFile f(sti);
    QVERIFY(f.open(QIODevice::ReadOnly));
    QString log = QString::fromUtf8(f.readAll());
    f.close();
    QVERIFY2(!log.contains(ghToken), "ghp_-token blev logget råt");
    QVERIFY2(!log.contains("eyJhbGciOiJIUzI1NiJ9"), "JWT-lignende token blev logget råt");
    QVERIFY2(!log.contains(githubToken), "github_pat_-token blev logget råt");
    QVERIFY2(!log.contains(slackToken), "Slack-token blev logget råt");
    QVERIFY2(!log.contains(skToken), "sk-proj-token blev logget råt");
    QVERIFY2(!log.contains("hemmelig-testvaerdi"), "navngiven API-nøgle blev logget råt");
    QVERIFY2(log.contains("almindelig loglinje uden hemmeligheder"), "almindelige linjer skal ikke filtreres");
    QFile::remove(sti);
}

#include "proeve_tilladelsesdialog.moc"
