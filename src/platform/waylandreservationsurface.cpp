// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KDockW contributors

#include "waylandreservationsurface.h"

#include <LayerShellQt/Window>

#include <QGuiApplication>
#include <QLoggingCategory>
#include <QPainter>
#include <QRasterWindow>
#include <QScreen>
#include <QSurfaceFormat>

Q_LOGGING_CATEGORY(lcReservationSurface, "kdockw.platform.reservation")

namespace kdockw
{

namespace
{

class ReservationWindow final : public QRasterWindow
{
public:
    ReservationWindow()
    {
        QSurfaceFormat format = QSurfaceFormat::defaultFormat();
        format.setAlphaBufferSize(8);
        setFormat(format);
        setTitle(QStringLiteral("KDockW reservation"));
        setFlag(Qt::WindowTransparentForInput, true);
        setFlag(Qt::WindowDoesNotAcceptFocus, true);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setCompositionMode(QPainter::CompositionMode_Source);
        painter.fillRect(QRect(0, 0, width(), height()), Qt::transparent);
    }
};

QSize surfaceSize(const ReservationSurfaceSpec &spec)
{
    const bool vertical = spec.edge == DockPlatform::Edge::Left || spec.edge == DockPlatform::Edge::Right;
    return vertical ? QSize(spec.depth, spec.span) : QSize(spec.span, spec.depth);
}

LayerShellQt::Window::Anchors singleEdgeAnchors(DockPlatform::Edge edge)
{
    LayerShellQt::Window::Anchors anchors;
    switch (edge) {
    case DockPlatform::Edge::Top:
        anchors.setFlag(LayerShellQt::Window::AnchorTop);
        break;
    case DockPlatform::Edge::Bottom:
        anchors.setFlag(LayerShellQt::Window::AnchorBottom);
        break;
    case DockPlatform::Edge::Left:
        anchors.setFlag(LayerShellQt::Window::AnchorLeft);
        break;
    case DockPlatform::Edge::Right:
        anchors.setFlag(LayerShellQt::Window::AnchorRight);
        break;
    }
    return anchors;
}

} // namespace

WaylandReservationSurface::~WaylandReservationSurface()
{
    destroy();
}

bool WaylandReservationSurface::create(const ReservationSurfaceSpec &spec)
{
    destroy();
    if (!spec.isValid()) {
        return false;
    }

    auto *window = new ReservationWindow;
    window->setScreen(spec.screen);
#ifdef KDOCKW_COMPAT_NO_LAYERSHELL_SCREEN
    if (!window->handle()) {
        window->setPosition(spec.screen->geometry().topLeft());
    }
#endif

    auto *layerWindow = LayerShellQt::Window::get(window);
    if (!layerWindow) {
        qCWarning(lcReservationSurface) << "LayerShellQt::Window::get() returned null";
        delete window;
        return false;
    }

    layerWindow->setLayer(LayerShellQt::Window::LayerBottom);
    // KWin maps this namespace to the Dock window type. That keeps the
    // reservation surface out of Show Desktop and gives it a layer-surface role.
    layerWindow->setScope(QStringLiteral("dock"));
    layerWindow->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityNone);
    layerWindow->setCloseOnDismissed(false);
    layerWindow->setAnchors(singleEdgeAnchors(spec.edge));
    layerWindow->setExclusiveZone(spec.depth);
    layerWindow->setMargins({});
#ifdef KDOCKW_COMPAT_NO_LAYERSHELL_SCREEN
    layerWindow->setScreenConfiguration(LayerShellQt::Window::ScreenFromQWindow);
#else
    layerWindow->setScreen(spec.screen);
#endif
    const QSize size = surfaceSize(spec);
#ifdef KDOCKW_COMPAT_NO_LAYERSHELL_DESIRED_SIZE
    window->resize(size);
#else
    layerWindow->setDesiredSize(size);
#endif
    window->show();
    if (!window->isVisible()) {
        qCWarning(lcReservationSurface) << "reservation surface did not become visible";
        delete window;
        return false;
    }

    m_window = window;
    m_layerWindow = layerWindow;
    m_spec = spec;
    qCInfo(lcReservationSurface) << "reservation surface created"
                                 << "edge=" << static_cast<int>(spec.edge)
                                 << "span=" << spec.span
                                 << "depth=" << spec.depth
                                 << "zone=" << layerWindow->exclusionZone();
    return true;
}

void WaylandReservationSurface::destroy()
{
    if (!m_window) {
        return;
    }
    m_window->hide();
    m_window->destroy();
    delete m_window;
    m_window = nullptr;
    m_layerWindow = nullptr;
    m_spec = {};
    qCInfo(lcReservationSurface) << "reservation surface destroyed";
}

bool WaylandReservationSurface::isActive() const
{
    return m_window && m_window->isVisible() && m_layerWindow
        && m_layerWindow->exclusionZone() == m_spec.depth;
}

} // namespace kdockw
