// Room UI and emulator adapter. The transport is adapted from GenX's netplay.
#include <cstring>
#include <mutex>
#include <vector>
#include "menu-state.hpp"

NetplayWindow netplayWindow;
namespace {
struct PrivateRoom {
  bsnesx::net::Session session;
  std::vector<uint8_t> initialState;
  uint16_t inputs[2] = {};
  uint savedDevices[2] = {};
  bool prepared = false;
  bool devicesChanged = false;
  string localIssue;
  bool terminalShown = false;
  uint64_t fingerprint = 0;
  uint32_t lastHash = ~0u;
} privateRoom;

auto roomHash(const uint8_t* data, size_t size, uint64_t value = 14695981039346656037ull) -> uint64_t {
  for(size_t i = 0; i < size; ++i) { value ^= data[i]; value *= 1099511628211ull; }
  return value;
}
auto roomMenus(bool busy) -> void {
  bsnesx::netplay_ui::applyMenuState(presentation, busy, program.netplayInLobby(), emulator->loaded());
}
}

auto NetplayWindow::create() -> void {
  setTitle("bsnesX - Private NetPlay").setSize({560, 380}).setDismissable();
  layout.setPadding(12).setSpacing(8);
  instructions.setText("Connect by IP before loading a game. Then load matching games and let the host select Start Game.\nBoth players use their local Player 1 controls. Rooms use an encrypted direct connection.");
  addressLabel.setText("Host IP address"); address.setText("");
  portLabel.setText("Port"); port.setText("47216");
  nameLabel.setText("Nickname"); nickname.setText("Player");
  passLabel.setText("Passphrase");
  delayLabel.setText("Input delay"); delay.setText("4");
  generate.setText("New Passphrase").onActivate([&] {
    auto secret = bsnesx::net::generate_passphrase();
    passphrase.setText(secret.c_str());
  });
  start.onActivate([&] {
    auto portText = port.text(); auto delayText = delay.text();
    char* end = nullptr;
    auto portValue = std::strtol(portText.data(), &end, 10);
    if(!*portText.data() || *end || portValue < 1 || portValue > 65535) { status.setText("Enter a port from 1 to 65535."); return; }
    auto delayValue = std::strtol(delayText.data(), &end, 10);
    if(!*delayText.data() || *end || delayValue < 1 || delayValue > 20) { status.setText("Enter an input delay from 1 to 20 frames."); return; }
    program.netplayStart(hosting, address.text(), (uint)portValue, nickname.text(), passphrase.text(), (uint)delayValue);
    update();
  });
  startGame.setText("Start Game").onActivate([&] { program.netplayBeginGame(); update(); });
  leave.setText("Close Room / Leave").onActivate([&] { program.netplayStop(); update(); });
  closeButton.setText("Hide").onActivate([&] { setVisible(false); });
  onClose([&] { program.netplayStop(); setVisible(false); });
  string text = "Host addresses: ";
  for(auto& ip : bsnesx::net::local_addresses()) text.append(ip.c_str(), "  ");
  text.append("\nInternet: forward the chosen TCP port, or use your private VPN address.");
  addresses.setText(text);
  status.setText("No room open.");
  update();
}

auto NetplayWindow::show(bool host) -> void {
  if(hosting != host && !program.netplayBusy()) passphrase.setText("");
  hosting = host;
  if(!program.netplayBusy()) nickname.setText(host ? "Player 1" : "Player 2");
  leave.setText(host ? "Close Room" : "Leave Room");
  setTitle(host ? "bsnesX - Host Private Room" : "bsnesX - Join Private Room");
  addressRow.setVisible(!host);
  delayRow.setVisible(host);
  generate.setVisible(host);
  start.setText(host ? "Host Room" : "Join Room");
  if(host && !passphrase.text()) passphrase.setText(bsnesx::net::generate_passphrase().c_str());
  update();
  setAlignment(presentation).setVisible().setFocused();
}

