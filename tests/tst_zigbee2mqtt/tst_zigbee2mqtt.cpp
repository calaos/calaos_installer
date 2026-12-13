#include <QtTest>
#include <QLineEdit>
#include <QMessageBox>
#include <QDialogButtonBox>
#include <QPushButton>
#include <QSpinBox>
#include <QStandardItemModel>
#include <QTemporaryDir>
#include <QTreeView>

#include "ConfigOptions.h"
#include "DialogZigbee2mqtt.h"
#include "../tst_esphomediscovery/FakeMqttBroker.h"

namespace
{

QByteArray devices(const QStringList &names)
{
    QJsonArray a;
    a.append(QJsonObject{ { "type", "Coordinator" }, { "friendly_name", "Coordinator" } });
    for (const QString &n: names)
    {
        const QJsonObject expose{ { "type", "binary" }, { "name", "occupancy" }, { "label", "Occupancy" } };
        const QJsonObject def{ { "vendor", "Aqara" }, { "description", "Motion sensor" },
                               { "exposes", QJsonArray{ expose } } };
        a.append(QJsonObject{ { "type", "EndDevice" }, { "friendly_name", n }, { "definition", def } });
    }
    return QJsonDocument(a).toJson(QJsonDocument::Compact);
}

QByteArray lamp(const QJsonArray &features)
{
    const QJsonObject expose{ { "type", "light" }, { "features", features } };
    const QJsonObject def{ { "vendor", "IKEA" }, { "description", "Bulb" }, { "exposes", QJsonArray{ expose } } };
    return QJsonDocument(QJsonArray{ QJsonObject{ { "type", "Router" }, { "friendly_name", "salon" },
                                                  { "definition", def } } }).toJson(QJsonDocument::Compact);
}

QJsonObject state(const QString &prop = "state", const QString &on = "ON", const QString &off = "OFF")
{
    return { { "type", "binary" }, { "name", "state" }, { "property", prop },
             { "value_on", on }, { "value_off", off } };
}

QJsonObject colorXy()
{
    return { { "type", "composite" }, { "name", "color_xy" }, { "property", "color" },
             { "features", QJsonArray{ QJsonObject{ { "type", "numeric" }, { "name", "x" }, { "property", "x" } },
                                       QJsonObject{ { "type", "numeric" }, { "name", "y" }, { "property", "y" } } } } };
}

QJsonObject stateValue(const QJsonValue &on, const QJsonValue &off)
{
    return { { "type", "binary" }, { "name", "state" }, { "property", "power" },
             { "value_on", on }, { "value_off", off } };
}

QJsonObject brightness(int max = 0)
{
    QJsonObject o{ { "type", "numeric" }, { "name", "brightness" }, { "property", "brightness" } };
    if (max)
        o["value_max"] = max;
    return o;
}

QJsonObject colorTemp(double lo = 0, double hi = 0)
{
    QJsonObject o{ { "type", "numeric" }, { "name", "color_temp" }, { "property", "color_temp" } };
    if (lo)
        o["value_min"] = lo;
    if (hi)
        o["value_max"] = hi;
    return o;
}

}

class tst_Zigbee2mqtt: public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void theDevicesOfTheBridgeAreListed();
    void aBrokerErrorIsShown();
    void theBrokerIsRememberedOnceItTakesTheUser();
    void aDimmerLampGetsTheScaleAndTheStateParameters();
    void aDimmerLampWithoutStateHasNoStateParameters();
    void theScaleFollowsValueMax();
    void anOnOffLampBecomesAPlainLight();
    void aColorLampWithStateGetsTheStateParameters();
    void aColorLampWithoutStateHasNoStateParameters();
    void nonStandardStateValuesAreUsedAsIs();
    void theColorPathsFollowTheAxes();
    void aLampWithoutStateFallsBackToStateOnOff();
    void nonTextValuesKeepTheirTypeInThePayloads();
    void theListLabelsEveryLightKindOnce();
    void aDimmerWithColorTempGetsTheBoundsOfTheExpose();
    void aDimmerWithColorTempWithoutBoundsGetsTheDefaults();
    void anInvalidColorTempRangeFallsBackToTheDefaults();
    void aColorLampWithColorTempGetsTheModeAndTheBounds();
    void lampsWithoutColorTempHaveNoColorTempParameters();
    void aColorTempLampWithoutBrightnessStaysAPlainLight();

private:
    Params pick(const QByteArray &devs);
    QTemporaryDir m_settingsDir;

    void fill(DialogZigbee2mqtt &d, quint16 port, const QString &user, const QString &password);
};

