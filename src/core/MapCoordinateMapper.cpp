#include "MapCoordinateMapper.h"
#include "RulesetProfile.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace RM {
namespace {
bool positiveFinite(double value) {
    return std::isfinite(value) && value > 0.0;
}

QPointF invalidPoint() {
    const auto nan = std::numeric_limits<double>::quiet_NaN();
    return QPointF(nan, nan);
}
} // namespace

MapCoordinateMapper::MapCoordinateMapper(QObject *parent) : QObject(parent) {}

void MapCoordinateMapper::setBattlefieldSize(float width, float height) {
    QMutexLocker lock(&m_mutex);
    m_battlefieldW = positiveFinite(width) ? width : DEFAULT_BATTLEFIELD_W;
    m_battlefieldH = positiveFinite(height) ? height : DEFAULT_BATTLEFIELD_H;
}

float MapCoordinateMapper::battlefieldWidth() const {
    QMutexLocker lock(&m_mutex);
    return m_battlefieldW;
}

float MapCoordinateMapper::battlefieldHeight() const {
    QMutexLocker lock(&m_mutex);
    return m_battlefieldH;
}

void MapCoordinateMapper::applyRuleset(const RulesetProfile &profile) {
    QMutexLocker lock(&m_mutex);
    m_battlefieldW = profile.battlefieldWidth;
    m_battlefieldH = profile.battlefieldHeight;
    m_clipToBounds = true;
}

bool MapCoordinateMapper::isCalibrated() const {
    QMutexLocker lock(&m_mutex);
    return hasValidBattlefield() && hasValidMapRect();
}

void MapCoordinateMapper::setViewFlipped(bool flipped) {
    QMutexLocker lock(&m_mutex);
    m_viewFlipped = flipped;
}

void MapCoordinateMapper::setMapRect(const QRectF &rect) {
    QMutexLocker lock(&m_mutex);
    m_mapRect = rect;
}

QRectF MapCoordinateMapper::mapRect() const {
    QMutexLocker lock(&m_mutex);
    return m_mapRect;
}

bool MapCoordinateMapper::hasValidBattlefield() const {
    return positiveFinite(m_battlefieldW) && positiveFinite(m_battlefieldH);
}

bool MapCoordinateMapper::hasValidMapRect() const {
    return positiveFinite(m_mapRect.width()) && positiveFinite(m_mapRect.height()) &&
           std::isfinite(m_mapRect.left()) && std::isfinite(m_mapRect.top()) &&
           std::isfinite(m_mapRect.right()) && std::isfinite(m_mapRect.bottom());
}

QPointF MapCoordinateMapper::transformNormalized(double x, double y) const {
    if (!hasValidBattlefield() || !std::isfinite(x) || !std::isfinite(y)) {
        return invalidPoint();
    }
    if (m_clipToBounds) {
        x = std::clamp(x, 0.0, 1.0);
        y = std::clamp(y, 0.0, 1.0);
    }
    return m_viewFlipped ? QPointF(1.0 - x, 1.0 - y) : QPointF(x, y);
}

QPointF MapCoordinateMapper::battlefieldToMap(float fieldX, float fieldY) const {
    QMutexLocker lock(&m_mutex);
    if (!hasValidBattlefield() || !hasValidMapRect()) {
        return m_clipToBounds ? invalidPoint() : QPointF(fieldX, fieldY);
    }
    const auto normalized = transformNormalized(double(fieldX) / m_battlefieldW,
                                                double(fieldY) / m_battlefieldH);
    return QPointF(m_mapRect.x() + normalized.x() * m_mapRect.width(),
                   m_mapRect.y() + normalized.y() * m_mapRect.height());
}

QPointF MapCoordinateMapper::mapToBattlefield(float mapX, float mapY) const {
    QMutexLocker lock(&m_mutex);
    if (!hasValidBattlefield() || !hasValidMapRect()) {
        return m_clipToBounds ? invalidPoint() : QPointF(mapX, mapY);
    }
    const auto normalized = transformNormalized((mapX - m_mapRect.x()) / m_mapRect.width(),
                                                (mapY - m_mapRect.y()) / m_mapRect.height());
    return QPointF(normalized.x() * m_battlefieldW, normalized.y() * m_battlefieldH);
}

QPointF MapCoordinateMapper::battlefieldToNormalized(float fieldX, float fieldY) const {
    QMutexLocker lock(&m_mutex);
    if (!hasValidBattlefield()) {
        return invalidPoint();
    }
    if (!m_clipToBounds && !m_viewFlipped) {
        return QPointF(fieldX / m_battlefieldW, fieldY / m_battlefieldH);
    }
    return transformNormalized(double(fieldX) / m_battlefieldW, double(fieldY) / m_battlefieldH);
}

QPointF MapCoordinateMapper::normalizedToBattlefield(float nx, float ny) const {
    QMutexLocker lock(&m_mutex);
    if (!m_clipToBounds && !m_viewFlipped) {
        return QPointF(nx * m_battlefieldW, ny * m_battlefieldH);
    }
    const auto normalized = transformNormalized(nx, ny);
    return QPointF(normalized.x() * m_battlefieldW, normalized.y() * m_battlefieldH);
}

float MapCoordinateMapper::yawToCanvasAngle(float yawDeg) const {
    QMutexLocker lock(&m_mutex);
    // 战场 yaw (北=0, 顺时针+) → Canvas 角度 (东=0, 顺时针+)
    return (m_viewFlipped ? 270.0f : 90.0f) - yawDeg;
}

} // namespace RM
