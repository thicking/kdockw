// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Krema Contributors

#pragma once

#include "platform/dockplatform.h"
#include "platform/pointerfocustracker.h"
#include "unlockrecoverypolicy.h"
#include "style/backgroundstyle.h"

#include <QPointer>
#include <QFile>
#include <QQuickView>
#include <QVariant>
#include <QElapsedTimer>
#include <QHash>
#include <QRegion>

#include <memory>
#ifdef KDOCKW_DIAGNOSTIC_BUILD
class QTimer;
#endif

namespace TaskManager
{
class ActivityInfo;
class TasksModel;
class VirtualDesktopInfo;
}

class KDockWSettings;
class QScreen;
class QResizeEvent;
class QLocalServer;
class QLocalSocket;

namespace kdockw
{

class DockReservationController;
class DockVisibilityController;
class DockPresentationModel;
class IconDiagnostics;
class ScreenSettings;
class TaskIconProvider;

/**
 * Main dock window.
 *
 * DockView is a QQuickView that displays the dock QML UI.
 * It owns the platform backend and exposes configuration
 * properties to QML via Q_PROPERTY.
 */
class DockView : public QQuickView
{
    Q_OBJECT

    Q_PROPERTY(QColor backgroundColor READ backgroundColor NOTIFY backgroundColorChanged)
    /// Resolved background for KDockW-owned popups. Matches the dock for
    /// Panel Inherit, Tinted and Acrylic; Transparent uses neutral glass.
    Q_PROPERTY(QColor popupBackgroundColor READ popupBackgroundColor NOTIFY popupAppearanceChanged)
    Q_PROPERTY(bool popupBlurEnabled READ popupBlurEnabled NOTIFY popupAppearanceChanged)
    Q_PROPERTY(bool popupContrastEnabled READ popupContrastEnabled NOTIFY popupAppearanceChanged)
    Q_PROPERTY(int backgroundStyleType READ backgroundStyleType NOTIFY backgroundStyleTypeChanged)
    Q_PROPERTY(int floatingPadding READ floatingPadding NOTIFY floatingPaddingChanged)
    Q_PROPERTY(int iconCacheVersion READ iconCacheVersion NOTIFY iconCacheVersionChanged)
    Q_PROPERTY(int edge READ edge NOTIFY edgeChanged)
    Q_PROPERTY(bool isVertical READ isVertical NOTIFY edgeChanged)
    Q_PROPERTY(int tooltipReserve READ tooltipReserve WRITE setTooltipReserve NOTIFY tooltipReserveChanged)
    Q_PROPERTY(QRect screenGeometry READ screenGeometry NOTIFY screenGeometryChanged)
    Q_PROPERTY(QRect availableGeometry READ availableGeometry NOTIFY availableGeometryChanged)
    /// Effective primary-axis icon size after adaptive fitting. Equal to the
    /// configured size when the dock fits; never written back to settings.
    Q_PROPERTY(qreal effectiveIconSize READ effectiveIconSize NOTIFY effectiveIconSizeChanged)
    Q_PROPERTY(qreal effectiveIconSpacing READ effectiveIconSpacing NOTIFY effectiveIconSpacingChanged)
    /// Residual primary-axis overflow at the minimum effective icon size.
    Q_PROPERTY(qreal adaptiveOverflowLength READ adaptiveOverflowLength NOTIFY adaptiveSizingChanged)
    Q_PROPERTY(bool adaptiveSizingActive READ adaptiveSizingActive NOTIFY adaptiveSizingChanged)
    Q_PROPERTY(bool overflowActive READ overflowActive NOTIFY overflowChanged)
    Q_PROPERTY(int visibleDockRowCount READ visibleDockRowCount NOTIFY overflowChanged)
    /// Whether the compositor's pointer focus is on the dock surface. Unlike
    /// Qt's hover state this ignores the leave QtWayland fakes for a popup
    /// grab (see PointerFocusTracker). False without a Wayland pointer.
    Q_PROPERTY(bool pointerInside READ isPointerInside NOTIFY pointerInsideChanged)
    Q_PROPERTY(bool pointerFocusKnown READ pointerFocusKnown NOTIFY pointerFocusWindowChanged)
    Q_PROPERTY(QWindow *pointerFocusWindow READ pointerFocusWindow NOTIFY pointerFocusWindowChanged)
    /// 0 selects Qt Quick fallback; 1 selects the active Wayland tracker even
    /// while focus is temporarily outside the dock.
    Q_PROPERTY(int pointerSourceMode READ pointerSourceMode NOTIFY pointerSourceModeChanged)
    Q_PROPERTY(bool pointerSampleValid READ pointerSampleValid NOTIFY pointerSampleChanged)
    Q_PROPERTY(QPointF pointerSamplePosition READ pointerSamplePosition NOTIFY pointerSampleChanged)
    Q_PROPERTY(quint64 pointerSampleSequence READ pointerSampleSequence NOTIFY pointerSampleChanged)
    Q_PROPERTY(quint64 pointerSampleSurfaceId READ pointerSampleSurfaceId NOTIFY pointerSampleChanged)
    Q_PROPERTY(quint64 pointerSampleSurfaceGeneration READ pointerSampleSurfaceGeneration NOTIFY pointerSampleChanged)
    Q_PROPERTY(QWindow *pointerSampleFocusWindow READ pointerSampleFocusWindow NOTIFY pointerSampleChanged)
    Q_PROPERTY(bool performanceDiagnosticsEnabled READ performanceDiagnosticsEnabled CONSTANT)
    Q_PROPERTY(bool mediaPopupTraceEnabled READ mediaPopupTraceEnabled CONSTANT)
    Q_PROPERTY(bool mediaHoverDebugEnabled READ mediaHoverDebugEnabled CONSTANT)
    Q_PROPERTY(bool hoverTraceCompact READ hoverTraceCompact CONSTANT)
    Q_PROPERTY(bool launcherTimingEnabled READ launcherTimingEnabled CONSTANT)
    Q_PROPERTY(QString launcherDiagnosticPage READ launcherDiagnosticPage CONSTANT)

public:
    explicit DockView(std::unique_ptr<DockPlatform> platform,
                      KDockWSettings *settings,
                      QWindow *parent = nullptr,
                      PointerFocusTrackerFactory pointerTrackerFactory = {});
    ~DockView() override;

