#include <QtTest/QtTest>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>

#include "acpclient.h"
#include "acpoptagelse.h"
#include "acpmessage.h"
#include "acpframereader.h"
#include "acpprotokol.h"
#include "logfile.h"
#include "testregistrering.h"

class TestAcpRygrad : public QObject
{
    Q_OBJECT
private slots:
    void rygrad_fixture_hoved();
    void rygrad_sammenklaebning();
    void rygrad_ugyldig_ruller_tilbage();
    void rygrad_utf8_ugyldig();
    void rygrad_crlf();
    void rygrad_flere_paa_en_linje();
    void rygrad_cap_droppes();
    void rygrad_hale_ved_eof();
    void besked_id_korrelation();
    void lineDropped_logges_i_produktion();
    void haleReady_logges_i_produktion();
    void afskaaren_hale_logges();
    void besked_id_korrelation_mod_fixture_wireformat();
    void alle_metoder_er_konstanter();
    void acp_sessionoptagelser_giver_forventede_signaler();
    void acp_sessionoptagelse_import_sanerer_og_beholder_signaler();
    void acp_optagelse_skriver_enhedsfixture_uden_privatinformation();
    void acp_optagelse_skrivefejl_returnerer_false();
    void acp_optagelse_genkender_aarch64_og_arm64();
    void acp_optagelse_har_komplet_qvariant_type();
private:
    QString logFil(const QString& navn);
};

REGISTER_TEST(TestAcpRygrad)

void TestAcpRygrad::rygrad_fixture_hoved()
{
    TestFrameReader reader;
    QSignalSpy klar(&reader, SIGNAL(messageReady(QByteArray)));
    QSignalSpy droppet(&reader, SIGNAL(lineDropped(QByteArray,QString)));
    reader.feedBytesForTest(testReadFixture("fixture_rygrad.ndjson"));
    QCOMPARE(klar.count(), 5);
    QCOMPARE(droppet.count(), 0);
    for (int i = 0; i < klar.count(); ++i) {
        QByteArray line = klar.at(i).at(0).toByteArray();
        QJsonParseError err;
        QJsonDocument doc = QJsonDocument::fromJson(line, &err);
        QCOMPARE(err.error, QJsonParseError::NoError);
        QVERIFY(doc.isObject());
    }
}

void TestAcpRygrad::rygrad_sammenklaebning()
{
    TestFrameReader reader;
    QSignalSpy klar(&reader, SIGNAL(messageReady(QByteArray)));
    QSignalSpy droppet(&reader, SIGNAL(lineDropped(QByteArray,QString)));
    QByteArray data = testReadFixture("fixture_rygrad_sammenklæbning.ndjson");
    QVERIFY(!data.isEmpty());
    for (int i = 0; i < data.size(); i += 7)
        reader.feedBytesForTest(data.mid(i, 7));
    QCOMPARE(droppet.count(), 0);
    QCOMPARE(klar.count(), 3);
    QByteArray first = klar.at(0).at(0).toByteArray();
    QVERIFY(first.contains("\"id\":10"));
    QJsonParseError err;
    QVERIFY(QJsonDocument::fromJson(first, &err).isObject());
    QCOMPARE(err.error, QJsonParseError::NoError);
}

void TestAcpRygrad::rygrad_ugyldig_ruller_tilbage()
{
    TestFrameReader reader;
    QSignalSpy klar(&reader, SIGNAL(messageReady(QByteArray)));
    QSignalSpy droppet(&reader, SIGNAL(lineDropped(QByteArray,QString)));
    reader.feedBytesForTest(testReadFixture("fixture_rygrad_ugyldig.ndjson"));
    QCOMPARE(klar.count(), 3);
    QCOMPARE(droppet.count(), 2);
    reader.feedBytesForTest("{\"jsonrpc\":\"2.0\",\"id\":3,\"result\":{}}\n");
    QCOMPARE(klar.count(), 4);
    QCOMPARE(droppet.count(), 2);
}

void TestAcpRygrad::rygrad_utf8_ugyldig()
{
    TestFrameReader reader;
    QSignalSpy klar(&reader, SIGNAL(messageReady(QByteArray)));
    QSignalSpy droppet(&reader, SIGNAL(lineDropped(QByteArray,QString)));
    QByteArray data = testReadFixture("fixture_rygrad_utf8_ugyldig.ndjson");
    QVERIFY(!data.isEmpty());
    reader.feedBytesForTest(data);
    QCOMPARE(klar.count(), 2);
    QCOMPARE(droppet.count(), 1);
    QCOMPARE(droppet.at(0).at(1).toString(), QString("ugyldig utf-8"));
}