void tst_Zigbee2mqtt::initTestCase()
{
    QStandardPaths::setTestModeEnabled(true);
    QCoreApplication::setOrganizationName("calaos-installer-tests");
    QCoreApplication::setApplicationName("tst_zigbee2mqtt");
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_settingsDir.path());
    QSettings::setPath(QSettings::IniFormat, QSettings::SystemScope, m_settingsDir.path());
}

void tst_Zigbee2mqtt::fill(DialogZigbee2mqtt &d, quint16 port, const QString &user, const QString &password)
{
    d.findChild<QLineEdit *>("lineEditHost")->setText("127.0.0.1");
    d.findChild<QSpinBox *>("spinBoxPort")->setValue(port);
    d.findChild<QLineEdit *>("lineEditUsername")->setText(user);
    d.findChild<QLineEdit *>("lineEditPassword")->setText(password);
}

void tst_Zigbee2mqtt::theDevicesOfTheBridgeAreListed()
{
    FakeMqttBroker broker;
    broker.requiredUser = "calaos";
    broker.requiredPassword = "s3cret";
    broker.retained << qMakePair(QString("zigbee2mqtt/bridge/devices"), devices({ "salon_motion" }));
    const quint16 port = broker.start();

    DialogZigbee2mqtt d;
    d.show();
    fill(d, port, "calaos", "s3cret");
    QPushButton *button = d.findChild<QPushButton *>("pushButtonConnect");
    auto *model = qobject_cast<QStandardItemModel *>(d.findChild<QTreeView *>("treeDevices")->model());
    QVERIFY(model);

    QTest::mouseClick(button, Qt::LeftButton);
    QVERIFY(!button->isEnabled());
    QVERIFY(!d.findChild<QLineEdit *>("lineEditHost")->isEnabled());
    QTRY_COMPARE(model->rowCount(), 1);
    QCOMPARE(model->item(0)->text(), QString("salon_motion [Aqara - Motion sensor]"));
    QCOMPARE(model->item(0)->child(0, 1)->text(), QString("Switch"));
    QCOMPARE(button->text(), QString("Disconnect"));
    QVERIFY(button->isEnabled());
    QCOMPARE(broker.filters, QStringList({ "zigbee2mqtt/bridge/devices" }));
    QCOMPARE(ConfigOptions::Instance().getMqttBrokerHost(), QString("127.0.0.1"));
    QCOMPARE(ConfigOptions::Instance().getMqttBrokerPort(), int(port));

    //The dialog stays connected: a device paired later shows up.
    QTest::qWait(300);
    broker.publish("zigbee2mqtt/bridge/devices", devices({ "salon_motion", "cuisine_motion" }));
    QTRY_COMPARE(model->rowCount(), 2);

    QTest::mouseClick(button, Qt::LeftButton);
    QCOMPARE(button->text(), QString("Connect"));
    QVERIFY(d.findChild<QLineEdit *>("lineEditHost")->isEnabled());
    QTRY_COMPARE(broker.disconnects, 1);
    QCOMPARE(model->rowCount(), 2);
}

void tst_Zigbee2mqtt::aBrokerErrorIsShown()
{
    FakeMqttBroker broker;
    broker.requiredUser = "calaos";
    broker.requiredPassword = "s3cret";
    const quint16 port = broker.start();

    DialogZigbee2mqtt d;
    d.show();
    fill(d, port, "calaos", "wrong");
    QString shown;
    QTimer closer;
    connect(&closer, &QTimer::timeout, this, [&]()
    {
        if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
        {
            shown = box->text();
            box->close();
        }
    });
    closer.start(20);
    QPushButton *button = d.findChild<QPushButton *>("pushButtonConnect");
    QTest::mouseClick(button, Qt::LeftButton);
    QTRY_COMPARE(shown, QString("The broker at 127.0.0.1:%1 refused the user name or the password.").arg(port));
    QCOMPARE(button->text(), QString("Connect"));
    QVERIFY(button->isEnabled());
    QVERIFY(d.findChild<QLineEdit *>("lineEditPassword")->isEnabled());
}

void tst_Zigbee2mqtt::theBrokerIsRememberedOnceItTakesTheUser()
{
    //Refused topics: the broker and the user are right all the same.
    FakeMqttBroker broker;
    broker.refuseSubscriptions = true;
    const quint16 port = broker.start();
    ConfigOptions::Instance().setMqttBrokerHost("elsewhere");

    DialogZigbee2mqtt d;
    d.show();
    fill(d, port, "zb", "pw");
    QString shown;
    QTimer closer;
    connect(&closer, &QTimer::timeout, this, [&]()
    {
        if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
        {
            shown = box->text();
            box->close();
        }
    });
    closer.start(20);
    QTest::mouseClick(d.findChild<QPushButton *>("pushButtonConnect"), Qt::LeftButton);
    QTRY_COMPARE(shown, QString("The broker at 127.0.0.1:%1 does not let this user read those topics.").arg(port));
    QCOMPARE(ConfigOptions::Instance().getMqttBrokerHost(), QString("127.0.0.1"));
    QCOMPARE(ConfigOptions::Instance().getMqttBrokerUser(), QString("zb"));
}

