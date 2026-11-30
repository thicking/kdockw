// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KDockW Contributors

#include "utils/launcherresizecontroller.h"

#include <QGuiApplication>
#include <QMouseEvent>
#include <QQuickItem>
#include <QQuickWindow>
#include <QScreen>
#include <QVariantList>
#include <QVariantMap>
#include <QWindow>

#include <algorithm>
#include <cmath>

LauncherResizeController::LauncherResizeController(QObject *parent)
    : QObject(parent)
{
}

LauncherResizeController::~LauncherResizeController()
{
    detachWindow();
}

QQuickItem *LauncherResizeController::handle() const
{
    return m_handle;
}

void LauncherResizeController::setHandle(QQuickItem *handle)
{
    if (m_handle == handle)
        return;

    if (m_handle)
        disconnect(m_handle, nullptr, this, nullptr);
    if (m_active)
        cancelGesture(QStringLiteral("handle-changed"));
    detachWindow();

    m_handle = handle;
    if (m_handle) {
        connect(m_handle, &QQuickItem::windowChanged, this, [this](QQuickWindow *window) {
            attachToWindow(window);
        });
        connect(m_handle, &QObject::destroyed, this, [this] {
            if (m_active)
                cancelGesture(QStringLiteral("handle-destroyed"));
            detachWindow();
            m_handle = nullptr;
            Q_EMIT handleChanged();
        });
        attachToWindow(m_handle->window());
    }

    Q_EMIT handleChanged();
}

bool LauncherResizeController::active() const
{
    return m_active;
}

int LauncherResizeController::minimumWidth() const
{
    return m_minimumWidth;
}

void LauncherResizeController::setMinimumWidth(int width)
{
    width = std::max(1, width);
    if (m_minimumWidth == width)
        return;
    m_minimumWidth = width;
    Q_EMIT minimumWidthChanged();
}

int LauncherResizeController::minimumHeight() const
{
    return m_minimumHeight;
}

void LauncherResizeController::setMinimumHeight(int height)
{
    height = std::max(1, height);
    if (m_minimumHeight == height)
        return;
    m_minimumHeight = height;
    Q_EMIT minimumHeightChanged();
}

qreal LauncherResizeController::edgeInset() const
{
    return m_edgeInset;
}

void LauncherResizeController::setEdgeInset(qreal inset)
{
    inset = std::max<qreal>(0, inset);
    if (qFuzzyCompare(m_edgeInset, inset))
        return;
    m_edgeInset = inset;
    Q_EMIT edgeInsetChanged();
}

QRectF LauncherResizeController::availableGeometry() const
{
    return m_availableGeometry;
}

void LauncherResizeController::setAvailableGeometry(const QRectF &geometry)
{
    if (m_availableGeometry == geometry)
        return;
    m_availableGeometry = geometry;
    Q_EMIT availableGeometryChanged();
}

qreal LauncherResizeController::surfaceOriginX() const
{
    return m_surfaceOriginX;
}

void LauncherResizeController::setSurfaceOriginX(qreal x)
{
    if (qFuzzyCompare(m_surfaceOriginX, x))
        return;
    m_surfaceOriginX = x;
    Q_EMIT surfaceOriginXChanged();
}

qreal LauncherResizeController::surfaceOriginY() const
{
    return m_surfaceOriginY;
}

void LauncherResizeController::setSurfaceOriginY(qreal y)
{
    if (qFuzzyCompare(m_surfaceOriginY, y))
        return;
    m_surfaceOriginY = y;
    Q_EMIT surfaceOriginYChanged();
}

QString LauncherResizeController::style() const
{
    return m_style;
}

void LauncherResizeController::setStyle(const QString &style)
{
    if (m_style == style)
        return;
    m_style = style;
    if (m_active && m_gestureStyle != m_style)
        cancelGesture(QStringLiteral("style-changed"));
    Q_EMIT styleChanged();
}

bool LauncherResizeController::traceEnabled() const
{
    return m_traceEnabled;
}

void LauncherResizeController::setTraceEnabled(bool enabled)
{
    if (m_traceEnabled == enabled)
        return;
    m_traceEnabled = enabled;
    Q_EMIT traceEnabledChanged();
}