void TestAcpRygrad::rygrad_crlf()
{
    TestFrameReader reader;
    QSignalSpy klar(&reader, SIGNAL(messageReady(QByteArray)));
    reader.feedBytesForTest("{\"a\":1}\r\n{\"b\":2}\r\n");
    QCOMPARE(klar.count(), 2);
    for (int i = 0; i < klar.count(); ++i)
        QVERIFY(!klar.at(i).at(0).toByteArray().contains('\r'));
}

void TestAcpRygrad::rygrad_flere_paa_en_linje()
{
    TestFrameReader reader;
    QSignalSpy klar(&reader, SIGNAL(messageReady(QByteArray)));
    reader.feedBytesForTest("{\"a\":1}{\"b\":2}\n");
    QCOMPARE(klar.count(), 2);
    QCOMPARE(QJsonDocument::fromJson(klar.at(0).at(0).toByteArray()).object().value("a").toInt(), 1);
    QCOMPARE(QJsonDocument::fromJson(klar.at(1).at(0).toByteArray()).object().value("b").toInt(), 2);
}

void TestAcpRygrad::rygrad_cap_droppes()
{
    TestFrameReader reader;
    reader.setCap(16);
    QSignalSpy klar(&reader, SIGNAL(messageReady(QByteArray)));
    QSignalSpy droppet(&reader, SIGNAL(lineDropped(QByteArray,QString)));
    QByteArray longLine = "{\"tekst\":\"denne linje er alt for lang til cap\"}";
    reader.feedBytesForTest(longLine + "\n{\"ok\":1}\n");
    QCOMPARE(droppet.count(), 1);
    QCOMPARE(droppet.at(0).at(1).toString(), QString("cap"));
    QCOMPARE(klar.count(), 1);
}

void TestAcpRygrad::rygrad_hale_ved_eof()
{
    TestFrameReader reader;
    QSignalSpy klar(&reader, SIGNAL(messageReady(QByteArray)));
    QSignalSpy hale(&reader, SIGNAL(haleReady(QByteArray)));
    reader.feedBytesForTest("{\"delvis\":1");
    QCOMPARE(klar.count(), 0);
    reader.eofForTest();
    QCOMPARE(hale.count(), 1);
    QCOMPARE(hale.at(0).at(0).toByteArray(), QByteArray("{\"delvis\":1"));
    QCOMPARE(klar.count(), 0);
}

void TestAcpRygrad::besked_id_korrelation()
{
    QJsonObject params;
    params.insert("protocolVersion", 1);
    AcpMessage request = AcpMessage::request(7, "session/prompt", params);
    bool ok = false;
    AcpMessage read = AcpMessage::fraJson(request.tilJson(), &ok);
    QVERIFY(ok);
    QCOMPARE(read.type(), AcpMessage::Request);
    QVERIFY(read.hasId());
    QCOMPARE(read.id(), 7);
    QCOMPARE(read.method(), QString("session/prompt"));
    QCOMPARE(read.params().value("protocolVersion").toInt(), 1);

    AcpMessage response = AcpMessage::response(7, QJsonValue(42));
    AcpMessage responseRead = AcpMessage::fraJson(response.tilJson(), &ok);
    QVERIFY(ok);
    QCOMPARE(responseRead.type(), AcpMessage::Response);
    QCOMPARE(responseRead.id(), 7);
    QCOMPARE(responseRead.result().toInt(), 42);
    QVERIFY(!responseRead.isError());

    AcpMessage error = AcpMessage::errorResponse(9, -32601, "ukendt metode");
    AcpMessage errorRead = AcpMessage::fraJson(error.tilJson(), &ok);
    QVERIFY(ok);
    QCOMPARE(errorRead.type(), AcpMessage::Response);
    QVERIFY(errorRead.isError());
    QCOMPARE(errorRead.error().value("code").toInt(), -32601);

    AcpMessage notif = AcpMessage::notification("end_turn", QJsonObject());
    QVERIFY(!notif.hasId());
    AcpMessage notificationRead = AcpMessage::fraJson(notif.tilJson(), &ok);
    QVERIFY(ok);
    QCOMPARE(notificationRead.type(), AcpMessage::Notification);
    QCOMPARE(notificationRead.method(), QString("end_turn"));

    AcpMessage::fraJson("ikke json overhovedet", &ok);
    QVERIFY(!ok);
}

