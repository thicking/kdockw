// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Krema Contributors

import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Effects
import org.kde.kirigami as Kirigami
import com.thicking.kdockw 1.0
import "BadgeTextColor.js" as BadgeTextColor

/**
 * A single dock item (app icon + indicator).
 *
 * Handles parabolic zoom calculation and displays the application icon
 * with status indicators beneath.
 */
Item {
    id: dockItem

    Component.onDestruction: DockModel.noteDockDelegateDestroyed()

    // Properties set by the Repeater delegate
    required property int index
    required property var model
    // Bind the changing DisplayRole directly as a delegate role. Qt 6.11's
    // Repeater may keep a model-map snapshot across a launcher-to-window role
    // transition even when the source model emits dataChanged(display).
    required property string display

    // Display name for tooltip (readable by parent)
    readonly property string displayName: isOverflowStack ? i18n("More items")
        : isBuiltInWidget
        ? (model.widgetKind === "spacer" ? i18n("Dock spacer")
            : model.widgetKind === "applicationLauncher" ? i18n("Application Launcher")
            : model.widgetKind === "mediaPlayer" ? i18n("Media Player")
            : model.widgetKind === "downloadsStack" ? i18n("Downloads")
            : model.widgetKind === "trash" ? i18n("Trash")
            : i18n("Separator")) : display || ""
    readonly property bool isFolderStack: model.entryType === "folderStack"
    readonly property bool isOverflowStack: model.entryType === "overflowStack"
    readonly property bool isBuiltInWidget: model.entryType === "builtInWidget"
    readonly property bool isApplicationLauncher: isBuiltInWidget && model.widgetKind === "applicationLauncher"
    readonly property bool isMediaPlayer: isBuiltInWidget && model.widgetKind === "mediaPlayer"
    readonly property bool isDownloadsStack: isBuiltInWidget && model.widgetKind === "downloadsStack"
    readonly property bool isTrash: isBuiltInWidget && model.widgetKind === "trash"
    readonly property string trashIconName: DockModel.trashState.empty ? "user-trash" : "user-trash-full"
    readonly property bool usesDefaultLauncherIcon: isApplicationLauncher && !(model.iconIsCustom ?? false)
    readonly property string defaultLauncherIconName: {
        switch (DockModel.applicationLauncherState.style) {
        case "start": return "applications-all-symbolic"
        case "hierarchical": return "view-list-tree"
        default: return "view-grid"
        }
    }
    readonly property int taskIndex: model.taskIndex !== undefined ? model.taskIndex : index
    readonly property string dockEntryId: model.entryId || ""
    readonly property var mediaPlayerWidget: mediaPlayerWidgetLoader.item
    readonly property string iconName: isOverflowStack ? ""
        : isFolderStack ? (model.iconName || "folder")
        : isApplicationLauncher ? (usesDefaultLauncherIcon ? defaultLauncherIconName : (model.iconName || defaultLauncherIconName))
        : isTrash ? trashIconName
        : isBuiltInWidget ? "" : DockModel.iconName(taskIndex)
    readonly property color launcherIconSurface: DockView.backgroundColor.a > 0
        ? BadgeTextColor.composite(DockView.backgroundColor, Kirigami.Theme.backgroundColor)
        : BadgeTextColor.composite(Qt.alpha(Kirigami.Theme.backgroundColor, DockSettings.backgroundOpacity),
                                   Kirigami.Theme.backgroundColor)
    readonly property color launcherIconForeground: BadgeTextColor.choose(launcherIconSurface, Kirigami.Theme.textColor)
    property Item dockRoot: null

    function openFolderStack() {
        folderStackDelegate.openStack()
    }

    function openFolderContextMenu() {
        folderStackDelegate.openContextMenu()
    }

    function openDownloadsStack() {
        if (dockRoot && typeof dockRoot.openDownloadsStack === "function")
            dockRoot.openDownloadsStack(dockItem)
    }

    function openDownloadsContextMenu() {
        downloadsStackDelegate.openContextMenu()
    }

    // Matches the icon placement used by FolderStackItem and DownloadsStackItem.
    // The popup anchors to the icon, not to the full delegate slot that also
    // reserves the running-indicator band.
    readonly property rect dockIconRect: {
        const inset = Math.max(0, (width - iconSize) / 2)
        return Qt.rect(
            DockView.isVertical ? (_indicatorAfterIcon ? 0 : width - iconSize) : inset,
            DockView.isVertical ? inset : (_indicatorAfterIcon ? 0 : height - iconSize),
            iconSize, iconSize)
    }

    function openOverflowFolder(row) {
        if (!row || row.entryType !== "folderStack")
            return
        folderStackDelegate.model = row
        folderStackDelegate.iconName = row.iconName || "folder"
        folderStackDelegate.iconUrl = row.iconUrl || ""
        folderStackDelegate.openStack()
    }

    function openOverflowFolderContext(row) {
        if (!row || row.entryType !== "folderStack")
            return
        folderStackDelegate.model = row
        folderStackDelegate.iconName = row.iconName || "folder"
        folderStackDelegate.iconUrl = row.iconUrl || ""
        folderStackDelegate.openContextMenu()
    }

    function openMediaPlayerPopup() {
        if (DockModel.taskDiagnosticsEnabled) {
            console.info("[KDOCKW_MEDIA_POPUP] dock-click", JSON.stringify({
                dockIndex: index,
                loaderStatus: mediaPlayerWidgetLoader.status,
                mediaVisible: mediaPlayerWidgetLoader.item ? mediaPlayerWidgetLoader.item.visible : false,
                displayMode: DockSettings.mediaPlayerDisplayMode
            }))
        }
        if (mediaPlayerWidgetLoader.item)
            mediaPlayerWidgetLoader.item.openPinned()
    }

    // Accessible description for screen readers (state summary)
    readonly property string accessibleDescription: {
        let parts = []
        if (isOverflowStack) return i18n("Hidden dock items")
        if (isFolderStack) return i18n("Folder stack")
        if (isDownloadsStack) {
            let parts = [i18n("Downloads")]
            if (DownloadsStack.loading) parts.push(i18n("Loading"))
            else parts.push(i18np("1 item", "%1 items", DownloadsStack.count))
            if (DownloadsStack.activeDownload) {
                parts.push(DownloadsStack.progressKnown
                    ? i18n("Downloading %1%", Math.round(DownloadsStack.progress * 100))
                    : i18n("Download in progress"))
            }
            return parts.join(", ")
        }
        if (isApplicationLauncher) return i18n("Open application launcher")
        if (isTrash) return DockModel.trashState.empty ? i18n("Trash is empty") : i18n("Trash contains items")
        if (isBuiltInWidget) return model.widgetKind === "spacer" ? i18n("Dock spacer") : i18n("Dock separator")
        if (DockModel.isPinned(taskIndex)) parts.push(i18n("Pinned"))
        if (model.IsActive) parts.push(i18n("Active"))
        if (model.IsMinimized) parts.push(i18n("Minimized"))
        let count = model.ChildCount || 0
        if (count > 1) parts.push(i18np("1 window", "%1 windows", count))
        if (launching) parts.push(i18n("Starting"))
        if (_isDemandingAttention) parts.push(i18n("Attention requested"))
        if (_badgeCount > 0)
            parts.push(i18np("1 notification", "%1 notifications", _badgeCount))
        return parts.join(", ")
    }

    // Keyboard focus state (set by main.qml during keyboard navigation)
    property bool isKeyboardFocused: false

    Accessible.role: isBuiltInWidget && !isApplicationLauncher && !isDownloadsStack && !isTrash ? Accessible.Separator : Accessible.Button
    Accessible.name: displayName
    Accessible.description: accessibleDescription
    Accessible.focusable: !isBuiltInWidget || isApplicationLauncher || isDownloadsStack || isTrash
    Accessible.focused: isKeyboardFocused
    Accessible.onPressAction: {
        if (isOverflowStack) overflowStackRequested()
        else if (isFolderStack) openFolderStack()
        else if (isApplicationLauncher) applicationLauncherRequested()
        else if (isDownloadsStack) openDownloadsStack()
        else if (isTrash) DockModel.trashState.open()
        else if (!isBuiltInWidget) DockActions.activate(taskIndex)
    }
    signal applicationLauncherRequested()
    signal overflowStackRequested()

    // Launcher URL of this item's app, the key for LauncherEntryTracker (Unity API)
    readonly property url _launcherUrl: model.LauncherUrlWithoutIcon ?? ""

    // Unity LauncherEntry state (count, progress, urgent) sent by the app over D-Bus
    readonly property bool _launcherCountVisible: {
        let _rev = LauncherEntryTracker.revision  // reactive dependency
        return LauncherEntryTracker.countVisible(_launcherUrl)
    }
    readonly property int _launcherCount: {
        let _rev = LauncherEntryTracker.revision  // reactive dependency
        return LauncherEntryTracker.count(_launcherUrl)
    }
    readonly property bool _launcherUrgent: {
        let _rev = LauncherEntryTracker.revision  // reactive dependency
        return LauncherEntryTracker.urgent(_launcherUrl)
    }
    readonly property bool _progressVisible: {
        let _rev = LauncherEntryTracker.revision  // reactive dependency
        return LauncherEntryTracker.progressVisible(_launcherUrl)
    }
    readonly property int _progress: {
        let _rev = LauncherEntryTracker.revision  // reactive dependency
        return LauncherEntryTracker.progress(_launcherUrl)
    }

    // Desktop entry name for notification lookup (e.g. "org.kde.dolphin", "slack")
    readonly property string _appId: {
        let _dep = model.display  // reactive dependency on model data
        return isFolderStack || isBuiltInWidget || isOverflowStack ? "" : DockModel.appId(taskIndex)
    }

    // === New notifications requiring attention ===
    // Sources: app-reported absolute LauncherEntry count and locally tracked
    // notification IDs. Window activation alone does not prove that every
    // notification for the app has been read; badges follow source updates.
    // Unified badge count (priority: LauncherEntry > WatchedNotifications)
    readonly property int _badgeCount: {
        let _rev = NotificationTracker.revision  // reactive dependency
        if (isOverflowStack)
            return dockRoot ? dockRoot.overflowBadgeCount : 0
        // 1st: LauncherEntry (Unity API) — exact count from the app
        if (_launcherCountVisible)
            return _launcherCount
        // 2nd: WatchedNotifications — unread notification count
        if (_appId.length > 0) {
            let n = NotificationTracker.unreadCount(_appId)
            if (n > 0) return n
        }
        return 0
    }

    // === Window demands attention ===
    // Only explicit urgency signals animate: TaskManager demandsAttention,
    // LauncherEntry urgent, and SNI NeedsAttention. Notification badges are
    // independent and never trigger this animation.
    //
    // API support matrix:
    //   fd.o RegisterWatcher: per-notification count + explicit local menu clear
    //   Portal: transparent (routed to fd.o)
    //   SNI: notification(NeedsAttention→animation only)
    //   LauncherEntry: app-reported absolute count + notification(urgent→animation) + progress bar
    //   Window: notification(IsDemandingAttention→animation)
    //   DND: suppresses notification animation (badge persists)
    // Attention condition (Plasma-compatible: IsDemandingAttention OR LauncherEntry urgent OR SNI NeedsAttention)
    readonly property bool _isDemandingAttention: {
        let _rev = NotificationTracker.revision  // reactive dependency
        return !isFolderStack && ((model.IsDemandingAttention ?? false)
            || _launcherUrgent
            || (_appId.length > 0 && NotificationTracker.sniNeedsAttention(_appId)))
    }

    // The motion is time-limited; the red running marker remains while the
    // underlying urgency request persists. Launch motion has priority and
    // pauses this timer, so urgency is still animated after launch feedback.
    property bool _animationActive: false
    readonly property bool _attentionPending: _isDemandingAttention && !_isActive
    readonly property real _attentionIntensityFactor:
        Math.max(0.5, Math.min(1.5, DockSettings.attentionAnimationIntensity / 100.0))
    readonly property real _launchIntensityFactor:
        Math.max(0.5, Math.min(2.0, DockSettings.launchBounceIntensity / 100.0))
    readonly property real _launchSpeedFactor:
        Math.max(0.5, Math.min(1.5, DockSettings.launchBounceSpeed / 100.0))
    // Click feedback is intentionally a single, shorter impulse. It shares the
    // icon-only transform with Launch Bounce, so input geometry is unchanged.
    readonly property real _clickBounceTarget: {
        const distance = iconSize * 0.12
        switch (DockView.edge) {
        case 0: return distance
        case 1: return -distance
        case 2: return distance
        case 3: return -distance
        }
        return -distance
    }
    readonly property bool clickBounceRunning: clickBounceAnim.running
    readonly property bool _attentionIndicatorActive:
        _attentionPending && (!_showAttentionAnim || _attentionType === 5)

    function _triggerAttention() {
        // Evaluate the source directly: this function is called from the
        // demands-attention change handler, before dependent QML readonly
        // bindings such as _attentionPending have necessarily reevaluated.
        if (!_isDemandingAttention || _isActive || !DockSettings.attentionAnimationEnabled
                || NotificationTracker.dndActive || launching || clickBounceAnim.running) {
            _attentionDiagLog("animation-gated")
            return
        }
        _animationActive = true
        _attentionDiagLog("animation-triggered")
        let dur = DockSettings.attentionAnimationDuration
        if (dur > 0) {
            attentionTimer.interval = dur * 1000
            attentionTimer.restart()
        } else {
            attentionTimer.stop()
        }
    }

    function _clearAttentionAnimation() {
        attentionTimer.stop()
        _animationActive = false
        _attentionDiagLog("animation-cleared")
    }

    function _attentionDiagLog(phase) {
        if (typeof IconDiagnostics === "undefined" || !IconDiagnostics.taskDiagnosticsEnabled)
            return
        console.info("[KDOCKW_ATTENTION_TRACE] phase=" + phase
            + " modelDemandingAttention=" + (model.IsDemandingAttention ?? false)
            + " active=" + _isActive
            + " pending=" + _attentionPending
            + " enabled=" + DockSettings.attentionAnimationEnabled
            + " type=" + DockSettings.attentionAnimation
            + " duration=" + DockSettings.attentionAnimationDuration
            + " dnd=" + NotificationTracker.dndActive
            + " launching=" + launching
            + " animationActive=" + _animationActive
            + " launchBounce=" + bounceAnim.running
            + " clickBounce=" + clickBounceAnim.running
            + " longDuration=" + Kirigami.Units.longDuration
            + " blockReason=" + _attentionBlockReason)
    }

    readonly property string _attentionBlockReason: {
        if (!_animationActive) return "duration-inactive"
        if (!_attentionPending) return "request-not-pending"
        if (!DockSettings.attentionAnimationEnabled) return "setting-disabled"
        if (NotificationTracker.dndActive) return "do-not-disturb"
        if (launching) return "launch-in-progress"
        if (bounceAnim.running) return "launch-bounce-running"
        if (clickBounceAnim.running) return "click-bounce-running"
        if (Kirigami.Units.longDuration <= 0) return "theme-duration-zero"
        if (DockSettings.attentionAnimation <= 0) return "animation-type-disabled"
        return "none"
    }

    readonly property real attentionRotationAngle: attentionRotateT.angle
    readonly property real attentionBounceX: attentionBounceT.x
    readonly property real attentionBounceY: attentionBounceT.y
    readonly property real attentionScale: attentionScaleT.xScale
    readonly property bool attentionAnimationRunning: _attentionType === 1 ? attentionBounceAnim.running
        : _attentionType === 2 ? attentionWiggleAnim.running
        : _attentionType === 3 ? attentionPulseAnim.running : false
    property var attentionBaselineCenter: null

    Timer {
        id: attentionMotionDiagnostics
        objectName: "attentionMotionDiagnostics"
        interval: 100
        repeat: true
        running: typeof IconDiagnostics !== "undefined"
            && !!IconDiagnostics.taskDiagnosticsEnabled && dockItem._showAttentionAnim
        onTriggered: {
            const center = iconImage.mapToItem(null, iconImage.width / 2, iconImage.height / 2)
            console.info("[KDOCKW_ATTENTION_MOTION] type=" + dockItem._attentionType
                + " running=" + dockItem.attentionAnimationRunning
                + " angle=" + dockItem.attentionRotationAngle.toFixed(3)
                + " offset=" + dockItem.attentionBounceX.toFixed(2) + "," + dockItem.attentionBounceY.toFixed(2)
                + " scale=" + dockItem.attentionScale.toFixed(4)
                + " center=" + center.x.toFixed(2) + "," + center.y.toFixed(2)
                + " delta=" + (dockItem.attentionBaselineCenter
                    ? (center.x - dockItem.attentionBaselineCenter.x).toFixed(2) + ","
                        + (center.y - dockItem.attentionBaselineCenter.y).toFixed(2)
                    : "unknown")
                + " itemVisible=" + iconImage.visible
                + " opacity=" + iconImage.opacity.toFixed(3))
        }
    }

    Timer {
        id: attentionTimer
        onTriggered: dockItem._animationActive = false
    }

    // Attention animation won't run during launch bounce or DND.
    readonly property bool _showAttentionAnim:
        _animationActive && _attentionPending && DockSettings.attentionAnimationEnabled
        && !launching && !bounceAnim.running && !clickBounceAnim.running
        && Kirigami.Units.longDuration > 0
        && DockSettings.attentionAnimation > 0
        && !NotificationTracker.dndActive

    readonly property int _attentionType: DockSettings.attentionAnimation

    // --- Demand-attention state logging ---
    on_BadgeCountChanged: {
        _iconDiagLogBadge("count-changed")
        console.log("[NOTIF-TRACE] '" + displayName + "' appId=" + _appId
                    + " badgeCount=" + _badgeCount)
    }
    on_IsDemandingAttentionChanged: {
        console.log("[NOTIF-TRACE] '" + displayName + "' appId=" + _appId
                    + " isDemandingAttention=" + _isDemandingAttention
                    + " | model.IsDemandingAttention=" + (model.IsDemandingAttention ?? false)
                    + " | launcherEntry.urgent=" + _launcherUrgent
                    + " | sniNeedsAttention=" + (_appId.length > 0 ? NotificationTracker.sniNeedsAttention(_appId) : false)
                    + " | badgeCount=" + _badgeCount)
        _attentionDiagLog("delegate-model-state-changed")
        if (_isDemandingAttention) {
            _triggerAttention()
        } else {
            _clearAttentionAnimation()
        }
    }

    // Blink opacity multiplier (animated by type 6)
    property real _blinkOpacity: 1.0
    on_BlinkOpacityChanged: {
        if (_blinkOpacity !== 1.0)
            console.log("[ANIM-TRACE] _blinkOpacity=" + _blinkOpacity.toFixed(3)
                + " → iconOpacity=" + iconImage.opacity.toFixed(3)
                + " for '" + displayName + "'")
    }

    // Dot blink opacity (animated by type 5)
    property real _dotBlinkOpacity: 1.0

    // Launch animation state
    property bool manualLaunching: false
    readonly property bool launching:
        manualLaunching
        || (_isStartup && !_noOpOverride)
        || _waitingForWindow

    // Drag and drop visual feedback (driven from main.qml)
    property bool isDragSource: false
    property bool isExternalDropTarget: false

    // Configuration from DockView
    property real iconSize: 48
    property real maxZoomFactor: 1.6
    property real spacing: 4
    // Fixed separator-slot displacement for items in the second zone.
    property real restOffset: 0
    property bool restOffsetAnimationEnabled: false
    Behavior on restOffset {
        enabled: dockItem.restOffsetAnimationEnabled
        NumberAnimation {
            duration: Kirigami.Units.longDuration
            easing.type: Easing.InOutQuad
        }
    }
    // Rest centre on the primary axis in dockPanel coordinates (never moves with zoom)
    property real itemCenterX: 0
    // Hover-zoom inputs computed by DockView.zoomLayout() in main.qml:
    // zoomScale is this item's magnification, zoomOffset the primary-axis
    // shift of the icon centre from its rest centre (always 0 for InPlace).
    property real zoomScale: 1.0
    property real zoomOffset: 0.0

    // --- KDE state-driven launch tracking ---
    //
    // Launch state tracks KDE's startup notification and waits for a new
    // window when TasksModel doesn't expose a startup task. The visual bounce
    // has its own bounded lifecycle below, so delayed KDE completion cannot
    // keep replaying it.

    readonly property bool _isWindow: model.IsWindow ?? false
    readonly property bool _canPublishDelegateGeometry: !isFolderStack && !isOverflowStack
        && !isBuiltInWidget && (model.IsWindow || model.IsGroupParent || false)
    readonly property bool _isStartup: model.IsStartup ?? false
    readonly property bool _isActive: model.IsActive ?? false
    readonly property int _childCount: model.ChildCount || 0
    // Virtual desktop opacity: mode 1 (DimOtherDesktops) dims icons on other desktops
    // DockModel.currentDesktop is a reactive dependency — triggers re-evaluation on desktop switch
    readonly property bool _isOnCurrentDesktop: {
        let _dep = DockModel.currentDesktop
        return isFolderStack || isBuiltInWidget || isOverflowStack || DockModel.isOnCurrentDesktop(taskIndex)

    }
    opacity: (DockModel.virtualDesktopMode === 1 && !_isOnCurrentDesktop) ? DockSettings.otherDesktopOpacity : 1.0
    Behavior on opacity { NumberAnimation { duration: 150 } }
    property int _prevChildCount: 0

    property bool _delegateGeometryReady: false
    // The bridge reads this item for its stable layout slot. Production
    // delegates replace the default with a nonvisual rest-slot proxy; keeping
    // the self default makes isolated DockItem fixtures representative.
    property Item delegateGeometryTarget: dockItem
    // Publish only the stable layout slot, never the transient zoom transform.
    // Deferring lets the Flow finish placing this delegate before libtaskmanager
    // extracts its geometry from the QQuickItem.
    function publishDelegateGeometry() {
        if (!_delegateGeometryReady || !_canPublishDelegateGeometry || !delegateGeometryTarget
                || delegateGeometryTarget.width <= 0 || delegateGeometryTarget.height <= 0)
            return
        DockModel.publishDelegateGeometry(taskIndex, delegateGeometryTarget)
    }

    function scheduleDelegateGeometryPublication() {
        if (_delegateGeometryReady)
            delegateGeometryTimer.restart()
    }

    // An item-owned debounce is cancelled on teardown, unlike Qt.callLater
    // callbacks which can outlive the dock's QML context during a mode change.
    Timer {
        id: delegateGeometryTimer
        interval: 0
        onTriggered: {
            dockItem.publishDelegateGeometry()
            dockItem.previewAnchorGeometryChanged()
        }
    }
    signal delegateGeometryChanged()
    signal previewAnchorGeometryChanged()

    // Position changes may be animated by the Flow. Let the dock debounce
    // those changes before refreshing all settled delegate slots.
    onIndexChanged: scheduleDelegateGeometryPublication()
    onXChanged: delegateGeometryChanged()
    onYChanged: delegateGeometryChanged()
    onRestOffsetChanged: {
        delegateGeometryChanged()
        scheduleDelegateGeometryPublication()
    }
    onWidthChanged: scheduleDelegateGeometryPublication()
    onHeightChanged: scheduleDelegateGeometryPublication()
    onIconSizeChanged: scheduleDelegateGeometryPublication()
    onMaxZoomFactorChanged: scheduleDelegateGeometryPublication()

    property bool _noOpOverride: false
    property bool _waitingForWindow: false
    property int _childCountAtLaunch: 0

    // Launch state can outlive the visual feedback (KWin may keep IsStartup
    // set while waiting for startup notification / activation completion).
    // Keep the bounce bounded independently from that state.
    readonly property int _maxLaunchBounces: 5
    property int _launchBounceCount: 0
    property bool _launchBounceSession: false
    property bool _launchFeedbackHandled: false

    function startLaunchBounce() {
        _launchFeedbackHandled = true
        _launchBounceCount = 0
        _finishingBounce = false
        clickBounceAnim.stop()
        bounceAnim.stop()
        bounceTranslate.x = 0
        bounceTranslate.y = 0
        if (!DockSettings.launchBounceEnabled || Kirigami.Units.longDuration <= 0) {
            _launchBounceSession = false
            return
        }
        _launchBounceSession = true
        bounceAnim.start()
    }

    function startClickBounce() {
        if (!DockSettings.clickBounceEnabled || launching || bounceAnim.running
                || Kirigami.Units.longDuration <= 0) return
        clickBounceAnim.stop()
        bounceTranslate.x = 0
        bounceTranslate.y = 0
        _clearAttentionAnimation()
        clickBounceAnim.start()
    }

    function stopClickBounce() {
        if (clickBounceAnim.running) clickBounceAnim.stop()
        bounceTranslate.x = 0
        bounceTranslate.y = 0
        if (_attentionPending) _triggerAttention()
    }

    function finishLaunchBounce() {
        _launchFeedbackHandled = true
        _launchBounceSession = false
        if (bounceAnim.running) {
            _finishingBounce = true
        } else {
            bounceTranslate.x = 0
            bounceTranslate.y = 0
        }
    }

    // --- State change handlers ---

    on_IsWindowChanged: scheduleDelegateGeometryPublication()

    on_IsStartupChanged: {
        if (_isStartup) {
            // KDE acknowledged the launch → release manualLaunching bridge
            if (manualLaunching) manualLaunching = false
            if (!_launchFeedbackHandled) startLaunchBounce()
        } else {
            // IsStartup went false (window matched, cancelled, or KDE timeout).
            // If no new window appeared and not already active → slow app,
            // keep bouncing via _waitingForWindow.
            if (!_noOpOverride
                    && _childCount === _childCountAtLaunch
                    && !_isActive) {
                _waitingForWindow = true
                maxLaunchTimer.restart()
            }
        }
    }

    on_IsActiveChanged: {
        if (_isActive) {
            _clearAttentionAnimation()
            if (_launchBounceSession) finishLaunchBounce()
        }
        if (_isActive && manualLaunching) manualLaunching = false
        if (_isActive && _waitingForWindow) {
            _waitingForWindow = false
            maxLaunchTimer.stop()
        }
        if (!_isActive && _attentionPending) {
            _triggerAttention()
        }
    }

    on_ChildCountChanged: {
        if (_childCount > _prevChildCount) {
            if (_launchBounceSession) finishLaunchBounce()
            if (manualLaunching) manualLaunching = false
            _noOpOverride = false
            _waitingForWindow = false
            noOpDetectionTimer.stop()
            maxLaunchTimer.stop()
        }
        _prevChildCount = _childCount
        scheduleDelegateGeometryPublication()
    }

    // --- Timers ---

    // 500ms: no startup task took over the launch. Keep the launch state until
    // new window maps (_waitingForWindow, bounded by maxLaunchTimer). This is
    // the regular path for a new instance of a running app, which never gets
    // a startup task (see the lifecycle notes above). _waitingForWindow is set
    // before manualLaunching is cleared so `launching` never drops in between.
    Timer {
        id: launchSafetyTimer
        interval: 500
        onTriggered: {
            if (!dockItem.manualLaunching) return
            if (dockItem._childCount === dockItem._childCountAtLaunch && !dockItem._noOpOverride) {
                dockItem._waitingForWindow = true
                maxLaunchTimer.restart()
            }
            dockItem.manualLaunching = false
        }
    }

    // 5s: ends launch tracking for already-active apps (e.g. a single-instance app
    // that ignores the new-instance request). Neither a startup task nor an
    // activation change can signal the outcome, so stop waiting if no new
    // window appeared within KDE's default launch feedback timeout
    // (klaunchrc [TaskbarButtonSettings] Timeout=5). Shorter would cut the
    // state of a slow app that does open a new window. The visual bounce ends
    // independently after at most five cycles.
    Timer {
        id: noOpDetectionTimer
        interval: 5000
        onTriggered: {
            if (dockItem._childCount === dockItem._childCountAtLaunch) {
                dockItem._noOpOverride = true
                dockItem._waitingForWindow = false
                maxLaunchTimer.stop()
            }
        }
    }

    // 30s: absolute safety net for _waitingForWindow mode
    // (handles app crash/failure where window never appears)
    Timer {
        id: maxLaunchTimer
        interval: 30000
        onTriggered: {
            dockItem._waitingForWindow = false
        }
    }

    onManualLaunchingChanged: {
        if (manualLaunching) {
            _childCountAtLaunch = _childCount
            _noOpOverride = false
            _waitingForWindow = false
            launchSafetyTimer.restart()
            maxLaunchTimer.stop()

            // Start no-op detection only if app is already active
            if (_isActive) {
                noOpDetectionTimer.restart()
            }
        } else {
            launchSafetyTimer.stop()
        }
    }

    // Rendered zoom state: a direct function of the zoom layout. Both zoom
    // styles ease in/out through main.qml's global zoomAmount, so nothing here
    // animates or retargets per mouse move.
    readonly property real currentScale: zoomScale

    // Return the icon's cross-axis bounds in the dock QML scene (surface-local
    // logical pixels), plus its resting edge. Do not use mapToGlobal here:
    // Wayland does not provide reliable global positions for layer surfaces.
    function previewAnchorGeometry() {
        const localCorners = [
            iconImage.mapToItem(dockItem, 0, 0),
            iconImage.mapToItem(dockItem, iconImage.width, 0),
            iconImage.mapToItem(dockItem, 0, iconImage.height),
            iconImage.mapToItem(dockItem, iconImage.width, iconImage.height)
        ]
        const surfaceCorners = [
            iconImage.mapToItem(null, 0, 0),
            iconImage.mapToItem(null, iconImage.width, 0),
            iconImage.mapToItem(null, 0, iconImage.height),
            iconImage.mapToItem(null, iconImage.width, iconImage.height)
        ]
        let minX = Infinity, maxX = -Infinity, minY = Infinity, maxY = -Infinity
        let surfaceMinX = Infinity, surfaceMaxX = -Infinity
        let surfaceMinY = Infinity, surfaceMaxY = -Infinity
        let localMinX = Infinity, localMaxX = -Infinity
        let localMinY = Infinity, localMaxY = -Infinity
        for (let i = 0; i < 4; ++i) {
            minX = Math.min(minX, surfaceCorners[i].x)
            maxX = Math.max(maxX, surfaceCorners[i].x)
            minY = Math.min(minY, surfaceCorners[i].y)
            maxY = Math.max(maxY, surfaceCorners[i].y)
            surfaceMinX = Math.min(surfaceMinX, surfaceCorners[i].x)
            surfaceMaxX = Math.max(surfaceMaxX, surfaceCorners[i].x)
            surfaceMinY = Math.min(surfaceMinY, surfaceCorners[i].y)
            surfaceMaxY = Math.max(surfaceMaxY, surfaceCorners[i].y)
            localMinX = Math.min(localMinX, localCorners[i].x)
            localMaxX = Math.max(localMaxX, localCorners[i].x)
            localMinY = Math.min(localMinY, localCorners[i].y)
            localMaxY = Math.max(localMaxY, localCorners[i].y)
        }

        let restEdgeInSurface, currentEdgeInSurface, maxOverflow, fixedOriginInSurface
        switch (DockView.edge) {
        case 0: // Top: preview follows the icon's lower edge.
            fixedOriginInSurface = dockItem.mapToItem(null, 0, 0).y
            restEdgeInSurface = fixedOriginInSurface + localMaxY
            currentEdgeInSurface = maxY
            maxOverflow = localMaxY * Math.max(0, maxZoomFactor - 1)
            break
        case 1: // Bottom: preview follows the icon's upper edge.
            fixedOriginInSurface = dockItem.mapToItem(null, 0, height).y
            restEdgeInSurface = fixedOriginInSurface + localMinY - height
            currentEdgeInSurface = minY
            maxOverflow = (height - localMinY) * Math.max(0, maxZoomFactor - 1)
            break
        case 2: // Left: preview follows the icon's right edge.
            fixedOriginInSurface = dockItem.mapToItem(null, 0, 0).x
            restEdgeInSurface = fixedOriginInSurface + localMaxX
            currentEdgeInSurface = maxX
            maxOverflow = localMaxX * Math.max(0, maxZoomFactor - 1)
            break
        default: // Right: preview follows the icon's left edge.
            fixedOriginInSurface = dockItem.mapToItem(null, width, 0).x
            restEdgeInSurface = fixedOriginInSurface + localMinX - width
            currentEdgeInSurface = minX
            maxOverflow = (width - localMinX) * Math.max(0, maxZoomFactor - 1)
            break
        }

        const overflow = DockView.edge === 1 || DockView.edge === 3
            ? restEdgeInSurface - currentEdgeInSurface
            : currentEdgeInSurface - restEdgeInSurface
        return {
            coordinateSpace: "dock-surface-logical",
            iconBoundsInSurface: {
                x: surfaceMinX, y: surfaceMinY,
                width: surfaceMaxX - surfaceMinX,
                height: surfaceMaxY - surfaceMinY
            },
            restEdgeInSurface: restEdgeInSurface,
            currentEdgeInSurface: currentEdgeInSurface,
            zoomOverflow: Math.max(0, Math.min(maxOverflow, overflow)),
            maxZoomOverflow: Math.max(0, maxOverflow)
        }
    }

    readonly property bool _iconDiagEnabled: typeof IconDiagnostics !== "undefined" && IconDiagnostics.debugEnabled
    readonly property bool _iconDiagCrispBadge: _iconDiagEnabled && IconDiagnostics.testBadgeCrisp
    readonly property bool _iconDiagCrispBadgeStable: _iconDiagEnabled && IconDiagnostics.testBadgeCrispStable
    readonly property bool _iconDiagBadgeOverlay: _iconDiagEnabled && IconDiagnostics.testBadgeOverlay
    readonly property real _iconDiagBadgeLabelScale: _iconDiagCrispBadge
                                                     ? currentScale : 1
    readonly property real _iconDiagBadgeLabelCounterScale: _iconDiagCrispBadgeStable
                                                            ? 1
                                                            : _iconDiagCrispBadge
                                                              ? 1 / Math.max(0.001, currentScale) : 1
    property int _iconDiagZoomBucket: -1

    function _iconDiagBucket(value) {
        if (value >= maxZoomFactor - 0.025) return 4
        if (value >= 1.475) return 3
        if (value >= 1.225) return 2
        if (value >= 0.975) return 1
        return 0
    }

    function _iconDiagLogImage(reason) {
        if (!_iconDiagEnabled || isFolderStack) return
        IconDiagnostics.logQmlImage(reason, _appId, _launcherUrl.toString(),
                                    DockModel.iconName(taskIndex), Qt.size(iconImage.width, iconImage.height),
                                    iconImage.sourceSize, currentScale)
    }

    function _iconDiagLogBadge(reason) {
        if (!_iconDiagEnabled || !badge.visible) return
        let source = _launcherCountVisible ? "launcher-entry" : "notification-tracker"
        IconDiagnostics.logBadge(_appId, _badgeCount, source,
                                 Qt.rect(badge.x, badge.y, badge.width, badge.height),
                                 badgeLabel.font.pixelSize, currentScale,
                                 badge.layer.enabled, badge.layer.smooth,
                                 badgeShadowEnabled, _iconDiagCrispBadge,
                                 _iconDiagCrispBadgeStable,
                                 badge.layer.textureSize)
    }

    function _iconDiagLogBadgeMetrics(reason) {
        if (!_iconDiagEnabled || !IconDiagnostics.testBadgeMetrics || !badge.visible)
            return
        const badgeCenter = badge.mapToItem(dockItem, badge.width / 2, badge.height / 2)
        const labelCenter = badgeLabel.mapToItem(dockItem, badgeLabel.width / 2, badgeLabel.height / 2)
        IconDiagnostics.logBadgeMetrics(reason, _appId, _badgeCount, currentScale,
                                        badgeCenter, labelCenter,
                                        Qt.rect(badgeLabel.x, badgeLabel.y,
                                                badgeLabel.width, badgeLabel.height),
                                        badgeLabel.implicitWidth, badgeLabel.implicitHeight,
                                        badgeLabel.contentWidth, badgeLabel.contentHeight,
                                        badgeLabel.baselineOffset, badgeLabel.font.pixelSize,
                                        badgeLabel.minimumPixelSize,
                                        badgeLabelCounterScale.xScale)
    }

    // The experimental badge sibling lives in main.qml under the dock root,
    // outside this item's parabolic Scale. Map both corners so it follows the
    // actual visual position without changing the item or panel geometry.
    function badgeOverlayRectIn(targetItem) {
        const topLeft = badge.mapToItem(targetItem, 0, 0)
        const bottomRight = badge.mapToItem(targetItem, badge.width, badge.height)
        return Qt.rect(Math.min(topLeft.x, bottomRight.x),
                       Math.min(topLeft.y, bottomRight.y),
                       Math.abs(bottomRight.x - topLeft.x),
                       Math.abs(bottomRight.y - topLeft.y))
    }

    function logBadgeOverlayMetrics(reason, targetItem, labelItem) {
        if (!_iconDiagEnabled || !IconDiagnostics.testBadgeMetrics || !badge.visible)
            return
        const badgeCenter = badge.mapToItem(targetItem, badge.width / 2, badge.height / 2)
        const labelCenter = labelItem.mapToItem(targetItem, labelItem.width / 2, labelItem.height / 2)
        IconDiagnostics.logBadgeMetrics(reason, _appId, _badgeCount, currentScale,
                                        badgeCenter, labelCenter,
                                        Qt.rect(labelItem.x, labelItem.y,
                                                labelItem.width, labelItem.height),
                                        labelItem.implicitWidth, labelItem.implicitHeight,
                                        labelItem.contentWidth, labelItem.contentHeight,
                                        labelItem.baselineOffset, labelItem.font.pixelSize,
                                        labelItem.minimumPixelSize, 1)
    }

    readonly property int badgeOverlayCount: _badgeCount
    readonly property real badgeOverlayScale: currentScale
    readonly property bool badgeOverlayVisible: badge.visible && _iconDiagBadgeOverlay

    onCurrentScaleChanged: {
        let bucket = _iconDiagBucket(currentScale)
        if (bucket !== _iconDiagZoomBucket) {
            _iconDiagZoomBucket = bucket
            _iconDiagLogImage("zoom-bucket-" + bucket)
            _iconDiagLogBadge("zoom-bucket-" + bucket)
        }
        if (_iconDiagEnabled && IconDiagnostics.testBadgeMetrics)
            _iconDiagLogBadgeMetrics("zoom-frame")
    }
    readonly property real currentOffset: zoomOffset
    readonly property real primaryTranslate: currentOffset + restOffset

    Component.onCompleted: {
        DockModel.noteDockDelegateCreated()
        _prevChildCount = _childCount
        _delegateGeometryReady = true
        scheduleDelegateGeometryPublication()
        if (_attentionPending) _triggerAttention()

        // Debug: log appId for notification matching verification
        Qt.callLater(function() {
            if (dockItem._appId.length > 0)
                console.log("[NOTIF-TRACE] DockItem created: '" + dockItem.displayName + "' appId=" + dockItem._appId)
        })
    }

    // Reserve a stable band for running indicators. Keep the indicator away
    // from the hit region and the icon row's zoom geometry.
    readonly property int _indicatorSize: DockSettings.runningIndicatorSize
    readonly property int _indicatorSpace: _indicatorSize * 2
    readonly property int _visibleIndicatorCount: _isWindow ? Math.min(model.ChildCount || 1, 3) : 0
    readonly property bool _indicatorAfterIcon: {
        const screenSideAfter = DockView.edge === 1 || DockView.edge === 3
        return DockSettings.runningIndicatorPosition === 0 ? screenSideAfter : !screenSideAfter
    }

    // Size: base icon size + fixed indicator space (toward screen edge)
    readonly property int _primaryExtent: isBuiltInWidget && model.widgetSize > 0
        ? Math.max(4, model.widgetSize) : (isMediaPlayer
            ? Math.max(iconSize, DockSettings.mediaPlayerDisplayMode === 2 ? Math.max(200, Math.min(300, DockSettings.mediaPlayerExpandedWidth))
                : DockSettings.mediaPlayerDisplayMode === 1 ? 96 : iconSize) : iconSize)
    width: DockView.isVertical ? (iconSize + _indicatorSpace) : _primaryExtent
    height: DockView.isVertical ? _primaryExtent : (iconSize + _indicatorSpace)

    // Scaled transform: grow away from the dock edge, then shift along the
    // primary axis to the zoomed centre. Transforms apply in list order, so the
    // translation happens after scaling and is not itself scaled.
    transform: [
        Scale {
            origin.x: {
                switch (DockView.edge) {
                case 2: return 0           // Left: grow right
                case 3: return width       // Right: grow left
                default: return width / 2
                }
            }
            origin.y: {
                switch (DockView.edge) {
                case 0: return 0           // Top: grow down
                case 1: return height      // Bottom: grow up
                default: return height / 2
                }
            }
            xScale: currentScale
            yScale: currentScale
        },
        Translate {
            x: DockView.isVertical ? 0 : dockItem.primaryTranslate
            y: DockView.isVertical ? dockItem.primaryTranslate : 0
        }
    ]

    // Keyboard focus ring
    Rectangle {
        id: focusRing
        anchors.centerIn: iconImage
        width: iconImage.width + Kirigami.Units.smallSpacing * 2
        height: width
        radius: width / 2
        color: "transparent"
        border.color: Kirigami.Theme.focusColor
        border.width: 2
        visible: dockItem.isKeyboardFocused
        Accessible.ignored: true
    }

    // The drag ghost must request the exact raster the dock item already
    // loaded. A different sourceSize is a different provider cache entry and
    // would show the transparent placeholder while the icon renders.
    readonly property string resolvedIconSource: iconImage.source
    readonly property size resolvedIconSourceSize: iconImage.sourceSize

    // Last successfully resolved icon source for this stable entry. A
    // transiently empty DockModel::iconName() (decoration not yet re-resolved
    // after a TaskManager reorder) must not blank the icon and show the
    // letter placeholder; the real name re-arrives through the decoration
    // dependency below, and a theme change re-resolves a non-empty name.
    property string _lastGoodIconEntryId: ""
    property string _lastGoodIconSource: ""

    // Application icon
    Image {
        id: iconImage
        objectName: "dockItemIconImage"
        // Anchors set via states below (iconAnchorStates)
        width: iconSize
        height: iconSize
        visible: !dockItem.isFolderStack && !dockItem.isOverflowStack && !dockItem.isDownloadsStack
            && (!dockItem.isBuiltInWidget || dockItem.isApplicationLauncher || dockItem.isTrash)
            && !dockItem.usesDefaultLauncherIcon
        source: {
            if (dockItem.isFolderStack || dockItem.isOverflowStack) return ""
            if (dockItem.isApplicationLauncher)
                return "image://icon/" + encodeURIComponent(dockItem.iconName || dockItem.defaultLauncherIconName)
                    + "?v=" + DockView.iconCacheVersion
            if (dockItem.isTrash)
                return "image://icon/" + dockItem.trashIconName + "?v=" + DockView.iconCacheVersion
            if (dockItem.isBuiltInWidget) return ""
            // IMPORTANT: Read model.display to create a reactive dependency on
            // model data. After model reordering (move), the Repeater may update
            // delegate model data without changing index (position unchanged).
            // Without this, the binding only tracks dockItem.index and won't
            // re-evaluate when different data appears at the same position.
            let _dep = model.display
            // Also depend on model.decoration: LibTaskManager resolves a
            // window's icon asynchronously after the row is first inserted
            // (title/appId can already be known before the icon is). Without
            // this, a window opened while the dock is already running keeps
            // whatever (possibly empty) icon name was computed at creation,
            // even after the real icon becomes available moments later.
            let _dep2 = model.decoration
            let iconCacheVersion = DockView.iconCacheVersion
            let name = DockModel.iconName(dockItem.taskIndex)
            if (name && name.length > 0) {
                let source = "image://icon/" + name + "?v=" + iconCacheVersion
                // DecorationRole can replace pixels while retaining the same
                // theme name. Put its revision in this row's URL so only this
                // image is refreshed, not every icon in the dock.
                const iconRevision = DockModel.iconRevision(dockItem.taskIndex)
                if (iconRevision.length > 0)
                    source += "&decoration=" + encodeURIComponent(iconRevision)
                if (dockItem._iconDiagEnabled)
                    source += "&diag-app=" + encodeURIComponent(dockItem._appId)
                             + "&diag-launcher=" + encodeURIComponent(dockItem._launcherUrl.toString())
                return source
            }
            // Transient empty resolution for the same stable entry: keep the
            // last good source instead of clearing the image. Entries that
            // never resolved keep the letter placeholder as before.
            if (dockItem.dockEntryId.length > 0
                    && dockItem.dockEntryId === dockItem._lastGoodIconEntryId
                    && dockItem._lastGoodIconSource.length > 0)
                return dockItem._lastGoodIconSource
            return ""
        }
        sourceSize: Qt.size(Math.ceil(iconSize * maxZoomFactor * Screen.devicePixelRatio),
                             Math.ceil(iconSize * maxZoomFactor * Screen.devicePixelRatio))
        smooth: true

        onSourceChanged: {
            dockItem._iconDiagLogImage("source-changed")
            if (source.toString().indexOf("image://icon/") === 0) {
                dockItem._lastGoodIconEntryId = dockItem.dockEntryId
                dockItem._lastGoodIconSource = source.toString()
            }
        }
        onStatusChanged: {
            if (status === Image.Ready || status === Image.Error)
                dockItem._iconDiagLogImage(status === Image.Ready ? "image-ready" : "image-error")
        }

        // Transforms: launch bounce + attention animations
        transform: [
            Translate { id: bounceTranslate; objectName: "launchBounceTranslate"; x: 0; y: 0 },
            Translate { id: attentionBounceT; objectName: "attentionBounceTransform"; x: 0; y: 0 },
            Rotation {
                id: attentionRotateT
                objectName: "attentionRotationTransform"
                origin.x: iconSize / 2; origin.y: iconSize / 2
                angle: 0
            },
            Scale {
                id: attentionScaleT
                objectName: "attentionScaleTransform"
                origin.x: iconSize / 2; origin.y: iconSize / 2
                xScale: 1.0; yScale: xScale
            }
        ]

        // The single icon-opacity setting applies identically to every task.
        // Drag feedback and attention blinking remain transient visual effects.
        opacity: dockItem.isBuiltInWidget && dockItem.model.widgetKind === "separator"
            ? 1.0
            : (dockItem.isDragSource ? 0.3 : 1.0) * DockSettings.iconOpacity * dockItem._blinkOpacity

        Behavior on opacity {
            // Disable during blink animation — rapid _blinkOpacity changes cause
            // the Behavior to restart every frame, preventing opacity from changing.
            enabled: !blinkAnim.running
            NumberAnimation { duration: Kirigami.Units.shortDuration }
        }

        // Fallback placeholder when icon is not available
        Rectangle {
            id: iconPlaceholder
            objectName: "iconPlaceholder"
            anchors.fill: parent
            radius: Kirigami.Units.largeSpacing
            color: Kirigami.Theme.highlightColor
            // Only a missing or failed icon earns the letter. A Loading
            // image keeps its previous raster, so showing a letter while a
            // new decoration revision loads would flicker during reorders.
            visible: (iconImage.status === Image.Null || iconImage.status === Image.Error)
                     && !dockItem.isFolderStack
                     && !dockItem.isBuiltInWidget
            Accessible.ignored: true

            QQC2.Label {
                anchors.centerIn: parent
                text: {
                    let name = dockItem.model.display || ""
                    return name.length > 0 ? name[0].toUpperCase() : "?"
                }
                font.pixelSize: iconSize * 0.4
                font.bold: true
                color: Kirigami.Theme.highlightedTextColor
                Accessible.ignored: true
            }
        }

        states: [
            State {
                name: "horizontal-indicator-after"
                when: !DockView.isVertical && dockItem._indicatorAfterIcon
                AnchorChanges {
                    target: iconImage
                    anchors.top: parent.top
                    anchors.bottom: undefined
                    anchors.left: undefined
                    anchors.right: undefined
                    anchors.horizontalCenter: parent.horizontalCenter
                    anchors.verticalCenter: undefined
                }
            },
            State {
                name: "horizontal-indicator-before"
                when: !DockView.isVertical && !dockItem._indicatorAfterIcon
                AnchorChanges {
                    target: iconImage
                    anchors.top: undefined
                    anchors.bottom: parent.bottom
                    anchors.left: undefined
                    anchors.right: undefined
                    anchors.horizontalCenter: parent.horizontalCenter
                    anchors.verticalCenter: undefined
                }
            },
            State {
                name: "vertical-indicator-after"
                when: DockView.isVertical && dockItem._indicatorAfterIcon
                AnchorChanges {
                    target: iconImage
                    anchors.top: undefined
                    anchors.bottom: undefined
                    anchors.left: parent.left
                    anchors.right: undefined
                    anchors.horizontalCenter: undefined
                    anchors.verticalCenter: parent.verticalCenter
                }
            },
            State {
                name: "vertical-indicator-before"
                when: DockView.isVertical && !dockItem._indicatorAfterIcon
                AnchorChanges {
                    target: iconImage
                    anchors.top: undefined
                    anchors.bottom: undefined
                    anchors.left: undefined
                    anchors.right: parent.right
                    anchors.horizontalCenter: undefined
                    anchors.verticalCenter: parent.verticalCenter
                }
            }
        ]
    }

    Item {
        id: overflowEllipsis
        objectName: "overflowStackEllipsis"
        visible: dockItem.isOverflowStack
        x: DockView.isVertical
            ? (dockItem._indicatorAfterIcon ? 0 : parent.width - width)
            : (parent.width - width) / 2
        y: DockView.isVertical
            ? (parent.height - height) / 2
            : (dockItem._indicatorAfterIcon ? 0 : parent.height - height)
        width: dockItem.iconSize
        height: dockItem.iconSize
        opacity: DockSettings.iconOpacity
        Accessible.ignored: true

        Row {
            anchors.centerIn: parent
            spacing: Math.max(1, Math.round(dockItem.iconSize * 0.09))
            Repeater {
                model: 3
                Rectangle {
                    width: Math.max(2, Math.round(dockItem.iconSize * 0.13))
                    height: width
                    radius: width / 2
                    color: dockItem.launcherIconForeground
                }
            }
        }
    }

    Kirigami.Icon {
        id: styleLauncherIcon
        objectName: "applicationLauncherStyleIcon"
        visible: dockItem.usesDefaultLauncherIcon
        x: DockView.isVertical
            ? (dockItem._indicatorAfterIcon ? 0 : parent.width - width)
            : (parent.width - width) / 2
        y: DockView.isVertical
            ? (parent.height - height) / 2
            : (dockItem._indicatorAfterIcon ? 0 : parent.height - height)
        width: dockItem.iconSize
        height: dockItem.iconSize
        source: dockItem.defaultLauncherIconName
        fallback: "applications-all-symbolic"
        isMask: true
        color: dockItem.launcherIconForeground
        opacity: DockSettings.iconOpacity
        Accessible.ignored: true
    }

    DownloadsStackItem {
        id: downloadsStackDelegate
        anchors.fill: parent
        visible: dockItem.isDownloadsStack
        iconSize: dockItem.iconSize
        maxZoomFactor: dockItem.maxZoomFactor
        verticalDock: DockView.isVertical
        dockEdge: DockView.edge
        indicatorAfterIcon: dockItem._indicatorAfterIcon
        entryId: dockItem.model.entryId || ""
        Accessible.ignored: true
    }

    FolderStackItem {
        id: folderStackDelegate
        anchors.fill: parent
        visible: dockItem.isFolderStack || dockItem.isOverflowStack
        suppressIcon: dockItem.isOverflowStack
        index: dockItem.index
        model: dockItem.model
        iconName: dockItem.isOverflowStack ? "" : dockItem.iconName
        iconUrl: dockItem.isOverflowStack ? "" : (model.iconUrl || "")
        rootItem: dockItem.dockRoot
        verticalDock: DockView.isVertical
        dockEdge: DockView.edge
        indicatorAfterIcon: dockItem._indicatorAfterIcon
        maxZoomFactor: dockItem.maxZoomFactor
        Accessible.ignored: true
    }

    DockSeparator {
        objectName: "builtInSeparator"
        visible: dockItem.isBuiltInWidget && dockItem.model.widgetKind === "separator"
        verticalDock: DockView.isVertical
        lineLength: dockItem.dockRoot
            ? dockItem.dockRoot.taskZoneSeparatorLength
            : Math.min(dockItem.iconSize, Kirigami.Units.gridUnit * 2)
        lineThickness: dockItem.dockRoot ? dockItem.dockRoot.taskZoneSeparatorThickness : 1
        primaryPosition: DockView.isVertical ? dockItem.height / 2 : dockItem.width / 2
        crossAxisPosition: dockItem.dockRoot
            ? dockItem.dockRoot.taskZoneSeparatorSecondaryCenterIn(dockItem)
            : (DockView.isVertical ? dockItem.width / 2 : dockItem.height / 2)
    }

    Item {
        objectName: "builtInSpacer"
        visible: dockItem.isBuiltInWidget && model.widgetKind === "spacer"
        Accessible.ignored: true
    }

    Loader {
        id: mediaPlayerWidgetLoader
        objectName: "mediaPlayerWidgetLoader"
        active: dockItem.isMediaPlayer
        anchors.fill: parent
        sourceComponent: Component {
            MediaPlayerWidget {
                anchors.fill: parent
                dockDelegate: dockItem
                dockHovered: dockItem.dockRoot && dockItem.dockRoot._pointerOnDock
                    && dockItem.dockRoot.hoveredIndex === dockItem.index
            }
        }
        onStatusChanged: {
            if (DockView.mediaHoverDebugEnabled && dockItem.isMediaPlayer) {
                DockView.traceMediaHover("media-widget-loader-status", {
                    status: status,
                    dockIndex: dockItem.index,
                    enabled: active,
                    itemCreated: item !== null,
                    itemVisible: item ? item.visible : false,
                    displayMode: item && item.displayMode !== undefined ? item.displayMode : -1,
                    geometry: item ? { x: item.x, y: item.y, width: item.width, height: item.height } : null
                })
            }
        }
    }

    // Attention glow effect (type 4) — MultiEffect shadow pulse on iconImage
    MultiEffect {
        id: attentionGlow
        source: iconImage
        anchors.fill: iconImage
        paddingRect: Qt.rect(16, 16, 16, 16)
        visible: dockItem._showAttentionAnim && dockItem._attentionType === 4
        shadowEnabled: true
        shadowColor: Kirigami.Theme.highlightColor
        shadowBlur: 0.7
        shadowScale: 1.12
        shadowHorizontalOffset: 0
        shadowVerticalOffset: 0
        shadowOpacity: 0
        Accessible.ignored: true

        SequentialAnimation on shadowOpacity {
            running: attentionGlow.visible
            loops: Animation.Infinite
            NumberAnimation { to: Math.min(1.0, 0.85 * dockItem._attentionIntensityFactor); duration: 800 * dockItem._attentionDurationScale; easing.type: Easing.InOutSine }
            NumberAnimation { to: Math.max(0.05, 0.85 - 0.7 * dockItem._attentionIntensityFactor); duration: 800 * dockItem._attentionDurationScale; easing.type: Easing.InOutSine }
        }
    }

    // When the badge layer is disabled, retain its circular shadow in an
    // independent surface. The text stays outside this texture, so zoom does
    // not magnify a pre-rasterized glyph along with the background.
    Rectangle {
        id: badgeShadowSource
        objectName: "badgeShadowSource"
        x: badge.x
        y: badge.y
        width: badge.width
        height: badge.height
        radius: badge.radius
        color: badge.color
        visible: DockSettings.badgeDisplayMode === 0
                 && badge.visible
                 && !badge.layer.enabled && badgeShadowEnabled
        layer.enabled: visible
        layer.effect: MultiEffect {
            shadowEnabled: true
            shadowColor: Qt.alpha("black", 0.4)
            shadowBlur: 0.3
            shadowVerticalOffset: 1
        }
        Component {
            id: badgeShadowCounterScale
            Scale {
                origin.x: badgeShadowSource.width / 2
                origin.y: badgeShadowSource.height / 2
                xScale: 1 / Math.max(0.001, dockItem.currentScale)
                yScale: xScale
            }
        }
        Component.onCompleted: {
            if (dockItem._iconDiagEnabled && IconDiagnostics.testBadgeSeparate)
                badgeShadowSource.transform = [badgeShadowCounterScale.createObject(badgeShadowSource)]
        }
    }

    readonly property bool badgeShadowEnabled:
        !(dockItem._iconDiagEnabled && IconDiagnostics.testBadgeShadowOff)

    // Badge count overlay (unified: LauncherEntry + WatchedNotifications)
    Rectangle {
        id: badge
        objectName: "badge"
        visible: dockItem._badgeCount > 0 && DockSettings.badgeDisplayMode !== 2
        opacity: dockItem._iconDiagBadgeOverlay ? 0 : 1
        anchors.right: iconImage.right
        anchors.top: iconImage.top
        anchors.rightMargin: -width * 0.2
        anchors.topMargin: -height * 0.2
        width: DockSettings.badgeDisplayMode === 1
               ? Math.round(iconSize * 0.18)
               : Math.round(iconSize * 0.38)
        height: width
        radius: width / 2
        color: DockSettings.badgeBackgroundColor
        Accessible.ignored: true

        // Keep the glyph out of a badge texture. QtRendering rasterizes the
        // text at its own size while the circle follows parabolic zoom.
        layer.enabled: false
        layer.effect: MultiEffect {
            shadowEnabled: dockItem.badgeShadowEnabled
            shadowColor: Qt.alpha("black", 0.4)
            shadowBlur: 0.3
            shadowVerticalOffset: 1
        }
        Component {
            id: badgeCounterScale
            Scale {
                origin.x: badge.width / 2
                origin.y: badge.height / 2
                xScale: 1 / Math.max(0.001, dockItem.currentScale)
                yScale: xScale
            }
        }
        Component.onCompleted: {
            if (dockItem._iconDiagEnabled && IconDiagnostics.testBadgeSeparate)
                badge.transform = [badgeCounterScale.createObject(badge)]
            dockItem._iconDiagLogBadge("component-created")
        }
        onVisibleChanged: dockItem._iconDiagLogBadge("visibility-changed")
        onWidthChanged: dockItem._iconDiagLogBadge("geometry-changed")
        onHeightChanged: dockItem._iconDiagLogBadge("geometry-changed")
        QQC2.Label {
            id: badgeLabel
            objectName: "badgeLabel"
            visible: DockSettings.badgeDisplayMode === 0
            // Keep fractional positioning explicit for resized diagnostic
            // labels; QQuick anchors can snap their top-left to an integer.
            x: (parent.width - width) / 2
            y: (parent.height - height) / 2
            text: dockItem._badgeCount > 99 ? "99+" : dockItem._badgeCount.toString()
            color: DockSettings.badgeTextColor
            renderType: Text.QtRendering
            font.pixelSize: parent.height * 0.55 * (DockSettings.badgeTextSizePercent / 100)
                             * dockItem._iconDiagBadgeLabelScale
            font.weight: DockSettings.badgeFontWeight
            fontSizeMode: Text.Fit
            minimumPixelSize: 3 * (DockSettings.badgeTextSizePercent / 100)
                              * dockItem._iconDiagBadgeLabelScale
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            // Preserve one logical pixel of clearance around the glyph. The
            // previous two-pixel inset clipped "999+" at the smallest badge
            // size with a large font weight even though Text.Fit was enabled.
            width: (parent.width - 1) * dockItem._iconDiagBadgeLabelScale
            height: (parent.height - 2) * dockItem._iconDiagBadgeLabelScale
            transform: Scale {
                id: badgeLabelCounterScale
                origin.x: badgeLabel.width / 2
                origin.y: badgeLabel.height / 2
                xScale: dockItem._iconDiagBadgeLabelCounterScale
                yScale: xScale
            }
            onImplicitWidthChanged: dockItem._iconDiagLogBadgeMetrics("implicit-width-changed")
            onImplicitHeightChanged: dockItem._iconDiagLogBadgeMetrics("implicit-height-changed")
            onContentWidthChanged: dockItem._iconDiagLogBadgeMetrics("content-width-changed")
            onContentHeightChanged: dockItem._iconDiagLogBadgeMetrics("content-height-changed")
        }
    }

    // Progress bar (LauncherEntry task progress)
    Rectangle {
        id: progressBar
        objectName: "progressBar"
        visible: dockItem._progressVisible
        anchors.bottom: iconImage.bottom
        anchors.horizontalCenter: iconImage.horizontalCenter
        anchors.bottomMargin: 2
        width: iconImage.width * 0.8
        height: 3
        radius: 1.5
        color: Qt.alpha(Kirigami.Theme.backgroundColor, 0.6)
        Accessible.ignored: true

        Rectangle {
            objectName: "progressFill"
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            width: parent.width * dockItem._progress / 100.0
            radius: parent.radius
            color: Kirigami.Theme.highlightColor

            Behavior on width {
                NumberAnimation { duration: Kirigami.Units.shortDuration }
            }
        }
    }

    // External drop target highlight (shown when dragging a file over this icon)
    Rectangle {
        anchors.fill: iconImage
        anchors.margins: -Kirigami.Units.smallSpacing
        radius: Kirigami.Units.largeSpacing + Kirigami.Units.smallSpacing / 2
        color: "transparent"
        border.color: Kirigami.Theme.highlightColor
        border.width: 2
        visible: dockItem.isExternalDropTarget
        opacity: 0.9
    }

    // Launch bounce animation — finishes current cycle gracefully when launching ends
    property bool _finishingBounce: false

    // Bounce property/value depends on edge direction
    readonly property string _bounceProp: DockView.isVertical ? "x" : "y"
    readonly property real _bounceTarget: {
        // Height is proportional to the unzoomed icon. The transform is on
        // iconImage, so magnification scales the visible impulse naturally.
        const distance = iconSize * 0.25 * _launchIntensityFactor
                       * Math.pow(0.72, _launchBounceCount)
        switch (DockView.edge) {
        case 0: return distance    // Top: bounce down
        case 1: return -distance   // Bottom: bounce up
        case 2: return distance   // Left: bounce right
        case 3: return -distance  // Right: bounce left
        }
        return -distance
    }

    SequentialAnimation {
        id: bounceAnim
        loops: 1

        NumberAnimation {
            target: bounceTranslate; property: dockItem._bounceProp
            to: dockItem._bounceTarget
            duration: dockItem._finishingBounce
                ? Kirigami.Units.longDuration * 0.85 / dockItem._launchSpeedFactor
                : Kirigami.Units.longDuration / dockItem._launchSpeedFactor
            easing.type: Easing.OutQuad
        }
        NumberAnimation {
            target: bounceTranslate; property: dockItem._bounceProp
            to: 0
            duration: dockItem._finishingBounce
                ? Kirigami.Units.longDuration * 0.85 / dockItem._launchSpeedFactor
                : Kirigami.Units.longDuration / dockItem._launchSpeedFactor
            easing.type: Easing.InQuad
        }

        onFinished: {
            if (dockItem._finishingBounce) {
                dockItem._finishingBounce = false
                dockItem._launchBounceCount += 1
                dockItem._launchBounceSession = false
                bounceTranslate.x = 0
                bounceTranslate.y = 0
                dockItem._triggerAttention()
            } else if (dockItem._launchBounceSession
                       && dockItem._launchBounceCount + 1 < dockItem._maxLaunchBounces) {
                dockItem._launchBounceCount += 1
                bounceAnim.start()
            } else {
                dockItem._launchBounceCount = dockItem._maxLaunchBounces
                dockItem._launchBounceSession = false
                bounceTranslate.x = 0
                bounceTranslate.y = 0
                if (!dockItem.launching) dockItem._triggerAttention()
            }
        }
    }

    SequentialAnimation {
        id: clickBounceAnim
        objectName: "clickBounceAnimation"
        loops: 1
        NumberAnimation {
            target: bounceTranslate
            property: dockItem._bounceProp
            to: dockItem._clickBounceTarget
            duration: Math.max(90, Kirigami.Units.shortDuration * 0.7)
            easing.type: Easing.OutQuad
        }
        NumberAnimation {
            target: bounceTranslate
            property: dockItem._bounceProp
            to: 0
            duration: Math.max(110, Kirigami.Units.shortDuration * 0.9)
            easing.type: Easing.OutCubic
        }
        onFinished: {
            bounceTranslate.x = 0
            bounceTranslate.y = 0
            if (dockItem._attentionPending) dockItem._triggerAttention()
        }
    }

    onLaunchingChanged: {
        if (launching) {
            attentionTimer.stop()
            if (!_launchFeedbackHandled) startLaunchBounce()
        } else {
            finishLaunchBounce()
            _launchFeedbackHandled = false
            if (!bounceAnim.running) _triggerAttention()
        }
    }

    Connections {
        target: DockSettings
        function onLaunchBounceEnabledChanged() {
            if (!DockSettings.launchBounceEnabled) {
                bounceAnim.stop()
                dockItem._launchBounceSession = false
                dockItem._finishingBounce = false
                bounceTranslate.x = 0
                bounceTranslate.y = 0
            } else if (dockItem.launching && !bounceAnim.running) {
                dockItem.startLaunchBounce()
            }
        }
        function onClickBounceEnabledChanged() {
            if (!DockSettings.clickBounceEnabled) dockItem.stopClickBounce()
        }
        function onAttentionAnimationEnabledChanged() {
            if (DockSettings.attentionAnimationEnabled) dockItem._triggerAttention()
            else dockItem._clearAttentionAnimation()
        }
    }

    Connections {
        target: NotificationTracker
        function onDndActiveChanged() {
            if (NotificationTracker.dndActive) dockItem._clearAttentionAnimation()
            else dockItem._triggerAttention()
        }
    }

    // --- Attention animations (6 types) ---

    // Attention bounce target (bigger than launch bounce)
    readonly property real _attentionBounceTarget: {
        const distance = 14 * _attentionIntensityFactor
        switch (DockView.edge) {
        case 0: return distance   // Top: down
        case 1: return -distance  // Bottom: up
        case 2: return distance   // Left: right
        case 3: return -distance // Right: left
        }
        return -distance
    }

    readonly property real _attentionDurationScale: Kirigami.Units.longDuration / 500.0

    // Type 1: Bounce
    SequentialAnimation {
        id: attentionBounceAnim
        objectName: "attentionBounceAnimation"
        running: dockItem._showAttentionAnim && dockItem._attentionType === 1
        onRunningChanged: dockItem._attentionDiagLog("bounce-driver-running-" + running)
        loops: Animation.Infinite
        NumberAnimation {
            target: attentionBounceT; property: dockItem._bounceProp
            to: dockItem._attentionBounceTarget; duration: 300 * dockItem._attentionDurationScale; easing.type: Easing.OutQuad
        }
        NumberAnimation {
            target: attentionBounceT; property: dockItem._bounceProp
            to: 0; duration: 300 * dockItem._attentionDurationScale; easing.type: Easing.InBounce
        }
        PauseAnimation { duration: 1000 * dockItem._attentionDurationScale }
    }

    // Type 2: Wiggle
    SequentialAnimation {
        id: attentionWiggleAnim
        objectName: "attentionWiggleAnimation"
        running: dockItem._showAttentionAnim && dockItem._attentionType === 2
        onRunningChanged: dockItem._attentionDiagLog("wiggle-driver-running-" + running)
        loops: Animation.Infinite
        NumberAnimation { target: attentionRotateT; property: "angle"; to: 5 * dockItem._attentionIntensityFactor; duration: 80 * dockItem._attentionDurationScale; easing.type: Easing.InOutSine }
        NumberAnimation { target: attentionRotateT; property: "angle"; to: -5 * dockItem._attentionIntensityFactor; duration: 160 * dockItem._attentionDurationScale; easing.type: Easing.InOutSine }
        NumberAnimation { target: attentionRotateT; property: "angle"; to: 3 * dockItem._attentionIntensityFactor; duration: 120 * dockItem._attentionDurationScale; easing.type: Easing.InOutSine }
        NumberAnimation { target: attentionRotateT; property: "angle"; to: -3 * dockItem._attentionIntensityFactor; duration: 120 * dockItem._attentionDurationScale; easing.type: Easing.InOutSine }
        NumberAnimation { target: attentionRotateT; property: "angle"; to: 1 * dockItem._attentionIntensityFactor; duration: 100 * dockItem._attentionDurationScale; easing.type: Easing.InOutSine }
        NumberAnimation { target: attentionRotateT; property: "angle"; to: -1 * dockItem._attentionIntensityFactor; duration: 100 * dockItem._attentionDurationScale; easing.type: Easing.InOutSine }
        NumberAnimation { target: attentionRotateT; property: "angle"; to: 0; duration: 80 * dockItem._attentionDurationScale; easing.type: Easing.InOutSine }
        PauseAnimation { duration: 2200 * dockItem._attentionDurationScale }
    }

    // Type 3: Pulse
    SequentialAnimation {
        id: attentionPulseAnim
        objectName: "attentionPulseAnimation"
        running: dockItem._showAttentionAnim && dockItem._attentionType === 3
        onRunningChanged: dockItem._attentionDiagLog("pulse-driver-running-" + running)
        loops: Animation.Infinite
        NumberAnimation {
            target: attentionScaleT; property: "xScale"
            to: 1 + 0.15 * dockItem._attentionIntensityFactor; duration: 600 * dockItem._attentionDurationScale; easing.type: Easing.InOutSine
        }
        NumberAnimation {
            target: attentionScaleT; property: "xScale"
            to: 1.0; duration: 600 * dockItem._attentionDurationScale; easing.type: Easing.InOutSine
        }
        PauseAnimation { duration: 800 * dockItem._attentionDurationScale }
    }

    // Type 4: Glow — animation is on MultiEffect (attentionGlow) above

    // Type 5: DotColor — animation on _dotBlinkOpacity
    SequentialAnimation {
        running: dockItem._showAttentionAnim && dockItem._attentionType === 5
        loops: Animation.Infinite
        NumberAnimation {
            target: dockItem; property: "_dotBlinkOpacity"
            to: Math.max(0.2, 1 - 0.7 * dockItem._attentionIntensityFactor); duration: 500 * dockItem._attentionDurationScale; easing.type: Easing.InOutSine
        }
        NumberAnimation {
            target: dockItem; property: "_dotBlinkOpacity"
            to: 1.0; duration: 500 * dockItem._attentionDurationScale; easing.type: Easing.InOutSine
        }
        PauseAnimation { duration: 1200 * dockItem._attentionDurationScale }
    }

    // Type 6: Blink — animation on _blinkOpacity
    SequentialAnimation {
        id: blinkAnim
        running: dockItem._showAttentionAnim && dockItem._attentionType === 6
        loops: Animation.Infinite
        onRunningChanged: console.log("[ANIM-TRACE] blinkAnim.running=" + running
            + " for '" + dockItem.displayName + "'"
            + " | _showAttentionAnim=" + dockItem._showAttentionAnim
            + " | _attentionType=" + dockItem._attentionType
            + " (type: " + typeof dockItem._attentionType + ")")
        NumberAnimation {
            target: dockItem; property: "_blinkOpacity"
            to: Math.max(0.35, 1 - 0.65 * dockItem._attentionIntensityFactor); duration: 400 * dockItem._attentionDurationScale; easing.type: Easing.InOutSine
        }
        NumberAnimation {
            target: dockItem; property: "_blinkOpacity"
            to: 1.0; duration: 400 * dockItem._attentionDurationScale; easing.type: Easing.InOutSine
        }
        PauseAnimation { duration: 1200 * dockItem._attentionDurationScale }
    }

    // Reset attention properties when animation stops
    on_ShowAttentionAnimChanged: {
        console.log("[NOTIF-TRACE] '" + displayName + "' appId=" + _appId
                    + " showAttentionAnim=" + _showAttentionAnim
                    + " | isDemandingAttention=" + _isDemandingAttention
                    + " | launching=" + launching
                    + " | attentionSetting=" + DockSettings.attentionAnimation
                    + " | animationActive=" + _animationActive
                    + " | clickBounce=" + clickBounceAnim.running
                    + " | launchBounce=" + bounceAnim.running
                    + " | blockReason=" + _attentionBlockReason)
        if (_showAttentionAnim) {
            attentionBaselineCenter = iconImage.mapToItem(null, iconImage.width / 2, iconImage.height / 2)
            _attentionDiagLog("visible-motion-start")
        }
        if (!_showAttentionAnim) {
            _attentionDiagLog("visible-motion-stop")
            attentionBounceT.x = 0
            attentionBounceT.y = 0
            attentionRotateT.angle = 0
            attentionScaleT.xScale = 1.0
            attentionGlow.shadowOpacity = 0
            _blinkOpacity = 1.0
            _dotBlinkOpacity = 1.0
        }
    }

    // Status indicator dots (toward screen edge)
    // Uses States + AnchorChanges for clean runtime edge switching.
    Flow {
        id: indicatorRow
        visible: !dockItem.isFolderStack && !dockItem.isDownloadsStack
        flow: DockView.isVertical ? Flow.TopToBottom : Flow.LeftToRight
        spacing: Kirigami.Units.smallSpacing
        Accessible.ignored: true

        // Margin compensation for icon padding from iconScale
        property real _iconPaddingCompensation: iconImage.height * (1.0 - DockSettings.iconScale) / 2.0

        states: [
            State {
                name: "horizontal-indicator-after"
                when: !DockView.isVertical && dockItem._indicatorAfterIcon
                AnchorChanges {
                    target: indicatorRow
                    anchors.top: iconImage.bottom
                    anchors.bottom: undefined
                    anchors.left: undefined
                    anchors.right: undefined
                    anchors.horizontalCenter: parent.horizontalCenter
                    anchors.verticalCenter: undefined
                }
                PropertyChanges {
                    target: indicatorRow
                    anchors.topMargin: (dockItem._indicatorSpace - indicatorRow.height) / 2 - indicatorRow._iconPaddingCompensation
                }
            },
            State {
                name: "horizontal-indicator-before"
                when: !DockView.isVertical && !dockItem._indicatorAfterIcon
                AnchorChanges {
                    target: indicatorRow
                    anchors.top: undefined
                    anchors.bottom: iconImage.top
                    anchors.left: undefined
                    anchors.right: undefined
                    anchors.horizontalCenter: parent.horizontalCenter
                    anchors.verticalCenter: undefined
                }
                PropertyChanges {
                    target: indicatorRow
                    anchors.bottomMargin: (dockItem._indicatorSpace - indicatorRow.height) / 2 - indicatorRow._iconPaddingCompensation
                }
            },
            State {
                name: "vertical-indicator-after"
                when: DockView.isVertical && dockItem._indicatorAfterIcon
                AnchorChanges {
                    target: indicatorRow
                    anchors.top: undefined
                    anchors.bottom: undefined
                    anchors.left: iconImage.right
                    anchors.right: undefined
                    anchors.horizontalCenter: undefined
                    anchors.verticalCenter: parent.verticalCenter
                }
                PropertyChanges {
                    target: indicatorRow
                    anchors.leftMargin: (dockItem._indicatorSpace - indicatorRow.width) / 2
                }
            },
            State {
                name: "vertical-indicator-before"
                when: DockView.isVertical && !dockItem._indicatorAfterIcon
                AnchorChanges {
                    target: indicatorRow
                    anchors.top: undefined
                    anchors.bottom: undefined
                    anchors.left: undefined
                    anchors.right: iconImage.left
                    anchors.horizontalCenter: undefined
                    anchors.verticalCenter: parent.verticalCenter
                }
                PropertyChanges {
                    target: indicatorRow
                    anchors.rightMargin: (dockItem._indicatorSpace - indicatorRow.width) / 2
                }
            }
        ]

        Repeater {
            // Show dots based on window count (max 3)
            model: {
                if (!dockItem.model.IsWindow) return 0
                let count = dockItem.model.ChildCount || 1
                return dockItem._visibleIndicatorCount
            }

            Rectangle {
                objectName: "runningIndicatorDot"
                readonly property int indicatorStyle: DockSettings.runningIndicatorStyle
                readonly property int markerSize: dockItem._indicatorSize
                readonly property int thickness: indicatorStyle === 0 ? (dockItem.model.IsActive ? markerSize : Math.max(2, markerSize - 1))
                    : indicatorStyle === 1 ? Math.max(2, Math.round(markerSize / 3))
                    : indicatorStyle === 2 ? markerSize
                    : indicatorStyle === 3 ? markerSize
                    : Math.max(2, Math.round(markerSize / 2))
                readonly property int length: indicatorStyle === 0 ? thickness
                    : Math.min(indicatorStyle === 4 ? markerSize * 3 : markerSize * 2,
                               Math.max(thickness, Math.floor((dockItem.iconSize - indicatorRow.spacing * (dockItem._visibleIndicatorCount - 1))
                                                              / Math.max(1, dockItem._visibleIndicatorCount))))
                width: DockView.isVertical ? thickness : length
                height: DockView.isVertical ? length : thickness
                radius: indicatorStyle === 0 || indicatorStyle === 3 ? Math.max(width, height) / 2
                    : indicatorStyle === 2 ? thickness / 2 : Math.min(width, height) / 3
                color: dockItem._attentionIndicatorActive
                       ? Kirigami.Theme.negativeTextColor
                       : (DockSettings.runningIndicatorColorMode === 1
                          ? DockSettings.runningIndicatorColor : Kirigami.Theme.textColor)
                opacity: (dockItem._showAttentionAnim && dockItem._attentionType === 5)
                         ? dockItem._dotBlinkOpacity
                         : (dockItem._attentionIndicatorActive ? 0.9
                            : (dockItem.model.IsMinimized ? 0.4 : 0.8))

                Rectangle {
                    anchors.fill: parent
                    radius: parent.radius
                    color: "transparent"
                    border.color: parent.color
                    border.width: Math.max(1, parent.markerSize / 5)
                    opacity: 0.8
                    visible: parent.indicatorStyle === 3
                    z: -1
                }

                Behavior on color {
                    ColorAnimation { duration: Kirigami.Units.longDuration }
                }
                Behavior on opacity {
                    enabled: !(dockItem._showAttentionAnim && dockItem._attentionType === 5)
                    NumberAnimation { duration: Kirigami.Units.shortDuration }
                }
            }
        }
    }

    // Click handling is done in main.qml's dockMouseArea using
    // hoveredIndex-based hit testing to match the zoomed icon geometry.
}
