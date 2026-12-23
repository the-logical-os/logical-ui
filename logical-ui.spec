Name:           logical-ui
Version:        1.0.0
# ALWAYS change this index after rebuilding
Release:        1%{?dist}
Summary:        Pure C++20 Cairo/PangoCairo Material 3 Expressive UI library

License:        GPL-3.0-or-later

Source0:        %{name}-%{version}.tar.gz

BuildRequires:  cmake >= 3.20
BuildRequires:  gcc-c++
BuildRequires:  ninja-build
BuildRequires:  pkgconfig
BuildRequires:  pkgconfig(cairo)
BuildRequires:  pkgconfig(pangocairo)

%description
Reusable pure C++20 UI library built on Cairo and PangoCairo: Material 3
Expressive drawing primitives, widgets, text layout, Markdown and LaTeX math
rendering. Used by Logical OS components (logical-ai, ...).

%package        devel
Summary:        Development files for %{name}
Requires:       %{name}%{?_isa} = %{version}-%{release}
Requires:       pkgconfig(cairo)
Requires:       pkgconfig(pangocairo)

%description    devel
Headers, pkg-config file and CMake package for developing against %{name}.

%prep
%autosetup

%build
%cmake
%cmake_build

%install
%cmake_install

%files
%doc README.md
%{_libdir}/liblogical-ui.so.1*

%files devel
%{_libdir}/liblogical-ui.so
%{_includedir}/logical-ui/
%{_libdir}/pkgconfig/logical-ui.pc
%{_libdir}/cmake/logical-ui/

%changelog
* Sun Dec 13 2026 fb24m <hello@fb24m.ru> - 1.0.0-1
- Split out of logical-ai into a standalone project