    /// Initialize the dock view. @p tasksModel is used for visibility control.
    void initialize(TaskManager::TasksModel *tasksModel,
                    TaskManager::VirtualDesktopInfo *virtualDesktopInfo,
                    TaskManager::ActivityInfo *activityInfo,
                    DockPlatform::Edge edge,
                    DockPlatform::VisibilityMode visibilityMode);

    // --- Properties ---
    [[nodiscard]] QColor backgroundColor() const;
    [[nodiscard]] QColor popupBackgroundColor() const;
    [[nodiscard]] bool popupBlurEnabled() const;
    [[nodiscard]] bool popupContrastEnabled() const;
    [[nodiscard]] int backgroundStyleType() const;
    [[nodiscard]] int floatingPadding() const;
    [[nodiscard]] int iconCacheVersion() const;
    [[nodiscard]] int edge() const;
    [[nodiscard]] bool isVertical() const;
    [[nodiscard]] int tooltipReserve() const;
    /// Logical geometry of the output hosting this dock surface.
    [[nodiscard]] QRect screenGeometry() const;
    [[nodiscard]] QRect availableGeometry() const;

    /// Cross-axis extent needed for the in-scene tooltip, including its gap,
    /// maximum zoom overflow and shadow. Published by QML from live geometry.
    void setTooltipReserve(int reserve);

    /// Update the dock edge and recalculate surface size.
    void setEdge(DockPlatform::Edge edge);

    /// Hold icon-source refreshes while the user reorders dock items. A queued
    /// iconReady otherwise changes every icon URL mid-drag and makes the row
    /// reload and repaint under the pointer.
    Q_INVOKABLE void setIconRefreshHold(bool hold);

    /// Height of the visible panel bar + floating padding (excludes zoom overflow).
    /// Used for preview surface margin to ensure seamless input region adjacency.
    [[nodiscard]] int panelBarHeight() const;

