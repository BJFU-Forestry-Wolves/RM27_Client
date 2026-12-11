#include "core/MapCoordinateMapper.h"
#include "core/RulesetProfile.h"

#include <QtTest/QtTest>
#include <array>
#include <cmath>
#include <limits>

using namespace RM;

class TestMapCoordinateMapper : public QObject {
    Q_OBJECT

private slots:
    void roundTrip_data() {
        QTest::addColumn<bool>("threeVsThree");
        QTest::newRow("12x8") << true;
        QTest::newRow("5x5") << false;
    }

    void roundTrip() {
        QFETCH(bool, threeVsThree);
        MapCoordinateMapper mapper;
        mapper.applyRuleset(rulesetProfile(threeVsThree ? RulesetId::Rmul2027_3v3
                                                        : RulesetId::Rmul2027_1v1));
        const float width = threeVsThree ? 12 : 5;
        const float height = threeVsThree ? 8 : 5;
        mapper.setMapRect(QRectF(20, 40, 480, 320));
        QVERIFY(mapper.isCalibrated());

        const std::array fieldPoints{QPointF(0, 0), QPointF(width, 0), QPointF(0, height),
                                     QPointF(width, height), QPointF(width / 2, height / 2)};
        const std::array mapPoints{QPointF(20, 40), QPointF(500, 40), QPointF(20, 360),
                                   QPointF(500, 360), QPointF(260, 200)};
        const std::array normalizedPoints{QPointF(0, 0), QPointF(1, 0), QPointF(0, 1),
                                          QPointF(1, 1), QPointF(0.5, 0.5)};
        for (const bool flipped : {false, true}) {
            mapper.setViewFlipped(flipped);
            for (std::size_t i = 0; i < fieldPoints.size(); ++i) {
                const auto view = flipped && i < 4 ? 3 - i : i;
                const auto field = fieldPoints[i];
                const auto map = mapPoints[view];
                const auto normalized = normalizedPoints[view];
                QCOMPARE(mapper.battlefieldToMap(field.x(), field.y()), map);
                QCOMPARE(mapper.mapToBattlefield(map.x(), map.y()), field);
                QCOMPARE(mapper.battlefieldToNormalized(field.x(), field.y()), normalized);
                QCOMPARE(mapper.normalizedToBattlefield(normalized.x(), normalized.y()), field);
            }
            QCOMPARE(mapper.yawToCanvasAngle(30), flipped ? 240.0f : 60.0f);
        }

        mapper.setViewFlipped(false);
        QCOMPARE(mapper.battlefieldToMap(-2, height + 2), QPointF(20, 360));
        QCOMPARE(mapper.mapToBattlefield(502, 39), QPointF(width, 0));
        QCOMPARE(mapper.normalizedToBattlefield(2, -1), QPointF(width, 0));
        const float nan = std::numeric_limits<float>::quiet_NaN();
        QVERIFY(!std::isfinite(mapper.battlefieldToMap(nan, 0).x()));
        QVERIFY(!std::isfinite(mapper.mapToBattlefield(nan, 0).x()));
    }

    void uncalibrated() {
        MapCoordinateMapper mapper;
        QVERIFY(!mapper.isCalibrated());
        QCOMPARE(mapper.battlefieldToMap(4, 5), QPointF(4, 5));
        QCOMPARE(mapper.mapToBattlefield(4, 5), QPointF(4, 5));
        QCOMPARE(mapper.battlefieldToNormalized(56, 30), QPointF(2, 2));

        mapper.applyRuleset(rulesetProfile(RulesetId::Rmul2027_3v3));
        for (const auto &rect : {QRectF(), QRectF(0, 0, -1, 10),
                                 QRectF(0, 0, std::numeric_limits<double>::infinity(), 10)}) {
            mapper.setMapRect(rect);
            QVERIFY(!mapper.isCalibrated());
            QVERIFY(!std::isfinite(mapper.battlefieldToMap(4, 5).x()));
            QVERIFY(!std::isfinite(mapper.mapToBattlefield(4, 5).x()));
        }
        QCOMPARE(mapper.battlefieldToNormalized(6, 4), QPointF(0.5, 0.5));
        auto invalidProfile = rulesetProfile(RulesetId::Rmul2027_3v3);
        invalidProfile.battlefieldWidth = 0.0f;
        mapper.applyRuleset(invalidProfile);
        mapper.setMapRect(QRectF(0, 0, 120, 80));
        QVERIFY(!mapper.isCalibrated());
        QVERIFY(!std::isfinite(mapper.battlefieldToNormalized(6, 4).x()));
        QVERIFY(!std::isfinite(mapper.normalizedToBattlefield(0.5f, 0.5f).x()));
    }
};

QTEST_GUILESS_MAIN(TestMapCoordinateMapper)
#include "test_map_coordinate_mapper.moc"
