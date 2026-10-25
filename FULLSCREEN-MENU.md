# Fullscreen menus on Windows

Toggle Fullscreen now uses borderless fullscreen so native menu dropdowns remain
available. The menu starts hidden. Move the mouse into the top four pixels of
the emulator's monitor-sized window to reveal it. It remains visible while a
dropdown or submenu is active, and hides after 650 ms away from the menu.
Leaving fullscreen restores the menu and the previous window geometry.

Fullscreen no longer automatically captures the mouse. The existing Toggle
Mouse Capture hotkey is still available for games that need relative input;
release capture before using top-edge menu navigation.

The native window keeps the same outer bounds when the menu changes visibility;
only the client area and game viewport resize. The Miracle Piano implementation,
audio, settings and hotkey assignments are unchanged.

Built with build-native.ps1 using the existing local MinGW toolchain, with no
permanent PATH changes. Compilation/linking passed. No emulator was launched;
fullscreen dropdown placement and gamepad hot-swapping need an interactive check.
