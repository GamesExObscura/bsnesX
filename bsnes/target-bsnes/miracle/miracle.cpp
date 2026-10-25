#include "../bsnes.hpp"
#include <cmath>
#if defined(_WIN32)
  #include <windows.h>
#endif

namespace {

constexpr uint DefaultMiracleVolume = 220;
constexpr uint MiracleUiTimerMs = 16;
constexpr uint MiracleFocusReturnMs = 1000;

struct MiracleKeyboardSynth {
  auto setVolume(double gain) -> void {
    outputGain = max(0.0, min(4.0, gain));
  }

  auto setLocalState(const Emulator::MiraclePianoState& state) -> void {
    for(uint index : range(Emulator::MiraclePianoNumButtons)) {
      bool pressed = state.pressedButtons[index];
      if(pressed && !previousLocalButtons[index]) {
        switch(index) {
        case Emulator::MiraclePianoButtonPiano: localInstrument = 0; break;
        case Emulator::MiraclePianoButtonHarpsichord: localInstrument = 1; break;
        case Emulator::MiraclePianoButtonOrgan: localInstrument = 2; break;
        case Emulator::MiraclePianoButtonVibraphone: localInstrument = 3; break;
        case Emulator::MiraclePianoButtonElectricPiano: localInstrument = 4; break;
        case Emulator::MiraclePianoButtonSynthesizer: localInstrument = 5; break;
        case Emulator::MiraclePianoButtonUp: if(localOctaveShift < 2) localOctaveShift++; break;
        case Emulator::MiraclePianoButtonDown: if(localOctaveShift > -2) localOctaveShift--; break;
        }
      }
      previousLocalButtons[index] = pressed;
    }

    localSustain = state.sustainPedal;
    for(uint index : range(Emulator::MiraclePianoNumKeys)) {
      bool pressed = state.pressedKeys[index];
      bool wasPressed = localPressed[index];
      localPressed[index] = pressed;
      if(pressed && !wasPressed) {
        localSounding[index] = true;
        localLevels[index] = max(0.25, (state.velocity[index] ? state.velocity[index] : 0x64) / 127.0);
        localPhases[index] = 0.0;
      }
    }
    if(!localSustain) {
      for(uint index : range(Emulator::MiraclePianoNumKeys)) {
        if(!localPressed[index] && localLevels[index] < 0.0005) {
          localSounding[index] = false;
          localLevels[index] = 0.0;
        }
      }
    }
  }

  auto pushByte(uint8 data) -> void {
    if(data == 0xff) {
      resetRemote();
      parserStatus = 0;
      parserNeeded = 0;
      parserHave = 0;
      sysexActive = false;
      sysexLength = 0;
      return;
    }

    if(data == 0xf0) {
      sysexActive = true;
      sysexLength = 0;
      sysexBuffer[sysexLength++] = data;
      parserStatus = 0;
      parserNeeded = 0;
      parserHave = 0;
      return;
    }

    if(sysexActive) {
      if(sysexLength < sizeof(sysexBuffer)) sysexBuffer[sysexLength++] = data;
      if(data == 0xf7) {
        dispatchSysex();
        sysexActive = false;
        sysexLength = 0;
      }
      return;
    }

    if(data >= 0xf8) return;

    if(data & 0x80) {
      parserStatus = data;
      parserHave = 0;
      switch(parserStatus & 0xf0) {
      case 0x80:
      case 0x90:
      case 0xa0:
      case 0xb0:
      case 0xe0:
        parserNeeded = 2;
        break;
      case 0xc0:
      case 0xd0:
        parserNeeded = 1;
        break;
      default:
        parserStatus = 0;
        parserNeeded = 0;
        break;
      }
      return;
    }

    if(!parserStatus || !parserNeeded) return;
    parserData[parserHave++] = data;
    if(parserHave < parserNeeded) return;

    dispatchMessage(parserStatus, parserData[0], parserNeeded > 1 ? parserData[1] : 0);
    parserHave = 0;
  }

