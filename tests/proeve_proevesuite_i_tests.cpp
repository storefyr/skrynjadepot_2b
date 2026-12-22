#include <QtTest/QtTest>
#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QRegExp>
#include <QProcess>

#include "testregistrering.h"

class TestProevesuiteITests : public QObject
{
    Q_OBJECT
private slots:
    void manifest_har_13_parrede_tests();
    void alle_manifest_testfiler_er_i_tests_pro();
    void ingen_silica_afhaengighed_i_tests_pro();
    void suite_omfatter_alle_13_testklasser();
    void faelles_hjaelpere_i_testregistrering_h();
    void ingen_dublerede_slots_paa_tvaers();
    void ingen_utilsigtede_datafunktioner();
    void ingen_global_settings_mutation_i_tests();
    void meta_test_afledt_af_manifest_ikke_hardkodet();
    void ingen_testkroge_i_produktionsklasser();
    void ingen_afkortede_tst_filnavne_i_tests();
private:
    QJsonObject readManifest();
    QString readTestsPro();
};

REGISTER_TEST(TestProevesuiteITests)

QJsonObject TestProevesuiteITests::readManifest()
{
    QFile f(testRepoRoot() + "/realiseringsmanifest_for_funktioner_og_parrede_tests.json");
    if (!f.open(QIODevice::ReadOnly))
        return QJsonObject();
    return QJsonDocument::fromJson(f.readAll()).object();
}

QString TestProevesuiteITests::readTestsPro()
{
    QString path = QCoreApplication::applicationDirPath() + "/tests.pro";
    if (!QFileInfo::exists(path))
        path = "tests.pro";
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return QString();
    return QString::fromUtf8(f.readAll());
}

void TestProevesuiteITests::manifest_har_13_parrede_tests()
{
    QJsonObject manifest = readManifest();
    QVERIFY(!manifest.isEmpty());
    QJsonArray funktioner = manifest.value("funktioner").toArray();
    QCOMPARE(funktioner.size(), manifest.value("strategisk_rækkefølge").toArray().size());
    for (int i = 0; i < funktioner.size(); ++i) {
        QJsonObject fn = funktioner.at(i).toObject();
        QJsonObject pt = fn.value("parret_test").toObject();
        QVERIFY2(!pt.value("testfil").toString().isEmpty(), qPrintable(fn.value("id").toString()));
        QVERIFY2(!pt.value("testklasse").toString().isEmpty(), qPrintable(fn.value("id").toString()));
        QVERIFY2(!pt.value("testslots").toArray().isEmpty(), qPrintable(fn.value("id").toString()));
        QString testfil = pt.value("testfil").toString();
        QString testklasse = pt.value("testklasse").toString();
        QString kilde = testReadSource(testfil);
        QJsonArray testslots = pt.value("testslots").toArray();
        for (int j = 0; j < testslots.size(); ++j) {
            QString slot = testslots.at(j).toString();
            QVERIFY2(kilde.contains("void " + testklasse + "::" + slot + "("),
                     qPrintable(testfil + ": mangler " + testklasse + "::" + slot));
        }
    }
}

void TestProevesuiteITests::alle_manifest_testfiler_er_i_tests_pro()
{
    QJsonObject manifest = readManifest();
    QString testsProContent = readTestsPro();
    QVERIFY(!testsProContent.isEmpty());
    QJsonArray funktioner = manifest.value("funktioner").toArray();
    for (int i = 0; i < funktioner.size(); ++i) {
        QJsonObject fn = funktioner.at(i).toObject();
        if (!fn.value("passerer").toBool())
            continue;
        QJsonObject pt = fn.value("parret_test").toObject();
        QString testfil = pt.value("testfil").toString();
        QVERIFY2(QFileInfo::exists(testRepoRoot() + "/" + testfil), qPrintable(testfil));
        QVERIFY2(testsProContent.contains(QFileInfo(testfil).fileName()),
                 qPrintable("ikke i tests.pro: " + testfil));
    }
}

void TestProevesuiteITests::ingen_silica_afhaengighed_i_tests_pro()
{
    QString testsProContent = readTestsPro();
    QVERIFY(testsProContent.contains("testlib"));
    QVERIFY(!testsProContent.contains("silica", Qt::CaseInsensitive));
    QVERIFY(!testsProContent.contains("Sailfish", Qt::CaseInsensitive));
}