void tst_Zigbee2mqtt::aDimmerWithColorTempGetsTheBoundsOfTheExpose()
{
    Params p = pick(lamp({ state(), brightness(), colorTemp(153, 370) }));
    QCOMPARE(QString::fromStdString(p["type"]), QString("MqttOutputLightDimmer"));
    QCOMPARE(QString::fromStdString(p["path_color_temp"]), QString("color_temp"));
    QCOMPARE(QString::fromStdString(p["data_color_temp"]),
             QString("{\"color_temp\":__##VALUE_COLOR_TEMP##__}"));
    QCOMPARE(QString::fromStdString(p["color_temp_unit"]), QString("mired"));
    QCOMPARE(QString::fromStdString(p["color_temp_min"]), QString("153"));
    QCOMPARE(QString::fromStdString(p["color_temp_max"]), QString("370"));
    QVERIFY(!p.Exists("path_color_mode"));
}

void tst_Zigbee2mqtt::aDimmerWithColorTempWithoutBoundsGetsTheDefaults()
{
    Params p = pick(lamp({ brightness(), colorTemp() }));
    QCOMPARE(QString::fromStdString(p["color_temp_min"]), QString("150"));
    QCOMPARE(QString::fromStdString(p["color_temp_max"]), QString("500"));
}

void tst_Zigbee2mqtt::anInvalidColorTempRangeFallsBackToTheDefaults()
{
    for (const auto &r: { std::pair<double, double>{ 400, 200 }, { 300, 300 }, { -5, 300 } })
    {
        Params p = pick(lamp({ brightness(), colorTemp(r.first, r.second) }));
        QCOMPARE(QString::fromStdString(p["color_temp_min"]), QString("150"));
        QCOMPARE(QString::fromStdString(p["color_temp_max"]), QString("500"));
    }
}

void tst_Zigbee2mqtt::aColorLampWithColorTempGetsTheModeAndTheBounds()
{
    Params p = pick(lamp({ state(), brightness(), colorXy(), colorTemp(153, 500) }));
    QCOMPARE(QString::fromStdString(p["type"]), QString("MqttOutputLightRGB"));
    QCOMPARE(QString::fromStdString(p["path_color_temp"]), QString("color_temp"));
    QCOMPARE(QString::fromStdString(p["path_color_mode"]), QString("color_mode"));
    QCOMPARE(QString::fromStdString(p["color_temp_min"]), QString("153"));
    QCOMPARE(QString::fromStdString(p["color_temp_max"]), QString("500"));
    QCOMPARE(QString::fromStdString(p["data_color_temp"]),
             QString("{\"color_temp\":__##VALUE_COLOR_TEMP##__}"));
}

void tst_Zigbee2mqtt::lampsWithoutColorTempHaveNoColorTempParameters()
{
    for (const QByteArray &d: { lamp({ state(), brightness() }), lamp({ state(), brightness(), colorXy() }),
                                lamp({ state() }) })
    {
        Params p = pick(d);
        for (const char *k: { "path_color_temp", "data_color_temp", "color_temp_unit", "color_temp_min",
                              "color_temp_max", "path_color_mode" })
            QVERIFY2(!p.Exists(k), k);
    }
}

void tst_Zigbee2mqtt::aColorTempLampWithoutBrightnessStaysAPlainLight()
{
    Params p = pick(lamp({ state(), colorTemp(153, 500) }));
    QCOMPARE(QString::fromStdString(p["type"]), QString("MqttOutputLight"));
    QVERIFY(!p.Exists("path_color_temp"));
}

Params tst_Zigbee2mqtt::pick(const QByteArray &devs)
{
    FakeMqttBroker broker;
    broker.retained << qMakePair(QString("zigbee2mqtt/bridge/devices"), devs);
    const quint16 port = broker.start();

    DialogZigbee2mqtt d;
    d.show();
    fill(d, port, "", "");
    QTest::mouseClick(d.findChild<QPushButton *>("pushButtonConnect"), Qt::LeftButton);
    auto *tree = d.findChild<QTreeView *>("treeDevices");
    auto *model = qobject_cast<QStandardItemModel *>(tree->model());
    if (!QTest::qWaitFor([&] { return model->rowCount() == 1; }))
        return Params();
    tree->setCurrentIndex(model->item(0)->child(0)->index());
    d.findChild<QDialogButtonBox *>("buttonBox")->button(QDialogButtonBox::Ok)->click();
    return d.getIOParam();
}

