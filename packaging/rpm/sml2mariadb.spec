# sml2mariadb for Enterprise Linux.
# Default: libsml is compiled in (static), because EL has no libsml package.
# With the libsml package of packaging/rpm/libsml.spec: rpmbuild --without bundled_libsml
%bcond_without bundled_libsml
%global libsml_version 1.1.5

Name:           sml2mariadb
Version:        %{?pkg_version}%{!?pkg_version:0.1.0}
Release:        1%{?dist}
Summary:        Read SML telegrams from an IR head and write the values into MariaDB
License:        GPL-3.0-only
URL:            https://github.com/miesi/sml2mariadb
Source0:        sml2mariadb-%{version}.tar.gz
%if %{with bundled_libsml}
Source1:        https://github.com/volkszaehler/libsml/archive/refs/tags/v%{libsml_version}/libsml-%{libsml_version}.tar.gz
Provides:       bundled(libsml) = %{libsml_version}
%else
BuildRequires:  pkgconfig(sml)
%endif

BuildRequires:  gcc
BuildRequires:  make
BuildRequires:  pkgconfig(libmariadb)
BuildRequires:  systemd
Requires(pre):  shadow-utils
%{?systemd_requires}

%description
sml2mariadb reads SML telegrams from an electricity meter with an optical
(IR) head on a serial device. It writes the values directly into a MariaDB
table with the volkszaehler schema. One systemd instance reads one meter.

%prep
%autosetup
%if %{with bundled_libsml}
mkdir -p build
cp -p %{SOURCE1} build/
%endif

%build
%make_build %{?with_bundled_libsml:LIBSML=bundled} \
    CFLAGS="%{optflags}" LDFLAGS="%{build_ldflags}"

%check
make %{?with_bundled_libsml:LIBSML=bundled} \
    CFLAGS="%{optflags}" LDFLAGS="%{build_ldflags}" check

%install
make install %{?with_bundled_libsml:LIBSML=bundled} \
    DESTDIR=%{buildroot} PREFIX=%{_prefix} SBINDIR=%{_sbindir} \
    UNITDIR=%{_unitdir} DOCDIR=%{_docdir}/%{name}

%pre
getent group sml2mariadb >/dev/null || groupadd -r sml2mariadb
getent passwd sml2mariadb >/dev/null || \
    useradd -r -g sml2mariadb -G dialout -d / -s /sbin/nologin \
    -c "sml2mariadb meter reader" sml2mariadb
exit 0

%post
%systemd_post sml2mariadb@.service

%preun
%systemd_preun 'sml2mariadb@*.service'

%postun
%systemd_postun_with_restart 'sml2mariadb@*.service'

%files
%license LICENSE
%{_docdir}/%{name}/
%{_sbindir}/sml2mariadb
%{_unitdir}/sml2mariadb@.service
%dir %attr(0750,root,sml2mariadb) %{_sysconfdir}/sml2mariadb

%changelog
* Thu Dec 24 2026 Thomas Mieslinger <thomas@mieslinger.de> - 0.1.0-1
- First package
