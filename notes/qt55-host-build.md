# Qt 5.5.1 for the laptop (same Qt as the car)

The car runs Qt 5.5.0. Ubuntu's Qt is 5.15, which accepts QML the car rejects and renders some things
differently (QML Canvas, fonts). So the laptop build of our HMI (`newhmi/build-host.sh`, car emulator) uses a
Qt 5.5.1 built from source into `work/qt55-host/` — the closest public release to the car's 5.5.0, and the same
headers the car build already compiles against (`work/qt55-src`).

Built 2026-10-30 on Ubuntu 24.04, GCC 13.3, 32 cores (about 15 minutes in total).

## Sources

`work/qt55-src/dl/` (MD5s in `md5.txt`, checked against download.qt.io `submodules/md5sums.txt`):
qtbase, qtdeclarative, qtsvg, qtgraphicaleffects `-opensource-src-5.5.1.tar.xz`, extracted fresh to
`work/qt55-host/src/` (the cross-build headers in `work/qt55-src/x` stay untouched).

## Build

```bash
sudo apt-get install -y libgl1-mesa-dev libfontconfig1-dev libfreetype-dev libdbus-1-dev libx11-dev libx11-xcb-dev \
  libxext-dev libxrender-dev libxi-dev libxkbcommon-dev libxkbcommon-x11-dev libxcb1-dev libxcb-glx0-dev \
  libxcb-keysyms1-dev libxcb-image0-dev libxcb-shm0-dev libxcb-icccm4-dev libxcb-sync-dev libxcb-xfixes0-dev \
  libxcb-shape0-dev libxcb-randr0-dev libxcb-render-util0-dev libxcb-xinerama0-dev
cd work/qt55-host
# one patch: Qt 5.5's QML engine (V4) is miscompiled by GCC >= 6 without these flags (Qt 5.6 added them upstream)
echo 'QMAKE_CXXFLAGS += -fno-delete-null-pointer-checks -fno-lifetime-dse' >> src/qtbase-opensource-src-5.5.1/mkspecs/linux-g++/qmake.conf
mkdir build-qtbase && cd build-qtbase
../src/qtbase-opensource-src-5.5.1/configure -prefix $HOME/nachmi/work/qt55-host -opensource -confirm-license -release \
  -nomake examples -nomake tests -qt-xcb -qt-xkbcommon -opengl desktop -fontconfig -system-freetype -dbus-linked \
  -no-icu -qt-pcre -qt-zlib -qt-harfbuzz -qt-libpng -qt-libjpeg -no-gtkstyle -no-cups -no-openssl -no-glib -no-gif
make -j32 && make install
for m in qtdeclarative qtsvg qtgraphicaleffects; do   # each against the installed qmake
  mkdir ../build-$m && cd ../build-$m && ../../qt55-host/bin/qmake ../src/$m-opensource-src-5.5.1 && make -j32 && make install
done
```

QtDeclarative's regex-table generator (`masm/create_regex_tables`) runs fine under Python 3; the Python 2-only
udis86 generator is only used by a debug disassembler that is off by default.

## Use

`newhmi/build-host.sh` compiles against it (pkg-config from `work/qt55-host/lib/pkgconfig`, rpath to its `lib/`);
`QT=system sh newhmi/build-host.sh` falls back to Ubuntu's Qt 5.15. Display: X11 (`xcb`) through WSLg.