QString TestAcpRygrad::logFil(const QString& navn)
{
    QStandardPaths::setTestModeEnabled(true);
    QString path = QDir::tempPath() + "/skrynja-tst-logfil-" + navn + "/skrynja-2.log";
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile::remove(path);
    LogFile::instance()->setLogPath(path);
    return path;
}

QString readAll(const QString& path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return QString();
    return QString::fromUtf8(f.readAll());
}

void TestAcpRygrad::lineDropped_logges_i_produktion()
{
    QString path = logFil("linedropped");
    TestClient client;
    injectTestModels(&client, this);
    client.setTestMode(true);
    QByteArray stor(AcpFrameReader::standardCap() + 100, 'x');
    client.feedBytesForTest(stor + "\n");
    QString log = readAll(path);
    QVERIFY2(log.contains("lineDropped"), qPrintable(log));
    QVERIFY2(log.contains("cap"), qPrintable(log));
}

void TestAcpRygrad::haleReady_logges_i_produktion()
{
    QString path = logFil("haleready");
    TestClient client;
    injectTestModels(&client, this);
    client.setTestMode(true);
    client.feedBytesForTest("{\"jsonrpc\":\"2.0\",\"id\":9,\"resu");
    client.eofForTest();
    QString log = readAll(path);
    QVERIFY2(log.contains("haleReady"), qPrintable(log));
}

void TestAcpRygrad::afskaaren_hale_logges()
{
    QString path = logFil("afskaaren-hale");
    TestClient client;
    injectTestModels(&client, this);
    client.setTestMode(true);
    client.feedBytesForTest("{\"foo\":1}\n");
    QString log = readAll(path);
    QVERIFY2(log.contains("kasseret hale"), qPrintable(log));
}

void TestAcpRygrad::besked_id_korrelation_mod_fixture_wireformat()
{
    QByteArray data = testReadFixture("fixture_rygrad.ndjson");
    QVERIFY(!data.isEmpty());
    QList<QByteArray> linjer = data.split('\n');
    int talt = 0;
    for (int i = 0; i < linjer.size(); ++i) {
        if (linjer.at(i).trimmed().isEmpty())
            continue;
        QJsonObject wire = QJsonDocument::fromJson(linjer.at(i)).object();
        bool ok = false;
        AcpMessage besked = AcpMessage::fraJson(linjer.at(i), &ok);
        QVERIFY(ok);
        if (wire.contains("id")) {
            QVERIFY(besked.hasId());
            QCOMPARE(besked.id(), wire.value("id").toVariant().toLongLong());
        }
        if (wire.contains("method"))
            QCOMPARE(besked.method(), wire.value("method").toString());
        ++talt;
    }
    QCOMPARE(talt, 5);
}

void TestAcpRygrad::alle_metoder_er_konstanter()
{
    QStringList metoder;
    metoder << "initialize" << "session/new" << "session/load" << "session/prompt"
            << "session/cancel" << "session/update" << "session/set_config_option"
            << "session/request_permission" << "end_turn";
    QString protokol = testReadSource("kilder/acpprotokol.cpp");
    QVERIFY(!protokol.isEmpty());
    QDir srcDir(testRepoRoot() + "/kilder");
    QStringList filer = srcDir.entryList(QStringList() << "*.cpp" << "*.h", QDir::Files);
    for (int m = 0; m < metoder.size(); ++m) {
        QCOMPARE(protokol.count("\"" + metoder.at(m) + "\""), 1);
        for (int i = 0; i < filer.size(); ++i) {
            if (filer.at(i) == "acpprotokol.cpp" || filer.at(i) == "acpprotokol.h")
                continue;
            QString src = testReadSource("kilder/" + filer.at(i));
            QVERIFY2(!src.contains("\"" + metoder.at(m) + "\""),
                     qPrintable("metode-literal uden for AcpProtokol i " + filer.at(i) + ": " + metoder.at(m)));
        }
    }

    QStringList kendte;
    kendte << AcpProtokol::kInitialize << AcpProtokol::kSessionNew << AcpProtokol::kSessionLoad
           << AcpProtokol::kSessionPrompt << AcpProtokol::kSessionCancel << AcpProtokol::kSessionUpdate
           << AcpProtokol::kSetConfigOption << AcpProtokol::kRequestPermission << AcpProtokol::kEndTurn;
    TestFrameReader reader;
    QSignalSpy klar(&reader, SIGNAL(messageReady(QByteArray)));
    reader.feedBytesForTest(testReadFixture("fixture_rygrad.ndjson"));
    QVERIFY(klar.count() > 0);
    for (int i = 0; i < klar.count(); ++i) {
        bool ok = false;
        AcpMessage besked = AcpMessage::fraJson(klar.at(i).at(0).toByteArray(), &ok);
        QVERIFY(ok);
        if (besked.type() == AcpMessage::Request || besked.type() == AcpMessage::Notification)
            QVERIFY2(kendte.contains(besked.method()),
                     qPrintable("ukendt metode i fixture: " + besked.method()));
    }
}

