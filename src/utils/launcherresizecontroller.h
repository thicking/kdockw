// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KDockW Contributors

#pragma once

#include <QObject>
#include <QPointer>
#include <QRectF>
#include <QSize>
#include <QString>
#include <QVariantMap>

#include <QQuickItem>
#include <QQuickWindow>

class QEvent;
class QMouseEvent;
class QScreen;
class QWindow;

/**
 * Popup-window-scoped pointer resize for the Application Launcher.
 *
 * Qt 6.10's QQuickPopupWindow clears and restores the exclusive pointer grab
 * while forwarding held moves to the popup. A QML DragHandler observes the
 * temporary UngrabExclusive as the end of its gesture, so the popup stops
 * resizing after the first sample. This controller filters the native popup
 * window before QQuickPopupWindow::event() and owns the gesture itself.
 *
 * The filter is scoped to the launcher popup window and only consumes left
 * presses inside the supplied handle plus the held moves and release that
 * belong to that gesture.
 */
class LauncherResizeController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QQuickItem *handle READ handle WRITE setHandle NOTIFY handleChanged)
    Q_PROPERTY(bool active READ active NOTIFY activeChanged)
    Q_PROPERTY(int minimumWidth READ minimumWidth WRITE setMinimumWidth NOTIFY minimumWidthChanged)
    Q_PROPERTY(int minimumHeight READ minimumHeight WRITE setMinimumHeight NOTIFY minimumHeightChanged)
    Q_PROPERTY(qreal edgeInset READ edgeInset WRITE setEdgeInset NOTIFY edgeInsetChanged)
    Q_PROPERTY(QRectF availableGeometry READ availableGeometry WRITE setAvailableGeometry NOTIFY availableGeometryChanged)
    Q_PROPERTY(qreal surfaceOriginX READ surfaceOriginX WRITE setSurfaceOriginX NOTIFY surfaceOriginXChanged)
    Q_PROPERTY(qreal surfaceOriginY READ surfaceOriginY WRITE setSurfaceOriginY NOTIFY surfaceOriginYChanged)
    Q_PROPERTY(QString style READ style WRITE setStyle NOTIFY styleChanged)
    Q_PROPERTY(bool traceEnabled READ traceEnabled WRITE setTraceEnabled NOTIFY traceEnabledChanged)

public:
    explicit LauncherResizeController(QObject *parent = nullptr);
    ~LauncherResizeController() override;

    [[nodiscard]] QQuickItem *handle() const;
    void setHandle(QQuickItem *handle);

    [[nodiscard]] bool active() const;

    [[nodiscard]] int minimumWidth() const;
    void setMinimumWidth(int width);

    [[nodiscard]] int minimumHeight() const;
    void setMinimumHeight(int height);

    [[nodiscard]] qreal edgeInset() const;
    void setEdgeInset(qreal inset);

    [[nodiscard]] QRectF availableGeometry() const;
    void setAvailableGeometry(const QRectF &geometry);

    [[nodiscard]] qreal surfaceOriginX() const;
    void setSurfaceOriginX(qreal x);
    [[nodiscard]] qreal surfaceOriginY() const;
    void setSurfaceOriginY(qreal y);

    [[nodiscard]] QString style() const;
    void setStyle(const QString &style);

    [[nodiscard]] bool traceEnabled() const;
    void setTraceEnabled(bool enabled);

    Q_INVOKABLE void cancel();

Q_SIGNALS:
    void handleChanged();
    void activeChanged();
    void minimumWidthChanged();
    void minimumHeightChanged();
    void edgeInsetChanged();
    void availableGeometryChanged();
    void surfaceOriginXChanged();
    void surfaceOriginYChanged();
    void styleChanged();
    void traceEnabledChanged();

    void geometryRequested(const QRectF &screenRect);
    void gestureStarted(const QString &style);
    void gestureFinished(const QString &style, int width, int height);
    void gestureCanceled(const QString &style);
    void trace(const QString &phase, const QVariantMap &data);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void attachToWindow(QQuickWindow *window);
    void detachWindow();
    bool beginGesture(const QMouseEvent &event);
    void updateGesture(const QMouseEvent &event);
    void finishGesture();
    void cancelGesture(const QString &reason);
    [[nodiscard]] QScreen *gestureScreen() const;
    void tracePhase(const QString &phase, const QVariantMap &data = {});

    QPointer<QQuickItem> m_handle;
    QPointer<QQuickWindow> m_window;
    bool m_active = false;
    int m_minimumWidth = 360;
    int m_minimumHeight = 320;
    qreal m_edgeInset = 12;
    QRectF m_availableGeometry;
    qreal m_surfaceOriginX = 0;
    qreal m_surfaceOriginY = 0;
    QString m_style = QStringLiteral("launchpad");
    QString m_gestureStyle;
    bool m_traceEnabled = false;
    QPointF m_startPointer;
    QPointF m_startTopLeft;
    QSize m_startSize;
    QRectF m_workArea;
    int m_lastWidth = 1;
    int m_lastHeight = 1;
};
