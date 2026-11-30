# Windows menu refresh regression

`menu-state-check.cpp` links the real Hiro Windows backend and invokes the
production `applyMenuState` function. It constructs a native menu and viewport
on a window that is never shown or activated. The model's visibility flag is
set directly so that Hiro creates menu entries while the native HWND remains
hidden. The test checks this native visibility before and during every case.
It never captures the screen, switches desktops, or sends input.

After building Hiro with `build-native.ps1`, compile from the source root:

```powershell
& C:\msys64\mingw64\bin\g++.exe -std=gnu++17 -O2 -DNDEBUG -DHIRO_WINDOWS -I. tests/menu-state-check.cpp bsnes/obj-native/hiro-windows.o -o menu-state-check.exe -static -static-libgcc -static-libstdc++ -lkernel32 -luser32 -lgdi32 -ladvapi32 -lole32 -lcomctl32 -lcomdlg32 -luxtheme -lmsimg32 -lshlwapi -ldwmapi -luuid -lwinmm -lws2_32 -lshell32 -lwinhttp -lpthread
```

Use the normal local executable scan before running the test. The compiler's
bin directory must be on PATH. The check is a separate console test and is not
part of the portable emulator package.

The cases cover idle without a game, a lobby without a game, a lobby with a
game, running netplay, leaving with a game loaded, and unloading, in both
windowed and fullscreen geometry. Each transition checks the real Win32 menu
permissions. It then performs 100 repeated refreshes while counting native
window and viewport geometry operations and checking the client bounds.

On November 21, 2026, the original unconditional setters produced 31,200 main
window layout operations and 15,600 viewport layout operations in total.
The guarded setters produced zero of either, stable native menu handles, and
correct menu permissions in all 12 cases. Exit code 0 indicates success;
2 indicates repeated geometry operations; 1 indicates another check failed.
No physical Ally display was used in this regression.
