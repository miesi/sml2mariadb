# libsml for Enterprise Linux. Fedora and EPEL have no libsml package.
# Upstream has Debian packaging, but no RPM spec.
Name:           libsml
Version:        1.1.5
Release:        1%{?dist}
Summary:        Library for the Smart Message Language (SML)
License:        GPL-3.0-only
URL:            https://github.com/volkszaehler/libsml
Source0:        https://github.com/volkszaehler/libsml/archive/refs/tags/v%{version}/libsml-%{version}.tar.gz

BuildRequires:  gcc
BuildRequires:  make
BuildRequires:  libuuid-devel

%description
libSML implements the Smart Message Language (SML) protocol of the
VDE Forum Netztechnik/Netzbetrieb (FNN). Electricity meters in Germany
send SML telegrams on their optical (IR) interface.

%package        devel
Summary:        Header files for libsml
Requires:       %{name}%{?_isa} = %{version}-%{release}
Requires:       libuuid-devel

%description    devel
Header files and pkg-config file for libsml.

%package        utils
Summary:        sml_server: read SML from a serial device and show the OBIS values
Requires:       %{name}%{?_isa} = %{version}-%{release}

%description    utils
sml_server reads SML telegrams from a serial device or from stdin and
writes the OBIS values to stdout.

%prep
%autosetup -n libsml-%{version}

%build
# libsml adds its flags with "CFLAGS +=", thus give the flags in the environment.
export CFLAGS="%{optflags}" LDFLAGS="%{build_ldflags}"
%make_build -C sml
%make_build -C examples

%install
%make_install -C sml libdir=%{_libdir} includedir=%{_includedir}
rm -f %{buildroot}%{_libdir}/libsml.a
install -D -m 0755 examples/sml_server %{buildroot}%{_bindir}/sml_server
install -d %{buildroot}%{_libdir}/pkgconfig
sed -e 's|^libdir=.*|libdir=%{_libdir}|' -e 's|^Version:.*|Version: %{version}|' \
    sml.pc > %{buildroot}%{_libdir}/pkgconfig/sml.pc

%ldconfig_scriptlets

%files
%license LICENSE
%doc README.md
%{_libdir}/libsml.so.1

%files devel
%{_libdir}/libsml.so
%{_includedir}/sml/
%{_libdir}/pkgconfig/sml.pc

%files utils
%{_bindir}/sml_server

%changelog
* Thu Dec 24 2026 Thomas Mieslinger <thomas@mieslinger.de> - 1.1.5-1
- First package for Enterprise Linux
