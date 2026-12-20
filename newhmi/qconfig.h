/* Hand-written; scripts/fetch-open-sysroot.sh puts it over the Ubuntu one (include/QtCore). Qt 5.5 configure
   output is not shipped in the firmware. Matches the vendor build string:
   arm-little_endian-ilp32-eabi-hardfloat shared release, qreal=double, no namespace. */
#define QT_EDITION QT_EDITION_OPENSOURCE
#define QT_BUILD_KEY "arm linux g++-4 full-config"
#define QT_POINTER_SIZE 4
#define QT_NO_GLIB