  auto mix(double* samples, uint channels) -> void {
    if(channels < 2) return;

    double left = 0.0;
    double right = 0.0;
    uint active = 0;

    for(uint key : range(Emulator::MiraclePianoNumKeys)) {
      if(!localSounding[key]) continue;
      active++;
      double voice = stepWave(localPhases[key], localNote(key), localInstrument);
      double gain = localLevels[key];
      double pan = ((int)key - 24) / 32.0;
      left += voice * gain * (pan <= 0.0 ? 1.0 : 1.0 - pan);
      right += voice * gain * (pan >= 0.0 ? 1.0 : 1.0 + pan);
      advanceLevel(localLevels[key], localSounding[key], localPressed[key], localSustain, localInstrument);
    }

    for(uint channel : range(16)) {
      for(uint note : range(128)) {
        if(!remoteSounding[channel][note]) continue;
        active++;
        double voice = stepWave(remotePhases[channel][note], note, remoteProgram[channel]);
        double gain = remoteLevels[channel][note];
        double pan = ((int)note - 60) / 48.0;
        if(pan < -1.0) pan = -1.0;
        if(pan > 1.0) pan = 1.0;
        left += voice * gain * (pan <= 0.0 ? 1.0 : 1.0 - pan);
        right += voice * gain * (pan >= 0.0 ? 1.0 : 1.0 + pan);
        advanceRemoteLevel(remoteLevels[channel][note], remoteSounding[channel][note], remoteSustain[channel], remoteProgram[channel]);
      }
    }

    vibratoPhase += 5.6 / sampleRate;
    if(vibratoPhase >= 1.0) vibratoPhase -= std::floor(vibratoPhase);

    if(active) {
      double gain = 0.28 / std::sqrt((double)active);
      left = max(-0.95, min(0.95, left * gain * outputGain));
      right = max(-0.95, min(0.95, right * gain * outputGain));
      samples[0] += left;
      samples[1] += right;
    }
  }

  auto reset() -> void {
    memory::fill(previousLocalButtons, Emulator::MiraclePianoNumButtons, false);
    memory::fill(localPressed, Emulator::MiraclePianoNumKeys, false);
    memory::fill(localSounding, Emulator::MiraclePianoNumKeys, false);
    memory::fill(localPhases, Emulator::MiraclePianoNumKeys, 0.0);
    memory::fill(localLevels, Emulator::MiraclePianoNumKeys, 0.0);
    localSustain = false;
    localInstrument = 0;
    localOctaveShift = 0;
    resetRemote();
    parserStatus = 0;
    parserNeeded = 0;
    parserHave = 0;
    sysexActive = false;
    sysexLength = 0;
    vibratoPhase = 0.0;
  }

private:
  auto resetRemote() -> void {
    memory::fill(remotePressed, 16 * 128, false);
    memory::fill(remoteSounding, 16 * 128, false);
    memory::fill(remotePhases, 16 * 128, 0.0);
    memory::fill(remoteLevels, 16 * 128, 0.0);
    memory::fill(remoteSustain, 16, false);
    memory::fill(remoteProgram, 16, 0u);
  }

  auto silenceRemoteChannel(uint channel) -> void {
    if(channel >= 16) return;
    memory::fill(remotePressed[channel], 128, false);
    memory::fill(remoteSounding[channel], 128, false);
    memory::fill(remotePhases[channel], 128, 0.0);
    remoteSustain[channel] = false;
  }

  auto releaseRemoteChannel(uint channel) -> void {
    if(channel >= 16) return;
    memory::fill(remotePressed[channel], 128, false);
    for(uint note : range(128)) {
      if(!remoteSustain[channel]) remoteSounding[channel][note] = false;
    }
  }

  auto dispatchSysex() -> void {
    if(sysexLength < 7) return;
    if(sysexBuffer[0] != 0xf0) return;
    if(sysexBuffer[1] != 0x00) return;
    if(sysexBuffer[2] != 0x00) return;
    if(sysexBuffer[3] != 0x42) return;
    if(sysexBuffer[4] != 0x01) return;

    switch(sysexBuffer[5]) {
    case 0x07:
      resetRemote();
      break;
    }
  }

  auto localNote(uint key) const -> int {
    return Emulator::MiraclePianoBaseNote + (int)key + localOctaveShift * 12;
  }

  auto instrumentFromProgram(uint8 program) const -> uint {
    if(program == 4 || program == 5) return 4;
    if(program == 6 || program == 7) return 1;
    if(program <= 7) return 0;
    if(program >= 16 && program <= 23) return 2;
    if(program == 11) return 3;
    return 5;
  }

  auto isSustainingInstrument(uint instrument) const -> bool {
    return instrument == 2 || instrument == 5;
  }