void TestProevesuiteITests::suite_omfatter_alle_13_testklasser()
{
    QJsonObject manifest = readManifest();
    QJsonArray funktioner = manifest.value("funktioner").toArray();
    QStringList registrerede;
    for (int i = 0; i < testRegistrations().size(); ++i)
        registrerede.append(testRegistrations().at(i).name);
    QStringList klaser;
    int forventet = 0;
    for (int i = 0; i < funktioner.size(); ++i) {
        QJsonObject fn = funktioner.at(i).toObject();
        if (!fn.value("passerer").toBool())
            continue;
        QString testfil = fn.value("parret_test").toObject().value("testfil").toString();
        if (QFileInfo::exists(testRepoRoot() + "/" + testfil)) {
            QString klasse = fn.value("parret_test").toObject().value("testklasse").toString();
            QVERIFY2(registrerede.contains(klasse), qPrintable(klasse));
            if (!klaser.contains(klasse)) {
                klaser.append(klasse);
                ++forventet;
            }
        }
    }
    QCOMPARE(registrerede.size(), forventet);
}

void TestProevesuiteITests::faelles_hjaelpere_i_testregistrering_h()
{
    QFile f(testRepoRoot() + "/tests/testregistrering.h");
    QVERIFY(f.open(QIODevice::ReadOnly));
    QString h = QString::fromUtf8(f.readAll());
    QVERIFY(h.contains("opretTestSettingsSti"));
    QVERIFY(h.contains("testJsonObj"));
    QVERIFY(h.contains("testIdOf"));
    QVERIFY(h.contains("testResponseJson"));
    QVERIFY(h.contains("testErrorResponseJson"));
    QVERIFY(h.contains("testReadFixture"));

    QJsonObject r = testJsonObj(testResponseJson(7, QJsonObject()));
    QCOMPARE(testIdOf(testResponseJson(7, QJsonObject())), qint64(7));
    QCOMPARE(r.value("id").toVariant().toLongLong(), qint64(7));
    QVERIFY(testErrorResponseJson(8, -1, "x").contains("error"));
    QVERIFY(!testReadFixture("fixture_rygrad.ndjson").isEmpty());
}

void TestProevesuiteITests::ingen_dublerede_slots_paa_tvaers()
{
    QDir dir(testRepoRoot() + "/tests");
    QStringList filer = dir.entryList(QStringList() << "proeve_*.cpp", QDir::Files);
    QVERIFY(filer.size() >= 16);

    QJsonObject manifest = readManifest();
    QJsonArray funktioner = manifest.value("funktioner").toArray();
    QMap<QString, int> manifestLaaste;
    for (int i = 0; i < funktioner.size(); ++i) {
        QJsonObject fn = funktioner.at(i).toObject();
        if (!fn.value("passerer").toBool())
            continue;
        QJsonArray slotListe = fn.value("parret_test").toObject().value("testslots").toArray();
        for (int j = 0; j < slotListe.size(); ++j)
            manifestLaaste[slotListe.at(j).toString()] += 1;
    }

    QMap<QString, QStringList> prFil;
    for (int i = 0; i < filer.size(); ++i) {
        QFile f(dir.filePath(filer.at(i)));
        QVERIFY(f.open(QIODevice::ReadOnly));
        QString src = QString::fromUtf8(f.readAll());
        QRegExp defRe("void Test\\w+::(\\w+)\\(");
        int pos = 0;
        while ((pos = defRe.indexIn(src, pos)) != -1) {
            QString slot = defRe.cap(1);
            if (slot != "initTestCase" && slot != "cleanupTestCase")
                prFil[slot].append(filer.at(i));
            pos += defRe.matchedLength();
        }
    }
    for (QMap<QString, QStringList>::const_iterator it = prFil.constBegin(); it != prFil.constEnd(); ++it) {
        if (manifestLaaste.value(it.key()) > 1)
            continue;
        QVERIFY2(it.value().size() == 1,
                 qPrintable("dubleret slot " + it.key() + " i " + it.value().join(",")));
    }
}

