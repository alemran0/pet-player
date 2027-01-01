Name:           pet-player
Version:        1.0.1
Release:        1%{?dist}
Summary:        Native Linux media player built with C++20, Qt 6, and libmpv

License:        GPL-3.0-or-later
URL:            https://github.com/alemran0/pet-player
Source0:        https://github.com/alemran0/pet-player/archive/v%{version}/%{name}-%{version}.tar.gz

BuildRequires:  cmake >= 3.20
BuildRequires:  gcc-c++
BuildRequires:  pkgconfig(mpv)
BuildRequires:  pkgconfig(x11)
BuildRequires:  pkgconfig(zlib)
BuildRequires:  desktop-file-utils
%if 0%{?suse_version}
BuildRequires:  ninja
BuildRequires:  qt6-base-devel
BuildRequires:  appstream-glib
%else
BuildRequires:  ninja-build
BuildRequires:  cmake(Qt6Core)
BuildRequires:  cmake(Qt6Gui)
BuildRequires:  cmake(Qt6Widgets)
BuildRequires:  cmake(Qt6Network)
BuildRequires:  libappstream-glib
%endif

Requires:       hicolor-icon-theme
Recommends:     ffmpeg
Recommends:     yt-dlp

%description
Pet Player is a fast, lightweight, custom-chromed Linux media player built
with C++20, Qt 6, and libmpv. Features natural-order folder auto-play,
dual-action Previous/Next controls, multi-album M3U/IPTV playlists, 10-band
equalizer, A-B repeat, frame stepping, 3D/VR modes, and subtitle tools.

%prep
%autosetup

%build
%cmake -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF
%cmake_build

%install
%cmake_install

%check
desktop-file-validate %{buildroot}%{_datadir}/applications/io.github.alemran0.PetPlayer.desktop

%files
%license LICENSE
%doc README.md CHANGELOG.md THIRD_PARTY_NOTICES.md
%{_bindir}/pet-player
%{_datadir}/applications/io.github.alemran0.PetPlayer.desktop
%{_datadir}/metainfo/io.github.alemran0.PetPlayer.metainfo.xml
%{_datadir}/icons/hicolor/scalable/apps/io.github.alemran0.PetPlayer.svg
%{_datadir}/icons/hicolor/*/apps/io.github.alemran0.PetPlayer.png

%changelog
* Fri Jan 01 2027 alemran0 <alemran0@users.noreply.github.com> - 1.0.1-1
- Fix SubDL, Wyzie, and YTS online subtitle search and surface provider errors.

* Fri Dec 25 2026 alemran0 <alemran0@users.noreply.github.com> - 1.0.0-1
- Initial public release of Pet Player.
