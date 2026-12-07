# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Krema Contributors

Name:           kdockw
Version:        0.8.0
Release:        0.1.beta.1%{?dist}
Summary:        A lightweight dock for KDE Plasma 6

License:        GPL-3.0-or-later AND MIT-CMU
URL:            https://github.com/thicking/kdockw/
%global upstream_version 0.8.0-beta.1
Source0:        https://github.com/thicking/%{name}/archive/refs/tags/kdockw-v%{upstream_version}.tar.gz

BuildRequires:  cmake >= 3.22
%if 0%{?suse_version}
BuildRequires:  ninja
%else
BuildRequires:  ninja-build
%endif
BuildRequires:  gcc-c++ >= 13
BuildRequires:  extra-cmake-modules >= 6.0.0

# Qt 6
BuildRequires:  cmake(Qt6Core) >= 6.8.0
BuildRequires:  cmake(Qt6Gui) >= 6.8.0
%if 0%{?suse_version}
BuildRequires:  qt6-gui-private-devel >= 6.8.0
%else
BuildRequires:  qt6-qtbase-private-devel >= 6.8.0
%endif
BuildRequires:  cmake(Qt6Widgets) >= 6.8.0
BuildRequires:  cmake(Qt6DBus) >= 6.8.0
BuildRequires:  cmake(Qt6Network) >= 6.8.0
BuildRequires:  cmake(Qt6Quick) >= 6.8.0
BuildRequires:  cmake(Qt6QuickControls2) >= 6.8.0
BuildRequires:  cmake(Qt6ShaderTools) >= 6.8.0
# Wayland client + protocol codegen (kde_output_order_v1): the Qt6 wayland
# devel package provides Qt6WaylandScannerTools/qtwaylandscanner, and
# wayland-devel provides wayland-scanner (find_package WaylandScanner).
BuildRequires:  cmake(Qt6WaylandClient) >= 6.8.0
BuildRequires:  pkgconfig(wayland-scanner)

# KDE Frameworks 6
BuildRequires:  cmake(KF6WindowSystem) >= 6.0.0
BuildRequires:  cmake(KF6Config) >= 6.0.0
BuildRequires:  cmake(KF6CoreAddons) >= 6.0.0
BuildRequires:  cmake(KF6DBusAddons) >= 6.0.0
BuildRequires:  cmake(KF6I18n) >= 6.0.0
BuildRequires:  cmake(KF6GlobalAccel) >= 6.0.0
BuildRequires:  cmake(KF6ColorScheme) >= 6.0.0
BuildRequires:  cmake(KF6IconThemes) >= 6.0.0
BuildRequires:  cmake(KF6Crash) >= 6.0.0
BuildRequires:  cmake(KF6XmlGui) >= 6.0.0
BuildRequires:  cmake(KF6Service) >= 6.0.0
# KF6KIO exports the KIOCore, KIOGui, and KIOWidgets CMake targets.
BuildRequires:  cmake(KF6KIO) >= 6.0.0
BuildRequires:  cmake(KF6JobWidgets) >= 6.0.0
BuildRequires:  cmake(KF6Notifications) >= 6.0.0
BuildRequires:  cmake(KF6Kirigami) >= 6.0.0
BuildRequires:  cmake(KF6KirigamiAddons)

# Transitive dependencies (required by LibTaskManager/LibNotificationManager)
BuildRequires:  cmake(KF6ItemModels) >= 6.0.0

# Plasma and system
BuildRequires:  cmake(LayerShellQt) >= 6.0.0
BuildRequires:  cmake(LibTaskManager)
BuildRequires:  cmake(LibNotificationManager)
BuildRequires:  cmake(KPipeWire)
BuildRequires:  pkgconfig(wayland-client) >= 1.22
# Owns the hicolor icon theme directories used by the installed app icons
BuildRequires:  hicolor-icon-theme
Requires:       hicolor-icon-theme

%if 0%{?suse_version}
Requires:       kf6-kirigami%{?_isa}
Requires:       kf6-knotifications%{?_isa}
Requires:       kirigami-addons6%{?_isa}
Requires:       kpipewire6-imports%{?_isa}
Requires:       ksvg-imports%{?_isa}
Requires:       qt6-quick3d-imports%{?_isa}
Requires:       plasma6-workspace%{?_isa}
Requires:       layer-shell-qt6%{?_isa}
%else
Requires:       kf6-kirigami%{?_isa}
Requires:       kf6-knotifications%{?_isa}
Requires:       kf6-kirigami-addons%{?_isa}
Requires:       kpipewire%{?_isa}
Requires:       kf6-ksvg%{?_isa}
Requires:       qt6-qtquick3d%{?_isa}
Requires:       plasma-workspace%{?_isa}
Requires:       layer-shell-qt%{?_isa}
# Optional Unity LauncherEntry bridge used by Yandex Browser for download
# progress. Weak dependency: KDockW never links against libunity.
Recommends:     libunity
%endif

%description
KDockW is a lightweight dock for KDE Plasma 6, designed as a spiritual
successor to Latte Dock. It features parabolic zoom animations, window
previews via PipeWire, and deep integration with KDE Plasma desktop.

%prep
%autosetup -n %{name}-%{upstream_version} -p1

%build
%if 0%{?suse_version}
%cmake -DBUILD_TESTING=OFF
%else
%cmake -G Ninja -DBUILD_TESTING=OFF
%endif
%cmake_build

%install
%cmake_install

%files
%license LICENSES/GPL-3.0-or-later.txt
%license LICENSES/MIT-CMU.txt
%{_bindir}/kdockw
%{_datadir}/applications/com.thicking.kdockw.desktop
%{_sysconfdir}/xdg/autostart/com.thicking.kdockw.autostart.desktop
%{_datadir}/metainfo/com.thicking.kdockw.metainfo.xml
%{_datadir}/knotifications6/kdockw.notifyrc
%{_datadir}/icons/hicolor/*/apps/com.thicking.kdockw.*
%{_datadir}/locale/*/LC_MESSAGES/kdockw.mo