    /// Recalculate surface size (called when iconSize/maxZoomFactor/floating/floating margin change).
    void updateSize();

    /// Stable resting length along the dock edge, published by QML. It
    /// excludes zoom growth, tooltips and hover expansion.
    Q_INVOKABLE void setReservationRestSpan(int span);

    /// Effective reservation depth for preview geometry and diagnostics.
    [[nodiscard]] int effectiveReservationDepth() const;
    [[nodiscard]] int effectiveReservationMode() const;
    [[nodiscard]] QString reservationFallbackReason() const;

    /// Set per-screen settings overlay for size calculations.
    void setScreenSettings(ScreenSettings *screenSettings);

    /// Model used to measure all dock rows for adaptive sizing. Must be set
    /// before initialize() so the first surface size already contains the
    /// effective layout.
    void setPresentationModel(DockPresentationModel *model);

    [[nodiscard]] qreal effectiveIconSize() const;
    [[nodiscard]] qreal effectiveIconSpacing() const;
    [[nodiscard]] qreal adaptiveOverflowLength() const;
    [[nodiscard]] bool adaptiveSizingActive() const;
    [[nodiscard]] bool overflowActive() const;
    [[nodiscard]] int visibleDockRowCount() const;

    // --- Platform access ---
    [[nodiscard]] DockPlatform *platform() const;
    [[nodiscard]] DockVisibilityController *visibilityController() const;
    [[nodiscard]] TaskIconProvider *iconProvider() const;
    /// The output selected for this dock. On Wayland, QWindow::screen() may
    /// be recomputed from surface geometry even when LayerShell stays pinned.
    [[nodiscard]] QScreen *dockScreen() const;

    /// Dock zoom layout for QML (see kdockw::computeDockZoom).
    /// @p style is a kdockw::ZoomStyle int (0=Parabolic, 1=InPlace);
    /// unknown values fall back to Parabolic. @p boundary is the first item
    /// in the second zone, or -1 when no separator is present. @p boundaryGap
    /// is the fixed extra primary-axis gap inserted before it.
    /// minEdge/maxEdge bound the grown background (pass -Infinity/Infinity for
    /// no bound).
    /// Returns keys: scales, offsets (QVariantList of double), leadingGrowth
    /// and trailingGrowth (double).
    Q_INVOKABLE QVariantMap zoomLayout(int count,
                                       qreal restStart,
                                       qreal iconSize,
                                       qreal spacing,
                                       int boundary,
                                       qreal boundaryGap,
                                       qreal restBackgroundStart,
                                       qreal restBackgroundEnd,
                                       qreal maxZoomFactor,
                                       int style,
                                       bool active,
                                       qreal cursor,
                                       qreal minEdge,
                                       qreal maxEdge) const;
    Q_INVOKABLE QVariantMap zoomLayoutForItems(const QVariantList &specs,
                                               qreal restStart,
                                               qreal spacing,
                                               int boundary,
                                               qreal boundaryGap,
                                               qreal restBackgroundStart,
                                               qreal restBackgroundEnd,
                                               qreal maxZoomFactor,
                                               int style,
                                               bool active,
                                               qreal cursor,
                                               qreal minEdge,
                                               qreal maxEdge) const;