void TestAcpRygrad::acp_sessionoptagelser_giver_forventede_signaler()
{
    QDir mappe(testRepoRoot() + "/tests/fixtures/acp_sessioner");
    QStringList filer = mappe.entryList(QStringList() << "*.json", QDir::Files, QDir::Name);
    QVERIFY2(!filer.isEmpty(), "ingen ACP-sessionfixtures findes");
    for (int f = 0; f < filer.size(); ++f) {
        QFile fil(mappe.filePath(filer.at(f)));
        QVERIFY2(fil.open(QIODevice::ReadOnly), qPrintable(filer.at(f)));
        QJsonObject fixture = QJsonDocument::fromJson(fil.readAll()).object();
        QString oprindelse = fixture.value("oprindelse").toString();
        QVERIFY2(oprindelse == "syntetisk" || oprindelse == "sandkasse" || oprindelse == "enhed",
                 qPrintable("manglende oprindelse i " + filer.at(f)));
        if (oprindelse == "enhed")
            QCOMPARE(fixture.value("maskinel").toString(), QString("Jolla Phone 2026"));

        AcpProtokol protokol;
        QJsonArray forespoergsler = fixture.value("klientforespørgsler").toArray();
        for (int i = 0; i < forespoergsler.size(); ++i) {
            QJsonObject forespoergsel = forespoergsler.at(i).toObject();
            qint64 forventetId = forespoergsel.value("id").toVariant().toLongLong();
            QCOMPARE(protokol.registerRequest(forespoergsel.value("metode").toString()), forventetId);
        }

        QSignalSpy initialiseret(&protokol, SIGNAL(initializeResponded(QJsonObject)));
        QSignalSpy session(&protokol, SIGNAL(sessionEstablished(QString,bool)));
        QSignalSpy konfiguration(&protokol, SIGNAL(configOptionResponded(QJsonObject)));
        QSignalSpy tilladelse(&protokol, SIGNAL(permissionRequestReceived(qint64,QJsonObject)));
        QSignalSpy tekst(&protokol, SIGNAL(agentMessageChunk(QString)));
        QSignalSpy prompt(&protokol, SIGNAL(promptResponded(QString)));
        QSignalSpy runde(&protokol, SIGNAL(roundEnded()));
        QStringList parsefejl;
        TestFrameReader reader;
        QObject::connect(&reader, &AcpFrameReader::messageReady, [&](const QByteArray& line) {
            bool ok = false;
            AcpMessage besked = AcpMessage::fraJson(line, &ok);
            if (!ok) {
                parsefejl.append(QString::fromUtf8(line.left(80)));
                return;
            }
            protokol.handleMessage(besked);
        });

        QJsonArray chunks = fixture.value("chunks").toArray();
        QVERIFY2(!chunks.isEmpty(), qPrintable("ingen chunks i " + filer.at(f)));
        for (int c = 0; c < chunks.size(); ++c) {
            QByteArray data;
            QJsonArray beskeder = chunks.at(c).toArray();
            for (int m = 0; m < beskeder.size(); ++m)
                data.append(QJsonDocument(beskeder.at(m).toObject()).toJson(QJsonDocument::Compact) + "\n");
            for (int pos = 0; pos < data.size(); pos += 3)
                reader.feedBytesForTest(data.mid(pos, 3));
        }
        QVERIFY2(parsefejl.isEmpty(), qPrintable(parsefejl.join(", ")));

        QMap<QString, int> faktisk;
        faktisk.insert("initializeResponded", initialiseret.count());
        faktisk.insert("sessionEstablished", session.count());
        faktisk.insert("configOptionResponded", konfiguration.count());
        faktisk.insert("permissionRequestReceived", tilladelse.count());
        faktisk.insert("agentMessageChunk", tekst.count());
        faktisk.insert("promptResponded", prompt.count());
        faktisk.insert("roundEnded", runde.count());
        QJsonObject forventet = fixture.value("forventede_signaler").toObject();
        QCOMPARE(faktisk.size(), forventet.size());
        for (QMap<QString, int>::const_iterator it = faktisk.constBegin(); it != faktisk.constEnd(); ++it)
            QCOMPARE(it.value(), forventet.value(it.key()).toInt());
        if (session.count() > 0)
            QVERIFY(!session.at(0).at(0).toString().isEmpty());
        if (prompt.count() > 0)
            QVERIFY(!prompt.at(0).at(0).toString().isEmpty());
    }
}