auto NetplayWindow::update() -> void {
  using bsnesx::netplay_ui::setEnabledIfChanged;
  bool busy = program.netplayBusy();
  setEnabledIfChanged(start, !busy);
  setEnabledIfChanged(generate, !busy);
  setEnabledIfChanged(address, !busy);
  setEnabledIfChanged(port, !busy);
  setEnabledIfChanged(nickname, !busy);
  setEnabledIfChanged(passphrase, !busy);
  setEnabledIfChanged(delay, !busy);
  setEnabledIfChanged(leave, busy);
  setEnabledIfChanged(startGame, privateRoom.session.can_start_game());
  roomMenus(busy);
  if(privateRoom.prepared || busy) {
    auto message = privateRoom.session.message();
    string text{message.c_str()};
    if(privateRoom.session.status() == bsnesx::net::Status::running) {
      text.append(" | Player ", privateRoom.session.local_port_index() + 1, " | Frame ", privateRoom.session.frame(), " | Delay ", privateRoom.session.delay());
    }
    if(privateRoom.localIssue) text = privateRoom.localIssue;
    if(status.text() != text) status.setText(text);
  }
}

auto Program::netplayBusy() const -> bool { return privateRoom.prepared; }

auto Program::netplayLocked() -> bool {
  if(!netplayBusy()) return false;
  showMessage("Leave the NetPlay room before changing the game or loading a state.");
  return true;
}

auto Program::netplayInLobby() const -> bool {
  if(!privateRoom.prepared) return false;
  auto state=privateRoom.session.status();return state==bsnesx::net::Status::listening || state==bsnesx::net::Status::connecting || state==bsnesx::net::Status::lobby;
}
auto Program::netplayPublishGame() -> void {
  if(!netplayInLobby()) return;
  privateRoom.localIssue="";
  privateRoom.session.publish_game(0,false);
  if(!emulator->loaded()) {privateRoom.initialState.clear();return;}
  auto problem=[&](const char* message){privateRoom.localIssue=message;return;};
  if(gameBoy || bsMemory || sufamiTurboA || sufamiTurboB || emulator->rtc()) return problem("Choose a single SNES cartridge without an RTC for netplay.");
  // Snapshot on the emulation thread; the network worker only reads this copy.
  // Connect identical controllers before serializing, and restore both local
  // and remote machines from the synchronized snapshot for identical phases.
  if(!privateRoom.devicesChanged) for(uint i = 0; i < 2; ++i) {
    privateRoom.savedDevices[i] = emulator->connected(i);
    emulator->connect(i, 1);
  }
  privateRoom.devicesChanged=true;
  movieStop(); rewindReset();
  fastForwarding = rewinding = false;
  emulator->setFrameSkip(0);
  auto state = emulator->serialize(true);
  if(!state.size()) {
    for(uint i = 0; i < 2; ++i) emulator->connect(i, privateRoom.savedDevices[i]);
    return problem("This game could not create a synchronized save state.");
  }
  privateRoom.initialState.assign(state.data(), state.data() + state.size());
  serializer normalized{privateRoom.initialState.data(), (uint)privateRoom.initialState.size()};
  if(privateRoom.session.role() == bsnesx::net::Role::host && !emulator->unserialize(normalized)) {
    for(uint i = 0; i < 2; ++i) emulator->connect(i, privateRoom.savedDevices[i]);
    return problem("The synchronized starting state could not be restored.");
  }
  uint64_t fingerprint = 14695981039346656037ull;
  for(auto& hash : emulator->hashes()) fingerprint = roomHash((const uint8_t*)hash.data(), hash.size(), fingerprint);
  // Exact compatibility data includes patches, firmware, core options and cheats.
  for(auto* bytes : {&superFamicom.program, &superFamicom.data, &superFamicom.expansion, &superFamicom.firmware})
    fingerprint = roomHash(bytes->data(), bytes->size(), fingerprint);
  auto config = emulator->configuration();
  fingerprint = roomHash((const uint8_t*)config.data(), config.size(), fingerprint);
  const char* protocolBuild = "bsnesX-private-room-v2/1.2.0";
  fingerprint = roomHash((const uint8_t*)protocolBuild, std::strlen(protocolBuild), fingerprint);
  if(cheatEditor.enableCheats.checked()) for(auto& cheat : cheatEditor.cheats) if(cheat.enable) {
    uint32_t bytes = cheat.code.size();
    fingerprint = roomHash((const uint8_t*)&bytes, sizeof(bytes), fingerprint);
    fingerprint = roomHash((const uint8_t*)cheat.code.data(), cheat.code.size(), fingerprint);
  }
  privateRoom.fingerprint = fingerprint;
  privateRoom.inputs[0] = privateRoom.inputs[1] = 0;
  privateRoom.lastHash = ~0u;
  privateRoom.terminalShown = false;

  privateRoom.session.publish_game(privateRoom.fingerprint,true);
}
auto Program::netplayStart(bool host, string address, uint port, string nickname, string passphrase, uint delay) -> bool {
  if(netplayBusy()) return false;
  if(!passphrase || !port || port>65535 || (!host && !address)) {netplayWindow.status.setText("Enter the host IP, port and shared passphrase.");return false;}
  if(!nickname) nickname=host ? "Player 1" : "Player 2";
  privateRoom.localIssue="";privateRoom.devicesChanged=false;privateRoom.fingerprint=0;
  bsnesx::net::Hooks hooks;
  hooks.rom_fingerprint = [] { return uint64_t(0); };
  hooks.capture_state = [] { return privateRoom.initialState; };
  hooks.restore_state = [](const std::vector<uint8_t>& blob, std::string& error) {
    if(blob.size() != privateRoom.initialState.size() || blob.size() < 540 ||
       std::memcmp(blob.data(), privateRoom.initialState.data(), 24) != 0 ||
       blob[536] != 1 || blob[537] != privateRoom.initialState[537]) {
      error = "invalid state size, format, or core version"; return false;
    }
    serializer s{blob.data(), (uint)blob.size()};
    bool restored = emulator->unserialize(s);
    if(!restored) error = "incompatible state or emulation settings";
    return restored;
  };

  privateRoom.session.set_delay(delay);privateRoom.session.set_lobby_mode(true);
  std::string error;
  bool started=host ? privateRoom.session.host(port,nickname.data(),passphrase.data(),std::move(hooks),error)
    : privateRoom.session.join(address.data(),port,nickname.data(),passphrase.data(),std::move(hooks),error);
  if(!started){netplayWindow.status.setText(error.c_str());return false;}
  privateRoom.prepared=true;privateRoom.inputs[0]=privateRoom.inputs[1]=0;
  netplayPublishGame();roomMenus(true);
  return true;
}
auto Program::netplayBeginGame() -> void {
  std::string error;
  if(!privateRoom.session.start_game(error)) {netplayWindow.status.setText(error.c_str());return;}
  presentation.runEmulation.setChecked();frameAdvanceLock=false;privateRoom.lastHash=~0u;
}