void LauncherResizeController::cancel()
{
    cancelGesture(QStringLiteral("explicit"));
}

void LauncherResizeController::attachToWindow(QQuickWindow *window)
{
    if (m_window == window)
        return;

    if (m_active)
        cancelGesture(QStringLiteral("window-changed"));

    if (m_window) {
        disconnect(m_window, nullptr, this, nullptr);
        m_window->removeEventFilter(this);
    }

    m_window = window;
    if (!m_window)
        return;

    m_window->installEventFilter(this);
    connect(m_window, &QObject::destroyed, this, [this] {
        if (m_active)
            cancelGesture(QStringLiteral("window-destroyed"));
        m_window = nullptr;
    });
    connect(m_window, &QWindow::screenChanged, this, [this](QScreen *) {
        if (m_active)
            cancelGesture(QStringLiteral("screen-changed"));
    });
    connect(m_window, &QWindow::visibleChanged, this, [this](bool visible) {
        if (!visible && m_active)
            cancelGesture(QStringLiteral("hidden"));
    });
}

void LauncherResizeController::detachWindow()
{
    if (!m_window)
        return;
    disconnect(m_window, nullptr, this, nullptr);
    m_window->removeEventFilter(this);
    m_window = nullptr;
}

bool LauncherResizeController::eventFilter(QObject *watched, QEvent *event)
{
    if (watched != m_window || !m_window)
        return false;

    switch (event->type()) {
    case QEvent::MouseButtonPress: {
        auto *mouse = static_cast<QMouseEvent *>(event);
        if (mouse->button() != Qt::LeftButton) {
            if (m_active)
                cancelGesture(QStringLiteral("other-button"));
            return false;
        }
        if (!m_handle)
            return false;
        if (!m_handle->contains(m_handle->mapFromScene(mouse->position())))
            return false;
        return beginGesture(*mouse);
    }
    case QEvent::MouseMove: {
        if (!m_active)
            return false;
        auto *mouse = static_cast<QMouseEvent *>(event);
        if (!mouse->buttons().testFlag(Qt::LeftButton)) {
            cancelGesture(QStringLiteral("button-lost"));
            return true;
        }
        updateGesture(*mouse);
        return true;
    }
    case QEvent::MouseButtonRelease: {
        if (!m_active)
            return false;
        auto *mouse = static_cast<QMouseEvent *>(event);
        if (mouse->button() != Qt::LeftButton)
            return false;
        finishGesture();
        return true;
    }
    case QEvent::Hide:
    case QEvent::Close:
    case QEvent::WindowDeactivate:
        if (m_active)
            cancelGesture(QStringLiteral("window-event"));
        return false;
    default:
        return false;
    }
}

bool LauncherResizeController::beginGesture(const QMouseEvent &event)
{
    if (m_active || !m_window)
        return false;

    QScreen *screen = gestureScreen();
    if (!screen)
        return false;

    m_startTopLeft = m_window->position();
    m_startPointer = m_startTopLeft + event.position();
    m_startSize = m_window->size();
    if (m_startSize.width() < 1 || m_startSize.height() < 1)
        return false;

    const QRectF workGlobal = m_availableGeometry.width() > 0 && m_availableGeometry.height() > 0
        ? m_availableGeometry
        : QRectF(screen->availableGeometry());
    m_workArea = workGlobal.translated(-QPointF(m_surfaceOriginX, m_surfaceOriginY));
    m_gestureStyle = m_style;
    m_lastWidth = m_startSize.width();
    m_lastHeight = m_startSize.height();
    m_active = true;
    Q_EMIT activeChanged();
    Q_EMIT gestureStarted(m_gestureStyle);

    tracePhase(QStringLiteral("press"), {
        {QStringLiteral("pointer"), QVariantList{m_startPointer.x(), m_startPointer.y()}},
        {QStringLiteral("start"), QVariantList{m_startTopLeft.x(), m_startTopLeft.y(),
                                               m_startSize.width(), m_startSize.height()}},
        {QStringLiteral("work"), QVariantList{m_workArea.x(), m_workArea.y(),
                                              m_workArea.width(), m_workArea.height()}},
        {QStringLiteral("native"), QVariantList{m_startTopLeft.x(), m_startTopLeft.y(),
                                                m_startSize.width(), m_startSize.height()}},
    });
    return true;
}