void tst_Zigbee2mqtt::aDimmerLampGetsTheScaleAndTheStateParameters()
{
    Params p = pick(lamp({ state(), brightness() }));
    QCOMPARE(QString::fromStdString(p["type"]), QString("MqttOutputLightDimmer"));
    QCOMPARE(QString::fromStdString(p["path"]), QString("brightness"));
    QCOMPARE(QString::fromStdString(p["data"]), QString("{\"brightness\": \"__##VALUE##__\"}"));
    QCOMPARE(QString::fromStdString(p["in_expr"]), QString("x / 2.54"));
    QCOMPARE(QString::fromStdString(p["out_expr"]), QString("x * 2.54"));
    QCOMPARE(QString::fromStdString(p["path_state"]), QString("state"));
    QCOMPARE(QString::fromStdString(p["on_value"]), QString("ON"));
    QCOMPARE(QString::fromStdString(p["off_value"]), QString("OFF"));
    QCOMPARE(QString::fromStdString(p["data_on"]), QString("{\"state\": \"ON\"}"));
    QCOMPARE(QString::fromStdString(p["data_off"]), QString("{\"state\": \"OFF\"}"));
}

void tst_Zigbee2mqtt::aDimmerLampWithoutStateHasNoStateParameters()
{
    Params p = pick(lamp({ brightness() }));
    QCOMPARE(QString::fromStdString(p["type"]), QString("MqttOutputLightDimmer"));
    QCOMPARE(QString::fromStdString(p["out_expr"]), QString("x * 2.54"));
    for (const char *k: { "path_state", "on_value", "off_value", "data_on", "data_off" })
        QVERIFY2(!p.Exists(k), k);
}

void tst_Zigbee2mqtt::theScaleFollowsValueMax()
{
    Params p = pick(lamp({ state("power"), brightness(100) }));
    QCOMPARE(QString::fromStdString(p["in_expr"]), QString("x / 1"));
    QCOMPARE(QString::fromStdString(p["out_expr"]), QString("x * 1"));
    QCOMPARE(QString::fromStdString(p["path_state"]), QString("power"));
    QCOMPARE(QString::fromStdString(p["data_on"]), QString("{\"power\": \"ON\"}"));
}

void tst_Zigbee2mqtt::anOnOffLampBecomesAPlainLight()
{
    Params p = pick(lamp({ state() }));
    QCOMPARE(QString::fromStdString(p["type"]), QString("MqttOutputLight"));
    QCOMPARE(QString::fromStdString(p["path"]), QString("state"));
    QCOMPARE(QString::fromStdString(p["data"]), QString("{\"state\": \"__##VALUE##__\"}"));
    QCOMPARE(QString::fromStdString(p["on_value"]), QString("ON"));
    QCOMPARE(QString::fromStdString(p["off_value"]), QString("OFF"));
    QVERIFY(!p.Exists("in_expr"));
}

void tst_Zigbee2mqtt::aColorLampWithStateGetsTheStateParameters()
{
    Params p = pick(lamp({ state(), brightness(), colorXy() }));
    QCOMPARE(QString::fromStdString(p["type"]), QString("MqttOutputLightRGB"));
    QCOMPARE(QString::fromStdString(p["path_brightness"]), QString("brightness"));
    QCOMPARE(QString::fromStdString(p["path_state"]), QString("state"));
    QCOMPARE(QString::fromStdString(p["on_value"]), QString("ON"));
    QCOMPARE(QString::fromStdString(p["off_value"]), QString("OFF"));
    QCOMPARE(QString::fromStdString(p["data_on"]), QString("{\"state\": \"ON\"}"));
    QCOMPARE(QString::fromStdString(p["data_off"]), QString("{\"state\": \"OFF\"}"));
    QVERIFY(!p.Exists("in_expr"));
    QVERIFY(!p.Exists("out_expr"));
}

void tst_Zigbee2mqtt::aColorLampWithoutStateHasNoStateParameters()
{
    Params p = pick(lamp({ brightness(), colorXy() }));
    QCOMPARE(QString::fromStdString(p["type"]), QString("MqttOutputLightRGB"));
    for (const char *k: { "path_state", "on_value", "off_value", "data_on", "data_off" })
        QVERIFY2(!p.Exists(k), k);
}