  auto decayForInstrument(uint instrument, bool keyHeld) const -> double {
    if(isSustainingInstrument(instrument)) return keyHeld ? 1.0 : 0.99970;
    switch(instrument) {
    case 1: return 0.99972;  // harpsichord
    case 3: return 0.99990;  // vibraphone
    case 4: return 0.99986;  // electric piano
    default: return 0.99984; // piano-like
    }
  }

  auto advanceLevel(double& level, bool& sounding, bool keyHeld, bool sustainHeld, uint instrument) const -> void {
    bool hold = keyHeld || sustainHeld;
    double decay = decayForInstrument(instrument, hold);
    if(keyHeld && isSustainingInstrument(instrument)) {
      if(level < 0.80) level = min(0.80, level + 0.0025);
    } else if(sustainHeld && !keyHeld) {
      level *= 0.99996;
    } else {
      level *= decay;
    }
    if(level < 0.0005) {
      level = 0.0;
      sounding = false;
    }
  }

  auto advanceRemoteLevel(double& level, bool& sounding, bool sustainHeld, uint instrument) const -> void {
    if(sustainHeld) {
      level *= 0.99996;
    } else {
      switch(instrument) {
      case 1: level *= 0.99960; break;  // harpsichord
      case 3: level *= 0.99990; break;  // vibraphone
      case 4: level *= 0.99982; break;  // electric piano
      case 2:
      case 5: level *= 0.99988; break;  // organ/synth from game side should still release
      default: level *= 0.99976; break; // piano-like
      }
    }
    if(level < 0.0005) {
      level = 0.0;
      sounding = false;
    }
  }

  auto dispatchMessage(uint8 status, uint8 data1, uint8 data2) -> void {
    uint channel = status & 0x0f;
    switch(status & 0xf0) {
    case 0x80:
      if(data1 < 128) remotePressed[channel][data1] = false;
      break;
    case 0x90:
      if(data1 >= 128) break;
      if(data2) {
        remotePressed[channel][data1] = true;
        remoteSounding[channel][data1] = true;
        remoteLevels[channel][data1] = max(0.20, data2 / 127.0);
        remotePhases[channel][data1] = 0.0;
      } else {
        remotePressed[channel][data1] = false;
      }
      break;
    case 0xb0:
      if(data1 == 0x40) {
        remoteSustain[channel] = data2 >= 0x40;
      } else if(data1 == 0x78 || data1 == 0x7b) {
        silenceRemoteChannel(channel);
      } else if(data1 == 0x79) {
        remoteSustain[channel] = false;
      } else if(data1 == 0x7c || data1 == 0x7d || data1 == 0x7e || data1 == 0x7f) {
        releaseRemoteChannel(channel);
      }
      break;
    case 0xc0:
      remoteProgram[channel] = instrumentFromProgram(data1);
      break;
    }
  }

  auto frequencyFor(int note) const -> double {
    return 440.0 * std::pow(2.0, (note - 69) / 12.0);
  }

  auto waveform(double phase, int note, uint instrument) const -> double {
    constexpr double tau = 6.28318530717958647692;
    double sine = std::sin(tau * phase);
    switch(instrument) {
    case 1: return 0.60 * sine + 0.28 * std::sin(tau * 2.0 * phase) + 0.14 * std::sin(tau * 3.0 * phase);
    case 2: return 0.72 * sine + 0.22 * std::sin(tau * 2.0 * phase) + 0.10 * std::sin(tau * 4.0 * phase);
    case 3: {
      double lfo = std::sin(tau * vibratoPhase) * 0.015;
      return 0.75 * std::sin(tau * (phase + lfo)) + 0.18 * std::sin(tau * 3.0 * (phase + lfo));
    }
    case 4: return 0.68 * sine + 0.22 * std::sin(tau * 2.0 * phase) + 0.10 * std::sin(tau * 5.0 * phase);
    case 5: return sine >= 0.0 ? 0.70 : -0.70;
    default: {
      double brightness = 0.18 + 0.06 * ((note % 12) / 11.0);
      return 0.78 * sine + brightness * std::sin(tau * 2.0 * phase) + 0.08 * std::sin(tau * 3.0 * phase);
    }
    }
  }

  auto stepWave(double& phase, int note, uint instrument) const -> double {
    double step = frequencyFor(note) / sampleRate;
    phase += step;
    if(phase >= 1.0) phase -= std::floor(phase);
    return waveform(phase, note, instrument);
  }

  static constexpr double sampleRate = 48000.0;