void TestProevesuiteITests::ingen_utilsigtede_datafunktioner()
{
    QDir dir(testRepoRoot() + "/tests");
    QStringList filer = dir.entryList(QStringList() << "proeve_*.cpp", QDir::Files);
    QVERIFY(filer.size() >= 16);
    QRegExp dataRe("void Test\\w+::(\\w+_data)\\(");
    for (int i = 0; i < filer.size(); ++i) {
        QString src = testReadSource("tests/" + filer.at(i));
        int pos = 0;
        while ((pos = dataRe.indexIn(src, pos)) != -1) {
            QString slot = dataRe.cap(1);
            QVERIFY2(false, qPrintable("QtTest kører ikke " + slot + " som test i " + filer.at(i)));
            pos += dataRe.matchedLength();
        }
    }
}

void TestProevesuiteITests::ingen_global_settings_mutation_i_tests()
{
    QDir dir(testRepoRoot() + "/tests");
    QStringList filer = dir.entryList(QStringList() << "proeve_*.cpp", QDir::Files);
    QVERIFY(filer.size() >= 16);
    for (int i = 0; i < filer.size(); ++i) {
        QString src = testReadSource("tests/" + filer.at(i));
        if (filer.at(i) != "proeve_proevesuite_i_tests.cpp") {
            QVERIFY2(!src.contains("QSettings::setPath(QSettings"),
                     qPrintable("direkte global QSettings::setPath i " + filer.at(i)));
            QVERIFY2(!src.contains("QSettings::setDefaultFormat(QSettings"),
                     qPrintable("direkte global QSettings::setDefaultFormat i " + filer.at(i)));
        }
        if (src.contains("QSettings") && src.contains("void") && src.contains("initTestCase"))
            QVERIFY2(src.contains("opretTestSettingsSti"),
                     qPrintable("initTestCase uden opretTestSettingsSti i " + filer.at(i)));
    }
    QString h = testReadSource("tests/testregistrering.h");
    QVERIFY(h.contains("QSettings::setPath"));
}


void TestProevesuiteITests::meta_test_afledt_af_manifest_ikke_hardkodet()
{
    QString kilde = testReadSource("tests/proeve_proevesuite_i_tests.cpp");
    QVERIFY(!kilde.isEmpty());
    int pos = kilde.indexOf("meta_test_afledt_af_manifest_ikke_hardkodet()\n{");
    QVERIFY(pos >= 0);
    QString udenEgenSlot = kilde.left(pos);
    QVERIFY2(!udenEgenSlot.contains("size(), 13)"), "haardkodet funktionsantal 13 i meta-test");
    QVERIFY2(!udenEgenSlot.contains("size(), 16)"), "haardkodet funktionsantal 16 i meta-test");
    QVERIFY2(kilde.contains("strategisk_r"), "meta-test aflaeser ikke manifestets raekkefoelge");
}

void TestProevesuiteITests::ingen_testkroge_i_produktionsklasser()
{
    QDir dir(testRepoRoot() + "/kilder");
    QStringList filer = dir.entryList(QStringList() << "*.h" << "*.cpp", QDir::Files);
    QVERIFY(filer.size() >= 15);
    for (int i = 0; i < filer.size(); ++i) {
        QString src = testReadSource("kilder/" + filer.at(i));
        QVERIFY2(!src.contains("ForTest"), qPrintable("ForTest-krog i " + filer.at(i)));
        QVERIFY2(!src.contains("m_testMode"), qPrintable("m_testMode i " + filer.at(i)));
    }
}

void TestProevesuiteITests::ingen_afkortede_tst_filnavne_i_tests()
{
    QDir dir(testRepoRoot() + "/tests");
    QStringList filer = dir.entryList(QStringList() << "*.cpp" << "*.h", QDir::Files);
    int proeveAntal = 0;
    for (int i = 0; i < filer.size(); ++i) {
        QVERIFY2(!filer.at(i).startsWith("tst_"), qPrintable("afkortet filnavn: " + filer.at(i)));
        if (filer.at(i).startsWith("proeve_"))
            ++proeveAntal;
        QString src = testReadSource("tests/" + filer.at(i));
        QVERIFY2(!src.contains("#include \"tst_"), qPrintable("tst_-moc-include i " + filer.at(i)));
    }
    QVERIFY2(proeveAntal >= 16, qPrintable("for faa proeve_*-filer: " + QString::number(proeveAntal)));
    QVERIFY2(!testReadSource("tests/tests.pro").contains("tst_"), "tests.pro har stadig tst_-referencer");
    QVERIFY2(!testReadSource(".gitignore").contains("tst_"), ".gitignore har stadig tst_-referencer");
}

#include "proeve_proevesuite_i_tests.moc"