void tst_Zigbee2mqtt::nonStandardStateValuesAreUsedAsIs()
{
    Params onoff = pick(lamp({ state("power", "on", "off") }));
    QCOMPARE(QString::fromStdString(onoff["on_value"]), QString("on"));
    QCOMPARE(QString::fromStdString(onoff["off_value"]), QString("off"));
    QCOMPARE(QString::fromStdString(onoff["path"]), QString("power"));

    Params rgb = pick(lamp({ state("power", "1", "0"), brightness(), colorXy() }));
    QCOMPARE(QString::fromStdString(rgb["on_value"]), QString("1"));
    QCOMPARE(QString::fromStdString(rgb["off_value"]), QString("0"));
    QCOMPARE(QString::fromStdString(rgb["data_on"]), QString("{\"power\": \"1\"}"));
    QCOMPARE(QString::fromStdString(rgb["data_off"]), QString("{\"power\": \"0\"}"));
}

void tst_Zigbee2mqtt::theColorPathsFollowTheAxes()
{
    Params p = pick(lamp({ state(), brightness(), colorXy() }));
    QCOMPARE(QString::fromStdString(p["path_x"]), QString("color/x"));
    QCOMPARE(QString::fromStdString(p["path_y"]), QString("color/y"));
}

void tst_Zigbee2mqtt::aLampWithoutStateFallsBackToStateOnOff()
{
    Params p = pick(lamp({}));
    QCOMPARE(QString::fromStdString(p["type"]), QString("MqttOutputLight"));
    QCOMPARE(QString::fromStdString(p["path"]), QString("state"));
    QCOMPARE(QString::fromStdString(p["on_value"]), QString("ON"));
}

void tst_Zigbee2mqtt::nonTextValuesKeepTheirTypeInThePayloads()
{
    Params b = pick(lamp({ stateValue(true, false) }));
    QCOMPARE(QString::fromStdString(b["on_value"]), QString("true"));
    QCOMPARE(QString::fromStdString(b["off_value"]), QString("false"));
    QCOMPARE(QString::fromStdString(b["data"]), QString("{\"power\": __##VALUE##__}"));

    Params n = pick(lamp({ stateValue(1, 0), brightness(), colorXy() }));
    QCOMPARE(QString::fromStdString(n["on_value"]), QString("1"));
    QCOMPARE(QString::fromStdString(n["off_value"]), QString("0"));
    QCOMPARE(QString::fromStdString(n["data_on"]), QString("{\"power\": 1}"));
    QCOMPARE(QString::fromStdString(n["data_off"]), QString("{\"power\": 0}"));
    QCOMPARE(QString::fromStdString(n["data"]), QString("{\"color\":{\"x\":__##VALUE_X##__,\"y\":__##VALUE_Y##__},\"brightness\":__##VALUE_BRIGHTNESS##__}"));

    Params sw = pick(QJsonDocument(QJsonArray{ QJsonObject{ { "type", "Router" }, { "friendly_name", "p" },
        { "definition", QJsonObject{ { "exposes", QJsonArray{ QJsonObject{ { "type", "switch" },
            { "features", QJsonArray{ stateValue(true, false) } } } } } } } } }).toJson());
    QCOMPARE(QString::fromStdString(sw["on_value"]), QString("true"));
    QCOMPARE(QString::fromStdString(sw["data"]), QString("{\"power\": __##VALUE##__}"));
}

void tst_Zigbee2mqtt::theListLabelsEveryLightKindOnce()
{
    const QList<QPair<QJsonArray, QString>> cases{
        { { state() }, "Light output" }, { { state(), brightness() }, "Dimmer" },
        { { brightness(), colorXy() }, "RGB" }, { { colorXy() }, "RGB" } };
    for (const auto &c: cases)
    {
        FakeMqttBroker broker;
        broker.retained << qMakePair(QString("zigbee2mqtt/bridge/devices"), lamp(c.first));
        const quint16 port = broker.start();
        DialogZigbee2mqtt d;
        d.show();
        fill(d, port, "", "");
        QTest::mouseClick(d.findChild<QPushButton *>("pushButtonConnect"), Qt::LeftButton);
        auto *model = qobject_cast<QStandardItemModel *>(d.findChild<QTreeView *>("treeDevices")->model());
        QTRY_COMPARE(model->rowCount(), 1);
        QCOMPARE(model->item(0)->rowCount(), 1);
        QCOMPARE(model->item(0)->child(0, 1)->text(), c.second);
        QVERIFY2(model->item(0)->child(0, 0)->text() != c.second, "name column must not be reused as type");
    }
}

QTEST_MAIN(tst_Zigbee2mqtt)

#include "tst_zigbee2mqtt.moc"
