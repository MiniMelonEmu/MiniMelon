x86_64-w64-mingw32-windres --include-dir minimelon minimelon/app.rc res.o
S=SDL2-2.30.10/x86_64-w64-mingw32; T=SDL2_ttf-2.22.0/x86_64-w64-mingw32
INC="-I$S/include/SDL2 -I$T/include/SDL2"
DEFS=$(grep C_DEFINES $(find bw -name flags.make | head -1) | cut -d= -f2-)
eval x86_64-w64-mingw32-gcc-posix -c -O2 $DEFS -Imgba-0.10.5/include -Ibw/include $INC minimelon/main.c -o main.o &&
eval x86_64-w64-mingw32-g++-posix -c -O2 -std=c++17 $(grep CXX_DEFINES bm/src/CMakeFiles/core.dir/flags.make | cut -d= -f2-) -Ibm/src -Imelonds-src -Imelonds-src/teakra/include $INC minimelon/nds.cpp -o nds.o &&
x86_64-w64-mingw32-g++-posix -s -static -mwindows main.o nds.o res.o bw/libmgba.a bm/src/libcore.a bm/src/teakra/src/libteakra.a -L$S/lib -L$T/lib -lmingw32 -lSDL2main -lSDL2_ttf -lSDL2 -lm -lsetupapi -limm32 -lversion -lwinmm -lole32 -loleaut32 -lgdi32 -luser32 -lshell32 -ladvapi32 -lrpcrt4 -lshlwapi -lws2_32 -luuid -lntdll -o MiniMelon.exe