auto Program::netplayStop() -> void {
  privateRoom.session.close();
  if(privateRoom.prepared) {
    privateRoom.prepared = false;
    if(privateRoom.devicesChanged) for(uint i = 0; i < 2; ++i) emulator->connect(i, privateRoom.savedDevices[i]);
    privateRoom.devicesChanged=false;privateRoom.localIssue="";
    privateRoom.initialState.clear();
    rewindReset();
    presentation.updateDeviceSelections();
    showMessage("Left the private room.");
    netplayWindow.passphrase.setText("");
    netplayWindow.status.setText("Room closed.");
    netplayWindow.update();
  }
}

auto Program::netplayStep() -> bool {
  auto status = privateRoom.session.status();
  if(privateRoom.session.desynced() || status == bsnesx::net::Status::failed || status == bsnesx::net::Status::closed) {
    string message{privateRoom.session.message().c_str()};
    netplayStop();
    presentation.pauseEmulation.setChecked();
    netplayWindow.status.setText(message);
    showMessage(message);
    return false;
  }
  uint16_t buttons = 0;
  if(privateRoom.session.status()==bsnesx::net::Status::running && (focused() || inputSettings.allowInput().checked())) {
    for(uint i = 0; i < 12; ++i) if(auto mapping = inputManager.mapping(0, 1, i))
      if(mapping->poll()) buttons |= 1u << i;
  }
  bool ready = privateRoom.session.exchange(buttons, privateRoom.inputs[0], privateRoom.inputs[1]);
  static uint64_t lastUiUpdate = 0;
  auto now = chrono::millisecond();
  if(now - lastUiUpdate >= 200) { lastUiUpdate = now; netplayWindow.update(); }
  return ready;
}

auto Program::netplayAfterFrame() -> void {
  uint32_t frame = privateRoom.session.frame();
  if(frame && frame % bsnesx::net::Session::kStateCheckInterval == 0 && privateRoom.lastHash != frame) {
    privateRoom.lastHash = frame;
    auto state = emulator->serialize(true);
    auto hash = roomHash(state.data(), state.size());
    privateRoom.session.report_state_hash(frame, hash);

  }
}