void TestAcpRygrad::acp_sessionoptagelse_import_sanerer_og_beholder_signaler()
{
    QTemporaryDir midlertidig;
    QVERIFY(midlertidig.isValid());
    QString chunksMappe = midlertidig.filePath("chunks");
    QVERIFY(QDir().mkpath(chunksMappe));
    QString hemmelig = "ghp_" + QString(32, 'A');
    QByteArray json = R"JSON([
      {"jsonrpc":"2.0","id":7,"method":"initialize","params":{"clientInfo":{"name":"prøve"}}},
      {"jsonrpc":"2.0","id":7,"result":{"protocolVersion":1}},
      {"jsonrpc":"2.0","id":8,"method":"session/new","params":{"cwd":"/home/defaultuser/privat"}},
      {"jsonrpc":"2.0","id":8,"result":{"sessionId":"rå-session"}},
      {"jsonrpc":"2.0","id":9,"method":"session/set_config_option","params":{"sessionId":"rå-session","configId":"mode","value":"ask"}},
      {"jsonrpc":"2.0","id":9,"result":{"configOptions":[]}},
      {"jsonrpc":"2.0","id":42,"method":"session/request_permission","params":{"sessionId":"rå-session","toolCall":{"toolCallId":"effect-privat"},"input":{"hint":"privat hint"},"details":"privat detalje","options":[{"optionId":"allow","title":"UDSKIFT_HEMMELIGHED","path":"/home/defaultuser/privat/fil"}]}},
      {"jsonrpc":"2.0","id":10,"method":"session/prompt","params":{"sessionId":"rå-session","prompt":[{"type":"text","text":"hemmelig prompt"}]}},
      {"jsonrpc":"2.0","id":11,"method":"fs/write_text_file","params":{"sessionId":"rå-session","path":"/home/defaultuser/privat/fil","filePath":"/home/defaultuser/privat/fil","file_path":"/home/defaultuser/privat/fil","content":"privat filindhold","previousContent":"privat tidligere indhold","rawInput":"privat råinput"}},
      {"jsonrpc":"2.0","method":"session/update","params":{"sessionId":"rå-session","update":{"sessionUpdate":"agent_message_chunk","messageId":"assistant-privat","updatedAt":"privat tid","content":{"type":"text","text":"hemmeligt svar"}}}},
      {"jsonrpc":"2.0","method":"session/update","params":{"sessionId":"rå-session","update":{"sessionUpdate":"tool_call_update","toolCallId":"effect-privat","rawOutput":{"stdout":"selvtest\n","stderr":"privat fejl"}}}},
      {"jsonrpc":"2.0","id":10,"result":{"stopReason":"end_turn"}},
      {"jsonrpc":"2.0","method":"end_turn","params":{}}
    ])JSON";
    json.replace("UDSKIFT_HEMMELIGHED", hemmelig.toUtf8());
    QFile input(chunksMappe + "/000001.json");
    QVERIFY(input.open(QIODevice::WriteOnly | QIODevice::Truncate));
    input.write(json);
    input.close();

    QString udfil = midlertidig.filePath("optagelse.json");
    QProcess import;
    import.start("python3", QStringList()
                 << testRepoRoot() + "/værktøjer/indlæs_acp_sessionoptagelse.py"
                 << "--chunks-mappe" << chunksMappe
                 << "--udfil" << udfil
                 << "--oprindelse" << "enhed"
                 << "--agent-version" << "3.2.7");
    QVERIFY2(import.waitForFinished(15000), "import hang");
    QCOMPARE(import.exitCode(), 0);
    QFile output(udfil);
    QVERIFY(output.open(QIODevice::ReadOnly));
    QByteArray raw = output.readAll();
    QVERIFY(!raw.contains(hemmelig.toUtf8()));
    QVERIFY(!raw.contains("hemmelig prompt"));
    QVERIFY(!raw.contains("hemmeligt svar"));
    QVERIFY(!raw.contains("rå-session"));
    QVERIFY(!raw.contains("/home/defaultuser/privat"));
    QVERIFY(!raw.contains("effect-privat"));
    QVERIFY(!raw.contains("assistant-privat"));
    QVERIFY(!raw.contains("privat hint"));
    QVERIFY(!raw.contains("privat detalje"));
    QVERIFY(!raw.contains("selvtest"));
    QVERIFY(!raw.contains("privat fejl"));
    QVERIFY(!raw.contains("privat tid"));
    QVERIFY(!raw.contains("privat filindhold"));
    QVERIFY(!raw.contains("privat tidligere indhold"));
    QVERIFY(!raw.contains("privat råinput"));
    QVERIFY(raw.contains("saneret-besked-1"));
    QVERIFY(raw.contains("saneret-toolskald-1"));
    QJsonObject fixture = QJsonDocument::fromJson(raw).object();
    QCOMPARE(fixture.value("oprindelse").toString(), QString("enhed"));
    QCOMPARE(fixture.value("maskinel").toString(), QString("Jolla Phone 2026"));
    QCOMPARE(fixture.value("klientforespørgsler").toArray().size(), 4);
    QVERIFY(!fixture.value("chunks").toArray().isEmpty());
    QJsonObject signaler = fixture.value("forventede_signaler").toObject();
    QCOMPARE(signaler.value("sessionEstablished").toInt(), 1);
    QCOMPARE(signaler.value("permissionRequestReceived").toInt(), 1);
    QCOMPARE(signaler.value("promptResponded").toInt(), 1);
    QCOMPARE(signaler.value("roundEnded").toInt(), 2);

    QProcess daekning;
    daekning.start("python3", QStringList()
                   << testRepoRoot() + "/værktøjer/tjek_acp_enhedsoptagelser.py"
                   << "--fixtures-mappe" << midlertidig.path());
    QVERIFY2(daekning.waitForFinished(15000), "dækningskontrol hang");
    QCOMPARE(daekning.exitCode(), 0);
}