    /// See the pointerInside property.
    [[nodiscard]] bool isPointerInside() const;
    [[nodiscard]] bool pointerFocusKnown() const;
    [[nodiscard]] QWindow *pointerFocusWindow() const;
    [[nodiscard]] int pointerSourceMode() const;
    [[nodiscard]] bool pointerSampleValid() const;
    [[nodiscard]] QPointF pointerSamplePosition() const;
    [[nodiscard]] quint64 pointerSampleSequence() const;
    [[nodiscard]] quint64 pointerSampleSurfaceId() const;
    [[nodiscard]] quint64 pointerSampleSurfaceGeneration() const;
    [[nodiscard]] QWindow *pointerSampleFocusWindow() const;
    [[nodiscard]] bool performanceDiagnosticsEnabled() const;
    [[nodiscard]] bool mediaPopupTraceEnabled() const;
    [[nodiscard]] bool mediaHoverDebugEnabled() const;
    [[nodiscard]] bool hoverTraceCompact() const;
    [[nodiscard]] bool launcherTimingEnabled() const;
    /// Panel Inherit frame mask reported by QML, in panel-local coordinates.
    /// It replaces the plain rounded rectangle for compositor blur/contrast so
    /// the effect follows the Plasma theme's actual panel shape.
    Q_INVOKABLE void setPanelInheritMask(const QVariant &mask);
    Q_INVOKABLE qint64 monotonicNowMs() const;
    Q_INVOKABLE void traceMediaHover(const QString &event, const QVariantMap &details) const;
    Q_INVOKABLE void registerDiagnosticSurface(QObject *windowObject, const QString &role);
    Q_INVOKABLE void setDiagnosticInteractionContext(const QString &scenarioId,
                                                     const QString &interactionId,
                                                     const QString &interactionKind);
    /// Read the last observed hover/magnification state without polling or running hit testing.
    Q_INVOKABLE QVariantMap captureMediaHoverDiagnosticSnapshot() const;
    [[nodiscard]] QString launcherDiagnosticPage() const;
    Q_INVOKABLE void traceLauncherUi(const QString &label, const QVariantMap &state) const;

    /// Apply or clear compositor blur/contrast for a KDockW-owned popup window.
    /// The effect follows the shared popup appearance settings.
    Q_INVOKABLE void setPopupGlass(QWindow *window, bool blur, bool contrast);
    /// Re-resolve the Plasma theme color after a desktop theme change.
    Q_INVOKABLE void refreshPanelInheritColor();

public Q_SLOTS:
    void applyBackgroundStyle();
    void bumpIconCacheVersion();

Q_SIGNALS:
    void backgroundColorChanged();
    void popupAppearanceChanged();
    void backgroundStyleTypeChanged();
    void floatingPaddingChanged();
    void iconCacheVersionChanged();
    void edgeChanged();
    void tooltipReserveChanged();
    void pointerInsideChanged();
    void pointerFocusWindowChanged();
    void pointerSourceModeChanged();
    void pointerSampleChanged();
    void screenGeometryChanged();
    void availableGeometryChanged();
    void effectiveIconSizeChanged();
    void effectiveIconSpacingChanged();
    void adaptiveSizingChanged();
    void overflowChanged();
    void mediaHoverMarkerReceived(const QString &label);

protected:
    /// A drag over the dock surface, including the hidden dock's edge strip,
    /// counts as a hover so an auto-hidden dock comes up to take the drop.
    bool event(QEvent *event) override;
    /// The compositor may constrain the stretched layer-shell axis (for
    /// example below a top panel). Adaptive sizing must use that real surface
    /// length, not the full output geometry.
    void resizeEvent(QResizeEvent *event) override;

private:
    /// Extra height above the panel needed for zoomed icons.
    [[nodiscard]] int zoomOverflowHeight() const;
    [[nodiscard]] qreal configuredIconSize() const;
    [[nodiscard]] qreal configuredIconSpacing() const;
    void recomputeAdaptiveSizing();
    void scheduleAdaptiveSizingUpdate();
    void updateReservation();

