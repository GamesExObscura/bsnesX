#pragma once

#include <emulator/types.hpp>

namespace Emulator {

enum : uint {
  MiraclePianoNumKeys = 49,
  MiraclePianoNumButtons = 8,
  MiraclePianoBaseNote = 0x24,
};

enum MiraclePianoButton : uint {
  MiraclePianoButtonPiano,
  MiraclePianoButtonHarpsichord,
  MiraclePianoButtonOrgan,
  MiraclePianoButtonVibraphone,
  MiraclePianoButtonElectricPiano,
  MiraclePianoButtonSynthesizer,
  MiraclePianoButtonUp,
  MiraclePianoButtonDown,
};

struct MiraclePianoState {
  uint8 pressedKeys[MiraclePianoNumKeys] = {};
  uint8 velocity[MiraclePianoNumKeys] = {};
  uint8 pressedButtons[MiraclePianoNumButtons] = {};
  uint8 sustainPedal = 0;
};

}
