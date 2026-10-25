#pragma once

#include <emulator/miracle-piano.hpp>

struct MiraclePianoWindow : Window {
  auto create() -> void;
  auto setVisible(bool visible = true) -> MiraclePianoWindow&;
  auto state(Emulator::MiraclePianoState& state) const -> bool;
  auto toggle() -> void;

private:
  auto pulseButton(uint index) -> void;
  auto synchronizePreview() -> void;
  auto timerEvent() -> void;
  auto render() -> void;
  auto locateKey(Position position) const -> int;
  auto contains(const Geometry& area, const Position& position) const -> bool;
  auto isBlackKey(int note) const -> bool;
  auto whiteKeyIndex(int note) const -> int;
  auto updateVolumeControls() -> void;
  auto updateKeyLayout() -> void;
  auto screenToKeyboard(Position position) const -> Position;
  auto pressMouseKey(Position position) -> void;
  auto releaseMouseKey() -> void;
  auto scheduleFocusReturn() -> void;

  VerticalLayout layout{this};
    HorizontalLayout volumeLayout{&layout, Size{~0, 0}};
      Widget volumeSpacerLeft{&volumeLayout, Size{~0, 0}};
      Label volumeLabel{&volumeLayout, Size{110_sx, 0}};
      HorizontalSlider volumeSlider{&volumeLayout, Size{360_sx, 0}};
      Label volumeValue{&volumeLayout, Size{52_sx, 0}};
      Widget volumeSpacerRight{&volumeLayout, Size{~0, 0}};
    HorizontalLayout keyboardLayout{&layout, Size{~0, ~0}};
      Canvas keyboardCanvas{&keyboardLayout, Size{~0, ~0}};

  Timer timer;
  Size keyboardBufferSize;
  Geometry panelButtons[Emulator::MiraclePianoNumButtons] = {};
  Geometry pedalRect;
  bool sustainPressed = false;
  bool keyPressed[Emulator::MiraclePianoNumKeys] = {};
  uint buttonPulse[Emulator::MiraclePianoNumButtons] = {};
  Geometry whiteKeys[Emulator::MiraclePianoNumKeys] = {};
  Geometry blackKeys[Emulator::MiraclePianoNumKeys] = {};
  int mouseKey = -1;
  bool mouseHeld = false;
  bool draggingWindow = false;
  bool dirty = true;
  uint focusReturnTicks = 0;
  Position dragOriginMouse;
  Position dragOriginWindow;
  Position lastMousePosition;
};

extern MiraclePianoWindow miraclePianoWindow;

auto openMiraclePianoWindow() -> void;
auto toggleMiraclePianoWindow() -> void;
auto closeMiraclePianoWindow() -> void;
auto getMiraclePianoVirtualState(Emulator::MiraclePianoState& state) -> bool;
auto setMiraclePianoLocalState(const Emulator::MiraclePianoState& state) -> void;
auto pushMiraclePianoDeviceByte(uint8 data) -> void;
auto mixMiraclePianoAudio(double* samples, uint channels) -> void;
auto resetMiraclePianoAudio() -> void;