    void handleScreenChanged(QScreen *newScreen);
    void handleScreenGeometryChanged();
    [[nodiscard]] UnlockRecoveryState unlockRecoveryState() const;
    void traceLayerGeometry(const QString &phase);
    void handleMediaHoverMarkerConnection();
    void handlePointerSample(const PointerSample &sample);

private Q_SLOTS:
    void handleScreenLockChanged(bool active);

private:
    std::unique_ptr<DockPlatform> m_platform;
    std::unique_ptr<DockReservationController> m_reservationController;
    int m_reservationRestSpan = 0;
    QPointer<QScreen> m_dockScreen;
    KDockWSettings *m_settings = nullptr;
    BackgroundEffectPlan m_backgroundEffectPlan;
    QRegion m_panelInheritMask;
    QColor m_panelInheritColor;
    QColor m_backgroundColor;
    QColor m_popupBackgroundColor;
    int m_lastBackgroundStyleType = -1;
    bool m_lastPopupBlurEnabled = false;
    bool m_lastPopupContrastEnabled = false;
    mutable quint64 m_backgroundColorReads = 0;
    mutable quint64 m_popupColorReads = 0;
    quint64 m_backgroundApplies = 0;
    quint64 m_backgroundEffectUpdates = 0;
    quint64 m_blurRegionUpdates = 0;
    quint64 m_contrastRegionUpdates = 0;
    ScreenSettings *m_screenSettings = nullptr;
    QPointer<DockPresentationModel> m_presentationModel;
    qreal m_effectiveIconSize = 0.0;
    qreal m_effectiveIconSpacing = -1.0;
    qreal m_adaptiveOverflowLength = 0.0;
    bool m_adaptiveSizingActive = false;
    bool m_overflowActive = false;
    int m_visibleDockRowCount = 0;
    bool m_adaptiveSizingUpdateScheduled = false;
    int m_lastAdaptiveSurfaceLength = -1;
    DockVisibilityController *m_visibilityController = nullptr;
    std::unique_ptr<PointerFocusTracker> m_pointerFocusTracker;
    PointerFocusTrackerFactory m_pointerTrackerFactory;
    PointerSample m_pointerSample;
    bool m_pointerSampleOnDock = false;
    QElapsedTimer m_monotonicClock;
    TaskIconProvider *m_iconProvider = nullptr;
    IconDiagnostics *m_iconDiagnostics = nullptr;
    int m_iconCacheVersion = 0;
    bool m_iconCacheRefreshScheduled = false;
    bool m_iconRefreshHold = false;
    bool m_iconRefreshPending = false;
    int m_tooltipReserve = 0;
    bool m_geometryTraceEnabled = false;
    QString m_geometryTraceAfterFrame;
    QString m_launcherDiagnosticPage;
    bool m_mediaPopupTraceEnabled = false;
    bool m_mediaHoverDebugEnabled = false;
    bool m_hoverTraceCompact = false;
    qsizetype m_hoverTraceMaxBytes = 0;
    QString m_mediaHoverBuildId;
    mutable QFile m_mediaHoverTraceFile;
    mutable quint64 m_mediaHoverTraceSequence = 0;
    quint64 m_lastWaylandPointerEventId = 0;
    QVariantMap m_lastWaylandEvent;
    QVariantMap m_lastWaylandPointerEvent;
    QRegion m_lastDockInputRegion;
    QVariantMap m_lastDockInputRegionState;
    QString m_lastDockInputRegionReason;
    bool m_hasLastDockInputRegion = false;
    QString m_diagnosticScenarioId = QStringLiteral("unmarked");
    QString m_diagnosticInteractionId = QStringLiteral("unmarked");
    QString m_diagnosticInteractionKind = QStringLiteral("none");
    std::unique_ptr<QLocalServer> m_mediaHoverMarkerServer;
    bool m_launcherTimingEnabled = false;
#ifdef KDOCKW_DIAGNOSTIC_BUILD
    bool m_performanceDiagnosticsEnabled = false;
    QTimer *m_performanceReportTimer = nullptr;
    QTimer *m_eventLoopProbeTimer = nullptr;
    QElapsedTimer m_performanceClock;
    QElapsedTimer m_eventLoopClock;
    QElapsedTimer m_frameClock;
    quint64 m_eventLoopSamples = 0;
    quint64 m_eventLoopOver66Ms = 0;
    quint64 m_eventLoopOver100Ms = 0;
    quint64 m_eventLoopOver150Ms = 0;
    qint64 m_eventLoopMaxLatenessMs = 0;
    quint64 m_frameSamples = 0;
    quint64 m_frameOver25Ms = 0;
    qint64 m_frameMaxIntervalMs = 0;
#endif
    DockPlatform::Edge m_edge = DockPlatform::Edge::Bottom;
    QMetaObject::Connection m_screenGeometryConnection;
    QMetaObject::Connection m_screenAvailableGeometryConnection;
    UnlockRecoveryPolicy m_unlockRecoveryPolicy;

    /// Minimum tooltip reserve before the font-, shadow- and zoom-derived value.
    static constexpr int s_tooltipReserve = 36;
};

} // namespace kdockw