  bool previousLocalButtons[Emulator::MiraclePianoNumButtons] = {};
  bool localPressed[Emulator::MiraclePianoNumKeys] = {};
  bool localSounding[Emulator::MiraclePianoNumKeys] = {};
  double localPhases[Emulator::MiraclePianoNumKeys] = {};
  double localLevels[Emulator::MiraclePianoNumKeys] = {};
  bool localSustain = false;
  int localOctaveShift = 0;
  uint localInstrument = 0;

  bool remotePressed[16][128] = {};
  bool remoteSounding[16][128] = {};
  double remotePhases[16][128] = {};
  double remoteLevels[16][128] = {};
  bool remoteSustain[16] = {};
  uint remoteProgram[16] = {};

  uint8 parserStatus = 0;
  uint8 parserData[2] = {};
  uint parserNeeded = 0;
  uint parserHave = 0;
  bool sysexActive = false;
  uint8 sysexBuffer[16] = {};
  uint sysexLength = 0;

  double vibratoPhase = 0.0;
  double outputGain = DefaultMiracleVolume / 100.0;
};

auto packColor(uint8 r, uint8 g, uint8 b) -> uint32_t {
  return 0xff000000u | (r << 16) | (g << 8) | b;
}

auto fillRect(uint32_t* pixels, uint width, uint height, int x, int y, int w, int h, uint32_t color) -> void {
  if(w <= 0 || h <= 0) return;
  if(width == 0 || height == 0) return;
  for(int py = y; py < y + h; py++) {
    if(py < 0) continue;
    if((uint)py >= height) break;
    for(int px = x; px < x + w; px++) {
      if(px < 0) continue;
      if((uint)px >= width) break;
      pixels[py * width + px] = color;
    }
  }
}

auto strokeRect(uint32_t* pixels, uint width, uint height, int x, int y, int w, int h, uint32_t color) -> void {
  fillRect(pixels, width, height, x, y, w, 1, color);
  fillRect(pixels, width, height, x, y + h - 1, w, 1, color);
  fillRect(pixels, width, height, x, y, 1, h, color);
  fillRect(pixels, width, height, x + w - 1, y, 1, h, color);
}

auto roundedPanel(uint32_t* pixels, uint width, uint height, Geometry area,
    int radius, uint32_t top, uint32_t bottom, uint32_t border) -> void {
  for(int y = 0; y < area.height(); y++) {
    int inset = 0;
    int edge = min(y, area.height() - 1 - y);
    if(edge < radius) inset = radius - (int)std::sqrt(max(0.0,
      (double)radius * radius - (double)(radius - edge) * (radius - edge)));
    double t = (double)y / max(1, area.height() - 1);
    uint32_t color = 0xff000000;
    for(int shift = 0; shift <= 16; shift += 8) {
      int a = (top >> shift) & 255, b = (bottom >> shift) & 255;
      color |= (uint32_t)(a + (b - a) * t) << shift;
    }
    fillRect(pixels, width, height, area.x() + inset, area.y() + y,
      area.width() - inset * 2, 1, y == 0 || y == area.height() - 1 ? border : color);
    fillRect(pixels, width, height, area.x() + inset, area.y() + y, 1, 1, border);
    fillRect(pixels, width, height, area.x() + area.width() - inset - 1, area.y() + y, 1, 1, border);
  }
}

auto drawPanelLabels(uint32_t* pixels, int width, int height,
    const Geometry* buttons, Geometry pedal) -> void {
#if defined(_WIN32)
  BITMAPINFO info {};
  info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
  info.bmiHeader.biWidth = width;
  info.bmiHeader.biHeight = -height;
  info.bmiHeader.biPlanes = 1;
  info.bmiHeader.biBitCount = 32;
  void* bits = nullptr;
  HDC dc = CreateCompatibleDC(nullptr);
  HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
  if(!bitmap || !bits) { if(bitmap) DeleteObject(bitmap); DeleteDC(dc); return; }
  auto previous = SelectObject(dc, bitmap);
  memory::copy<uint32_t>(bits, pixels, width * height);
  HFONT font = CreateFontW(-14, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
    DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
    DEFAULT_PITCH, L"Segoe UI");
  auto previousFont = SelectObject(dc, font);
  SetBkMode(dc, TRANSPARENT);
  SetTextColor(dc, RGB(24, 24, 24));
  const wchar_t* names[] = {L"Piano", L"Harpsi", L"Organ", L"Vibra", L"E.Piano", L"Synth", L"Up", L"Down"};
  for(int i = 0; i < 8; i++) {
    RECT rc {(LONG)buttons[i].x() - 6, (LONG)buttons[i].y() - 28,
      (LONG)(buttons[i].x() + buttons[i].width()) + 6, (LONG)buttons[i].y() - 4};
    DrawTextW(dc, names[i], -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
  }
  RECT rc {(LONG)pedal.x() - 30, (LONG)pedal.y() - 26,
    (LONG)(pedal.x() + pedal.width()) + 30, (LONG)pedal.y() - 4};
  DrawTextW(dc, L"Sustain", -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
  GdiFlush();
  memory::copy<uint32_t>(pixels, bits, width * height);
  for(int i = 0; i < width * height; i++) pixels[i] |= 0xff000000;
  SelectObject(dc, previousFont);
  DeleteObject(font);
  SelectObject(dc, previous);
  DeleteObject(bitmap);
  DeleteDC(dc);
#endif
}

MiracleKeyboardSynth miracleSynth;

auto miracleWindowRectVisible(const Geometry& geometry) -> bool {
#if defined(_WIN32)
  RECT virtualRect {};
  virtualRect.left = GetSystemMetrics(SM_XVIRTUALSCREEN);
  virtualRect.top = GetSystemMetrics(SM_YVIRTUALSCREEN);
  virtualRect.right = virtualRect.left + GetSystemMetrics(SM_CXVIRTUALSCREEN);
  virtualRect.bottom = virtualRect.top + GetSystemMetrics(SM_CYVIRTUALSCREEN);

  RECT rect {
    (LONG)geometry.x(),
    (LONG)geometry.y(),
    (LONG)(geometry.x() + geometry.width()),
    (LONG)(geometry.y() + geometry.height())
  };
  RECT intersection {};
  return IntersectRect(&intersection, &virtualRect, &rect) != 0;
#else
  auto workspace = Desktop::workspace();
  return geometry.x() < workspace.x() + workspace.width()
      && geometry.y() < workspace.y() + workspace.height()
      && geometry.x() + geometry.width() > workspace.x()
      && geometry.y() + geometry.height() > workspace.y();
#endif
}

auto defaultMiracleWindowGeometry() -> Geometry {
  auto workspace = Desktop::workspace();
  int width = min(1120, max(900, workspace.width() - 40));
  int height = min(520, max(420, workspace.height() - 40));
  int x = workspace.x() + max(0, (workspace.width() - width) / 2);
  int y = workspace.y() + max(0, (workspace.height() - height) / 2);
  return {x, y, width, height};
}

auto loadMiracleWindowGeometry() -> Geometry {
  Geometry geometry = defaultMiracleWindowGeometry();
  if(auto node = settings["MiraclePiano/Geometry/X"]) geometry.setX(node.integer());
  if(auto node = settings["MiraclePiano/Geometry/Y"]) geometry.setY(node.integer());
  if(auto node = settings["MiraclePiano/Geometry/Width"]) geometry.setWidth(max(900, (int)node.natural()));
  if(auto node = settings["MiraclePiano/Geometry/Height"]) geometry.setHeight(max(420, (int)node.natural()));
  if(!miracleWindowRectVisible(geometry)) geometry = defaultMiracleWindowGeometry();
  return geometry;
}

auto saveMiracleWindowGeometry(const Geometry& geometry) -> void {
  settings("MiraclePiano/Geometry/X").setValue(geometry.x());
  settings("MiraclePiano/Geometry/Y").setValue(geometry.y());
  settings("MiraclePiano/Geometry/Width").setValue(geometry.width());
  settings("MiraclePiano/Geometry/Height").setValue(geometry.height());
  settings.save();
}

auto miracleWindowMaximized() -> bool {
  if(auto node = settings["MiraclePiano/Maximized"]) return node.boolean();
  return false;
}

auto saveMiracleWindowMaximized(bool maximized) -> void {
  settings("MiraclePiano/Maximized").setValue(maximized);
  settings.save();
}

auto miracleVolumePercent() -> uint {
  if(auto node = settings["MiraclePiano/Volume"]) {
    return max(25u, min(400u, node.natural()));
  }
  return DefaultMiracleVolume;
}

}

MiraclePianoWindow miraclePianoWindow;

auto MiraclePianoWindow::create() -> void {
  setTitle("Miracle Piano");
  setSize({1120_sx, 520_sy});
  setResizable(true);
  setDismissable();

  volumeLabel.setText("Keyboard Volume:");
  volumeValue.setAlignment(0.5);
  volumeSlider.setLength(401).setPosition(miracleVolumePercent()).onChange([&] {
    settings("MiraclePiano/Volume").setValue(volumeSlider.position());
    settings.save();
    updateVolumeControls();
  });
  updateVolumeControls();

  keyboardCanvas.onMousePress([&](auto button) {
    if(button != Mouse::Button::Left) return;
    auto screenPosition = Mouse::position();
    lastMousePosition = screenToKeyboard(screenPosition);
    for(uint index : range(Emulator::MiraclePianoNumButtons)) {
      if(contains(panelButtons[index], lastMousePosition)) {
        pulseButton(index);
        return;
      }
    }
    if(contains(pedalRect, lastMousePosition)) {
      sustainPressed = !sustainPressed;
      scheduleFocusReturn();
      dirty = true;
      return;
    }
    if(locateKey(lastMousePosition) >= 0) {
      mouseHeld = true;
      pressMouseKey(lastMousePosition);
    }
  });
  keyboardCanvas.onMouseMove([&](auto position) {
    lastMousePosition = screenToKeyboard(position);
    if(mouseHeld) pressMouseKey(lastMousePosition);
  });
  keyboardCanvas.onMouseRelease([&](auto button) {
    if(button != Mouse::Button::Left) return;
    mouseHeld = false;
    draggingWindow = false;
    releaseMouseKey();
  });
  keyboardCanvas.onMouseLeave([&] {
    if(!mouseHeld) releaseMouseKey();
  });

  keyboardCanvas.onSize([&] {
    updateKeyLayout();
    dirty = true;
    render();
  });

  timer.onActivate([&] { timerEvent(); }).setInterval(MiracleUiTimerMs);
  onMove([&] {
    if(!maximized()) saveMiracleWindowGeometry(frameGeometry());
  });
  onSize([&] {
    if(!maximized()) saveMiracleWindowGeometry(frameGeometry());
  });
  onClose([&] {
    saveMiracleWindowMaximized(maximized());
    saveMiracleWindowGeometry(maximized() ? geometry() : frameGeometry());
    setVisible(false);
  });

  setFrameGeometry(loadMiracleWindowGeometry());
  if(miracleWindowMaximized()) setMaximized(true);
  updateKeyLayout();
  render();
}

auto MiraclePianoWindow::setVisible(bool visible) -> MiraclePianoWindow& {
  Window::setVisible(visible);
  timer.setEnabled(visible);
  dirty = true;
  if(!visible) {
    mouseHeld = false;
    mouseKey = -1;
    draggingWindow = false;
    focusReturnTicks = 0;
    memory::fill(keyPressed, Emulator::MiraclePianoNumKeys, false);
    memory::fill(buttonPulse, Emulator::MiraclePianoNumButtons, 0u);
    sustainPressed = false;
    render();
  } else {
    scheduleFocusReturn();
  }
  render();
  return *this;
}

auto MiraclePianoWindow::state(Emulator::MiraclePianoState& state) const -> bool {
  state = {};
  if(!visible()) return false;

  for(uint index : range(Emulator::MiraclePianoNumKeys)) {
    state.pressedKeys[index] = keyPressed[index];
    state.velocity[index] = keyPressed[index] ? 0x64 : 0x00;
  }
  for(uint index : range(Emulator::MiraclePianoNumButtons)) {
    state.pressedButtons[index] = buttonPulse[index] ? 1 : 0;
  }
  state.sustainPedal = sustainPressed;
  return true;
}

auto MiraclePianoWindow::toggle() -> void {
  setVisible(!visible());
  if(visible()) setFocused();
}

auto MiraclePianoWindow::pulseButton(uint index) -> void {
  buttonPulse[index] = 8;
  scheduleFocusReturn();
  dirty = true;
}

auto MiraclePianoWindow::synchronizePreview() -> void {
}

auto MiraclePianoWindow::scheduleFocusReturn() -> void {
  focusReturnTicks = max(1u, MiracleFocusReturnMs / MiracleUiTimerMs);
}

auto MiraclePianoWindow::timerEvent() -> void {
  if(!visible()) return;

  if(draggingWindow) {
    if(!Mouse::pressed(Mouse::Button::Left)) {
      draggingWindow = false;
    } else {
      auto position = Mouse::position();
      setFramePosition({
        dragOriginWindow.x() + position.x() - dragOriginMouse.x(),
        dragOriginWindow.y() + position.y() - dragOriginMouse.y()
      });
    }
  }

  bool buttonChanged = false;
  for(uint index : range(Emulator::MiraclePianoNumButtons)) {
    if(buttonPulse[index]) {
      buttonPulse[index]--;
      if(!buttonPulse[index]) buttonChanged = true;
    }
  }
  if(focusReturnTicks) {
    if(--focusReturnTicks == 0) {
      presentation.setFocused();
      presentation.viewport.setFocused();
    }
  }
  if(buttonChanged || dirty) {
    render();
    dirty = false;
  }
}

auto MiraclePianoWindow::updateVolumeControls() -> void {
  uint volume = max(25u, min(400u, volumeSlider.position()));
  volumeValue.setText({volume, "%"});
  miracleSynth.setVolume(volume / 100.0);
}

auto MiraclePianoWindow::isBlackKey(int note) const -> bool {
  switch(note % 12) {
  case 1:
  case 3:
  case 6:
  case 8:
  case 10:
    return true;
  default:
    return false;
  }
}

auto MiraclePianoWindow::whiteKeyIndex(int note) const -> int {
  int index = 0;
  for(int position = 0; position < note; position++) {
    if(!isBlackKey(position)) index++;
  }
  return index;
}

auto MiraclePianoWindow::updateKeyLayout() -> void {
  auto size = keyboardCanvas.geometry().size();
  if(size.width() <= 0 || size.height() <= 0) return;
  int whiteCount = 29;
  int whiteWidth = max(1, (size.width() - 64) / whiteCount);
  int keyboardWidth = whiteWidth * whiteCount;
  int offsetX = (size.width() - keyboardWidth) / 2;
  int panelHeight = max(60, (size.height() - 56) * 34 / 100);
  int keyTop = 28 + panelHeight + 94;
  int whiteHeight = max(1, size.height() - 28 - keyTop);
  int buttonWidth = max(1, min(108, (size.width() - 64 - 18 * 7) / 8));
  int buttonStart = (size.width() - (buttonWidth * 8 + 18 * 7)) / 2;
  for(uint index : range(Emulator::MiraclePianoNumButtons)) {
    panelButtons[index] = {buttonStart + (int)index * (buttonWidth + 18), 62,
      buttonWidth, max(24, min(buttonWidth, panelHeight - 42))};
  }
  pedalRect = {size.width() / 2 - 44, 28 + panelHeight + 34, 88, 32};
  int blackWidth = whiteWidth * 58 / 100;
  int blackHeight = whiteHeight * 62 / 100;

  for(uint index : range(Emulator::MiraclePianoNumKeys)) {
    whiteKeys[index] = {};
    blackKeys[index] = {};
    if(isBlackKey(index)) {
      int priorWhite = whiteKeyIndex(index);
      int center = offsetX + priorWhite * whiteWidth;
      blackKeys[index] = {center - blackWidth / 2, keyTop, blackWidth, blackHeight};
    } else {
      int whiteIndex = whiteKeyIndex(index);
      whiteKeys[index] = {offsetX + whiteIndex * whiteWidth, keyTop, whiteWidth, whiteHeight};
    }
  }
}

auto MiraclePianoWindow::screenToKeyboard(Position position) const -> Position {
  auto windowPosition = geometry().position();
  auto canvasPosition = keyboardCanvas.geometry().position();
  return {
    position.x() - windowPosition.x() - canvasPosition.x(),
    position.y() - windowPosition.y() - canvasPosition.y()
  };
}

auto MiraclePianoWindow::locateKey(Position position) const -> int {
  for(int index = 0; index < (int)Emulator::MiraclePianoNumKeys; index++) {
    if(isBlackKey(index) && contains(blackKeys[index], position)) return index;
  }
  for(int index = 0; index < (int)Emulator::MiraclePianoNumKeys; index++) {
    if(!isBlackKey(index) && contains(whiteKeys[index], position)) return index;
  }
  return -1;
}

auto MiraclePianoWindow::contains(const Geometry& area, const Position& position) const -> bool {
  return position.x() >= area.x() && position.x() < area.x() + area.width()
      && position.y() >= area.y() && position.y() < area.y() + area.height();
}

auto MiraclePianoWindow::pressMouseKey(Position position) -> void {
  int key = locateKey(position);
  if(key == mouseKey) return;
  if(mouseKey >= 0) keyPressed[mouseKey] = false;
  mouseKey = key;
  if(mouseKey >= 0) keyPressed[mouseKey] = true;
  scheduleFocusReturn();
  dirty = true;
}

auto MiraclePianoWindow::releaseMouseKey() -> void {
  if(mouseKey >= 0) {
    keyPressed[mouseKey] = false;
    mouseKey = -1;
    scheduleFocusReturn();
    dirty = true;
  }
}

auto MiraclePianoWindow::render() -> void {
  auto size = keyboardCanvas.geometry().size();
  if(size.width() <= 0 || size.height() <= 0) return;

  if(keyboardBufferSize.width() != size.width() || keyboardBufferSize.height() != size.height()) {
    image icon;
    icon.allocate(size.width(), size.height());
    keyboardCanvas.setIcon(icon);
    keyboardBufferSize = size;
  }

  auto pixels = keyboardCanvas.data();
  if(!pixels) return;

  fillRect(pixels, size.width(), size.height(), 0, 0, size.width(), size.height(), packColor(199, 193, 184));
  fillRect(pixels, size.width(), size.height(), 10, 10, size.width() - 20, size.height() - 20, packColor(219, 214, 205));
  strokeRect(pixels, size.width(), size.height(), 10, 10, size.width() - 20, size.height() - 20, packColor(116, 109, 100));

  roundedPanel(pixels, size.width(), size.height(),
    {10, 10, size.width() - 20, size.height() - 20}, 22,
    packColor(224, 219, 209), packColor(190, 184, 174), packColor(112, 106, 98));
  roundedPanel(pixels, size.width(), size.height(),
    {28, 28, size.width() - 56, whiteKeys[0].y() - 36}, 16,
    packColor(236, 232, 224), packColor(210, 204, 194), packColor(130, 122, 112));
  for(uint index : range(Emulator::MiraclePianoNumButtons)) {
    roundedPanel(pixels, size.width(), size.height(), panelButtons[index], 6,
      buttonPulse[index] ? packColor(95, 108, 126) : packColor(80, 80, 80),
      buttonPulse[index] ? packColor(50, 65, 85) : packColor(38, 38, 38), packColor(8, 8, 8));
  }
  roundedPanel(pixels, size.width(), size.height(), pedalRect, 6,
    sustainPressed ? packColor(95, 108, 126) : packColor(80, 80, 80),
    sustainPressed ? packColor(50, 65, 85) : packColor(38, 38, 38), packColor(8, 8, 8));
  drawPanelLabels(pixels, size.width(), size.height(), panelButtons, pedalRect);

  for(uint index : range(Emulator::MiraclePianoNumKeys)) {
    if(isBlackKey(index)) continue;
    auto key = whiteKeys[index];
    uint32_t fill = keyPressed[index] ? packColor(197, 214, 236) : packColor(247, 244, 238);
    fillRect(pixels, size.width(), size.height(), key.x(), key.y(), key.width(), key.height(), fill);
    strokeRect(pixels, size.width(), size.height(), key.x(), key.y(), key.width(), key.height(), packColor(44, 44, 44));
  }

  for(uint index : range(Emulator::MiraclePianoNumKeys)) {
    if(!isBlackKey(index)) continue;
    auto key = blackKeys[index];
    uint32_t fill = keyPressed[index] ? packColor(95, 136, 194) : packColor(30, 30, 30);
    fillRect(pixels, size.width(), size.height(), key.x(), key.y(), key.width(), key.height(), fill);
    strokeRect(pixels, size.width(), size.height(), key.x(), key.y(), key.width(), key.height(), packColor(8, 8, 8));
  }

  keyboardCanvas.update();
}

auto openMiraclePianoWindow() -> void {
  miraclePianoWindow.setVisible();
  miraclePianoWindow.setFocused();
}

auto toggleMiraclePianoWindow() -> void {
  miraclePianoWindow.toggle();
}

auto closeMiraclePianoWindow() -> void {
  miraclePianoWindow.setVisible(false);
}

auto getMiraclePianoVirtualState(Emulator::MiraclePianoState& state) -> bool {
  return miraclePianoWindow.state(state);
}

auto setMiraclePianoLocalState(const Emulator::MiraclePianoState& state) -> void {
  miracleSynth.setLocalState(state);
}

auto pushMiraclePianoDeviceByte(uint8 data) -> void {
  miracleSynth.pushByte(data);
}

auto mixMiraclePianoAudio(double* samples, uint channels) -> void {
  miracleSynth.mix(samples, channels);
}

auto resetMiraclePianoAudio() -> void {
  miracleSynth.reset();
}