void LauncherResizeController::updateGesture(const QMouseEvent &event)
{
    if (!m_active || !m_window)
        return;

    const QPointF sample = m_window->position() + event.position();
    const QPointF delta = sample - m_startPointer;

    QRectF work = m_workArea;
    const qreal inset = m_edgeInset;
    if (work.width() > inset * 2 && work.height() > inset * 2)
        work.adjust(inset, inset, -inset, -inset);
    if (work.width() < 1 || work.height() < 1)
        work = m_workArea;
    if (work.width() < 1 || work.height() < 1) {
        cancelGesture(QStringLiteral("empty-work-area"));
        return;
    }

    const int maxWidth = std::max(1, static_cast<int>(std::floor(work.width())));
    const int maxHeight = std::max(1, static_cast<int>(std::floor(work.height())));
    const int minWidth = std::clamp(m_minimumWidth, 1, maxWidth);
    const int minHeight = std::clamp(m_minimumHeight, 1, maxHeight);

    const int width = std::clamp(qRound(m_startSize.width() + delta.x()), minWidth, maxWidth);
    const int height = std::clamp(qRound(m_startSize.height() + delta.y()), minHeight, maxHeight);

    // Size is clamped first, then the top-left is moved only as far as needed
    // to keep the complete rectangle inside the work area. This lets a
    // bottom-dock popup grow by moving its top edge up instead of blocking
    // downward growth at the work-area edge.
    qreal x = m_startTopLeft.x();
    if (width >= maxWidth)
        x = work.left();
    else
        x = std::clamp(x, work.left(), work.right() - width);
    qreal y = m_startTopLeft.y();
    if (height >= maxHeight)
        y = work.top();
    else
        y = std::clamp(y, work.top(), work.bottom() - height);

    const QRectF screenRect(x + m_surfaceOriginX, y + m_surfaceOriginY,
                            width, height);

    m_lastWidth = width;
    m_lastHeight = height;
    Q_EMIT geometryRequested(screenRect);

    tracePhase(QStringLiteral("move"), {
        {QStringLiteral("pointer"), QVariantList{sample.x(), sample.y()}},
        {QStringLiteral("delta"), QVariantList{delta.x(), delta.y()}},
        {QStringLiteral("requested"), QVariantList{screenRect.x(), screenRect.y(),
                                                    screenRect.width(), screenRect.height()}},
        {QStringLiteral("native"), QVariantList{m_window->position().x(), m_window->position().y(),
                                                m_window->width(), m_window->height()}},
    });
}

void LauncherResizeController::finishGesture()
{
    if (!m_active)
        return;

    m_active = false;
    Q_EMIT activeChanged();
    Q_EMIT gestureFinished(m_gestureStyle, m_lastWidth, m_lastHeight);
    tracePhase(QStringLiteral("release"), {
        {QStringLiteral("size"), QVariantList{m_lastWidth, m_lastHeight}},
    });
}

void LauncherResizeController::cancelGesture(const QString &reason)
{
    if (!m_active)
        return;

    m_active = false;
    Q_EMIT activeChanged();
    Q_EMIT gestureCanceled(m_gestureStyle);
    tracePhase(QStringLiteral("cancel"), {
        {QStringLiteral("reason"), reason},
    });
}

QScreen *LauncherResizeController::gestureScreen() const
{
    if (!m_window)
        return QGuiApplication::primaryScreen();
    if (QScreen *screen = m_window->screen())
        return screen;
    if (QScreen *screen = QGuiApplication::screenAt(m_window->position()))
        return screen;
    return QGuiApplication::primaryScreen();
}

void LauncherResizeController::tracePhase(const QString &phase, const QVariantMap &data)
{
    if (!m_traceEnabled)
        return;
    QVariantMap payload = data;
    payload.insert(QStringLiteral("style"), m_style);
    payload.insert(QStringLiteral("active"), m_active);
    Q_EMIT trace(phase, payload);
}
