#!/bin/sh
# Run from a folder holding: mgba-0.10.5/, melonDS-master/, SDL2-2.30.10/, SDL2_ttf-2.22.0/ (mingw devel),
# and this source folder named minimelon/.
set -e
ln -sfn melonDS-master/src melonds-src
cmake -S mgba-0.10.5 -B bw -DCMAKE_TOOLCHAIN_FILE=$PWD/minimelon/win.cmake -DLIBMGBA_ONLY=ON -DCMAKE_BUILD_TYPE=Release
make -C bw -j8
cmake -S melonDS-master -B bm -DCMAKE_TOOLCHAIN_FILE=$PWD/minimelon/winp.cmake -DBUILD_QT_SDL=OFF -DENABLE_OGLRENDERER=OFF -DENABLE_GDBSTUB=OFF -DENABLE_LTO_RELEASE=OFF -DENABLE_LTO=OFF -DCMAKE_BUILD_TYPE=Release
make -C bm -j8 core
sh minimelon/make.sh
