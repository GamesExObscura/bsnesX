# bsnesX 1.2.0 private rooms (Windows)

Choose NetPlay > Host Private Room or Join Private Room before or after loading
a game. The guest enters the host's numeric IP address, TCP port (default
47216), and shared passphrase. The host dialog lists local IPv4 addresses.
Rooms have no public listing or account. Default nicknames are Player 1 and
Player 2; neither a computer name nor a Windows account name is used.

Both computers stay in the authenticated lobby while games are loaded locally.
Load matching SNES games, patches, firmware, cheats, and emulation settings on
both computers. The host selects Start Game once both games match. Until then,
no game frames run. Different games keep the lobby connected and disable Start
Game. ROM files are never transferred. The host's starting state is copied to
the guest so that both begin in the same state.

Use Close Room on the host or Leave Room on the guest to disconnect. Closing
the room window with its X also leaves the room. Hide only hides that window.
Closing the emulator closes its network session and listening port. The other
player receives a disconnect. Host or join again to start another session.

The host plays Player 1 and the guest plays Player 2, using their respective
local Player 1 controls. Two standard SNES gamepads and a single cartridge
without an RTC are supported. SGB, Satellaview, Sufami Turbo, multitaps, and
networked peripherals are outside this implementation. Offline peripherals
remain available. Original local controller devices are restored on leaving.

The transport adapted from GenX uses PBKDF2-SHA256 (100,000 iterations), fresh
random salts, and AES-256-GCM through Windows CNG. Monotonic message counters
reject replay and altered ciphertext. Passphrases are not saved. The host's
input delay is authoritative (1-20 frames, default 4); whole-state hashes are
compared every 300 frames. A mismatch pauses and stops the session. Reset,
state loading, rewind, fast-forward, and changes to core settings are disabled
during play. This protocol requires bsnesX 1.2.0 on both computers and cannot
connect to GenX, RetroArch, or the previous bsnesX private-room build.

Internet connections require a reachable host IP and TCP port forwarding, or
a private VPN connecting the computers. No router, firewall, or VPN settings
are changed automatically. Two physical computers over the internet have not
been tested; validation used two hidden local instances through the machine's
LAN IP, with additional simulated latency.

## Menu refresh update (November 21, 2026)

The 1.2.0 menu refresh update changes controls only when their state changes.
It fixes the repeated native menu rebuild and viewport layout triggered by
the periodic room-status refresh. Room features, protocol, and version remain
the same. Use the updated build on both computers.

The native Windows regression uses hidden windows and the production menu
state function. All 12 windowed/fullscreen state cases retain the correct menu
permissions with zero repeated window or viewport layout operations. See
tests/menu-state-check.md. The physical Ally display has not been retested.

## Build and background checks

Run python build-release.py for a full build with fresh objects and a build
receipt, using the existing MSYS2 MinGW toolchain. build-native.ps1 remains
available for the original build workflow. Windows bcrypt is linked.
tests/netplay-check.cpp exercises the production transport, exact
controller streams across buffer rollover, state transfer, authoritative
delay, simulated latency, rejection, reconnection, cancellation, and desync.

The November 23 production rebuild removes the environment-controlled test
automation from the emulator: automatic rooms, game loading, synthetic input,
file logging, and timed start/close actions. The environment-controlled latency
override is removed too. These removals do not change the private-room UI,
passphrase authentication, direct-IP connection, pre-game lobby, room cleanup,
or the November 21 menu refresh fix. Version remains 1.2.0.

Standalone console tests link the production transport and native Windows UI
backend. Their executables are kept outside the portable runtime. Production
release builds do not contain automated emulator test entry points.

This rebuild is release cleanup, not proof of the cause of the reported Ally
quarantine. A local clean scan cannot establish the verdict on another device.
No antivirus exclusions or quarantine restores are part of these instructions.