void TestAcpRygrad::acp_optagelse_skriver_enhedsfixture_uden_privatinformation()
{
    QTemporaryDir midlertidig;
    QVERIFY(midlertidig.isValid());
    QString sti = midlertidig.filePath("enhedsoptagelse.json");
    QString hemmelig = "ghp_" + QString(32, 'A');
    AcpOptagelse optagelse(sti, "enhed", "Jolla Phone 2026");

    QJsonObject initParams;
    QJsonObject clientInfo;
    clientInfo.insert("name", "privat-klient");
    initParams.insert("clientInfo", clientInfo);
    optagelse.optagUdsendt(AcpMessage::request(1, AcpProtokol::kInitialize, initParams));
    QJsonObject initResult;
    initResult.insert("protocolVersion", 1);
    QJsonObject agentInfo;
    agentInfo.insert("name", "privat-agent");
    agentInfo.insert("version", "3.2.7");
    initResult.insert("agentInfo", agentInfo);
    optagelse.optagModtaget(AcpMessage::response(1, initResult));

    QJsonObject newParams;
    newParams.insert("cwd", "/home/defaultuser/privat");
    optagelse.optagUdsendt(AcpMessage::request(2, AcpProtokol::kSessionNew, newParams));
    QJsonObject newResult;
    newResult.insert("sessionId", "rå-session");
    optagelse.optagModtaget(AcpMessage::response(2, newResult));

    QJsonObject configParams;
    configParams.insert("configId", "mode");
    configParams.insert("value", "ask");
    optagelse.optagUdsendt(AcpMessage::request(3, AcpProtokol::kSetConfigOption, configParams));
    QJsonObject configResult;
    configResult.insert("configOptions", QJsonArray());
    optagelse.optagModtaget(AcpMessage::response(3, configResult));

    QJsonObject permissionParams;
    permissionParams.insert("sessionId", "rå-session");
    QJsonObject toolCall;
    toolCall.insert("toolCallId", "effect-privat");
    permissionParams.insert("toolCall", toolCall);
    QJsonObject input;
    input.insert("hint", "privat hint");
    permissionParams.insert("input", input);
    permissionParams.insert("details", "privat detalje");
    QJsonArray options;
    QJsonObject option;
    option.insert("optionId", "allow");
    option.insert("title", hemmelig);
    option.insert("path", "/home/defaultuser/privat/fil");
    options.append(option);
    permissionParams.insert("options", options);
    optagelse.optagModtaget(AcpMessage::request(42, AcpProtokol::kRequestPermission, permissionParams));
    QJsonObject outcome;
    outcome.insert("outcome", "selected");
    outcome.insert("optionId", "allow");
    QJsonObject permissionResult;
    permissionResult.insert("outcome", outcome);
    optagelse.optagUdsendt(AcpMessage::response(42, permissionResult));

    QJsonObject promptParams;
    QJsonArray prompt;
    QJsonObject text;
    text.insert("type", "text");
    text.insert("text", "hemmelig prompt");
    prompt.append(text);
    promptParams.insert("prompt", prompt);
    optagelse.optagUdsendt(AcpMessage::request(4, AcpProtokol::kSessionPrompt, promptParams));
    QJsonObject content;
    content.insert("type", "text");
    content.insert("text", "hemmeligt svar");
    QJsonObject update;
    update.insert("sessionUpdate", "agent_message_chunk");
    update.insert("content", content);
    update.insert("messageId", "assistant-privat-1");
    update.insert("updatedAt", "privat tid");
    QJsonObject updateParams;
    updateParams.insert("update", update);
    optagelse.optagModtaget(AcpMessage::notification(AcpProtokol::kSessionUpdate, updateParams));
    optagelse.optagModtaget(AcpMessage::notification(AcpProtokol::kSessionUpdate, updateParams));
    update.insert("messageId", "assistant-privat-2");
    updateParams.insert("update", update);
    optagelse.optagModtaget(AcpMessage::notification(AcpProtokol::kSessionUpdate, updateParams));
    QJsonObject rawOutput;
    rawOutput.insert("stdout", "selvtest\n");
    rawOutput.insert("stderr", "privat fejl");
    QJsonObject toolUpdate;
    toolUpdate.insert("sessionUpdate", "tool_call_update");
    toolUpdate.insert("toolCallId", "effect-privat");
    toolUpdate.insert("rawOutput", rawOutput);
    QJsonObject toolParams;
    toolParams.insert("update", toolUpdate);
    optagelse.optagModtaget(AcpMessage::notification(AcpProtokol::kSessionUpdate, toolParams));
    QJsonObject stop;
    stop.insert("stopReason", "end_turn");
    optagelse.optagModtaget(AcpMessage::response(4, stop));
    QVERIFY(optagelse.skriv());

    QFile fil(sti);
    QVERIFY(fil.open(QIODevice::ReadOnly));
    QByteArray raw = fil.readAll();
    QVERIFY(!raw.contains(hemmelig.toUtf8()));
    QVERIFY(!raw.contains("hemmelig prompt"));
    QVERIFY(!raw.contains("hemmeligt svar"));
    QVERIFY(!raw.contains("rå-session"));
    QVERIFY(!raw.contains("/home/defaultuser/privat"));
    QVERIFY(!raw.contains("privat-klient"));
    QVERIFY(!raw.contains("privat-agent"));
    QVERIFY(!raw.contains("effect-privat"));
    QVERIFY(!raw.contains("assistant-privat"));
    QVERIFY(!raw.contains("privat hint"));
    QVERIFY(!raw.contains("privat detalje"));
    QVERIFY(!raw.contains("selvtest"));
    QVERIFY(!raw.contains("privat fejl"));
    QVERIFY(!raw.contains("privat tid"));
    QVERIFY(raw.contains("saneret-besked-1"));
    QVERIFY(raw.contains("saneret-toolskald-1"));
    QJsonObject fixture = QJsonDocument::fromJson(raw).object();
    QCOMPARE(fixture.value("oprindelse").toString(), QString("enhed"));
    QCOMPARE(fixture.value("maskinel").toString(), QString("Jolla Phone 2026"));
    QVERIFY(!fixture.value("cpu_arkitektur").toString().isEmpty());
    QCOMPARE(fixture.value("agent_version").toString(), QString("3.2.7"));
    QJsonArray forespoergsler = fixture.value("klientforespørgsler").toArray();
    QCOMPARE(forespoergsler.size(), 4);

    AcpProtokol protokol;
    for (int i = 0; i < forespoergsler.size(); ++i) {
        QJsonObject forespoergsel = forespoergsler.at(i).toObject();
        QCOMPARE(protokol.registerRequest(forespoergsel.value("metode").toString()),
                 forespoergsel.value("id").toVariant().toLongLong());
    }
    QSignalSpy session(&protokol, SIGNAL(sessionEstablished(QString,bool)));
    QSignalSpy tekst(&protokol, SIGNAL(agentMessageChunk(QString)));
    QSignalSpy permission(&protokol, SIGNAL(permissionRequestReceived(qint64,QJsonObject)));
    QSignalSpy promptResponded(&protokol, SIGNAL(promptResponded(QString)));
    QSignalSpy roundEnded(&protokol, SIGNAL(roundEnded()));
    TestFrameReader reader;
    QStringList parsefejl;
    QObject::connect(&reader, &AcpFrameReader::messageReady, [&](const QByteArray& line) {
        bool ok = false;
        AcpMessage besked = AcpMessage::fraJson(line, &ok);
        if (!ok) {
            parsefejl.append(QString::fromUtf8(line.left(80)));
            return;
        }
        protokol.handleMessage(besked);
    });
    QJsonArray chunks = fixture.value("chunks").toArray();
    QStringList messageIder;
    QStringList toolIder;
    for (int c = 0; c < chunks.size(); ++c) {
        QJsonArray beskeder = chunks.at(c).toArray();
        for (int m = 0; m < beskeder.size(); ++m) {
            QJsonObject params = beskeder.at(m).toObject().value("params").toObject();
            QJsonObject update = params.value("update").toObject();
            if (update.contains("messageId"))
                messageIder.append(update.value("messageId").toString());
            if (update.contains("toolCallId"))
                toolIder.append(update.value("toolCallId").toString());
            QJsonObject toolCall = params.value("toolCall").toObject();
            if (toolCall.contains("toolCallId"))
                toolIder.append(toolCall.value("toolCallId").toString());
        }
    }
    QCOMPARE(messageIder.size(), 3);
    QCOMPARE(messageIder.at(0), messageIder.at(1));
    QVERIFY(messageIder.at(0) != messageIder.at(2));
    QCOMPARE(toolIder.size(), 2);
    QCOMPARE(toolIder.at(0), toolIder.at(1));
    for (int c = 0; c < chunks.size(); ++c) {
        QByteArray data;
        QJsonArray beskeder = chunks.at(c).toArray();
        for (int m = 0; m < beskeder.size(); ++m)
            data.append(QJsonDocument(beskeder.at(m).toObject()).toJson(QJsonDocument::Compact) + "\n");
        for (int pos = 0; pos < data.size(); pos += 2)
            reader.feedBytesForTest(data.mid(pos, 2));
    }
    QVERIFY(parsefejl.isEmpty());
    QJsonObject signaler = fixture.value("forventede_signaler").toObject();
    QCOMPARE(session.count(), signaler.value("sessionEstablished").toInt());
    QCOMPARE(tekst.count(), signaler.value("agentMessageChunk").toInt());
    QCOMPARE(permission.count(), signaler.value("permissionRequestReceived").toInt());
    QCOMPARE(promptResponded.count(), signaler.value("promptResponded").toInt());
    QCOMPARE(roundEnded.count(), signaler.value("roundEnded").toInt());
    QCOMPARE(tekst.count(), 3);
    QCOMPARE(session.count(), 1);
    QCOMPARE(permission.count(), 1);
    QCOMPARE(promptResponded.count(), 1);
    QCOMPARE(roundEnded.count(), 1);

    QProcess daekning;
    daekning.start("python3", QStringList()
                   << testRepoRoot() + "/værktøjer/tjek_acp_enhedsoptagelser.py"
                   << "--fixtures-mappe" << midlertidig.path());
    QVERIFY(daekning.waitForFinished(15000));
    QCOMPARE(daekning.exitCode(), 0);
}

void TestAcpRygrad::acp_optagelse_skrivefejl_returnerer_false()
{
    AcpOptagelse optagelse("/definitivt/ikke/eksisterende/acp/optagelse.json",
                           "syntetisk", "ikke en enhedsoptagelse");
    QVERIFY(!optagelse.skriv());
}

void TestAcpRygrad::acp_optagelse_genkender_aarch64_og_arm64()
{
    QVERIFY(AcpOptagelse::erAarch64Arkitektur(QString("aarch64")));
    QVERIFY(AcpOptagelse::erAarch64Arkitektur(QString("arm64")));
    QVERIFY(!AcpOptagelse::erAarch64Arkitektur(QString("x86_64")));
    QVERIFY(!AcpOptagelse::erAarch64Arkitektur(QString("arm")));
}

void TestAcpRygrad::acp_optagelse_har_komplet_qvariant_type()
{
    QString kilde = testReadSource("kilder/acpoptagelse.cpp");
    QVERIFY2(kilde.contains("#include <QVariant>"),
             "QVariant skal inkluderes direkte for Qt 5.6-målbyg");
}

#include "proeve_acp_rygrad.moc"
