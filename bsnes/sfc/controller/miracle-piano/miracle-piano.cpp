MiraclePiano::MiraclePiano(uint port) : Controller(port) {
}

auto MiraclePiano::rawClock() const -> uint32 {
  return cpu.vcounter() * 1364u + cpu.hcounter();
}

auto MiraclePiano::currentClock() -> uint64 {
  auto raw = rawClock();
  if(raw < lastRawClock) {
    // Miracle serial pulses are only a few dozen CPU clocks wide, so we do not
    // need an exact odd-field short-scanline correction here. We only need a
    // monotonic controller timestamp across frame wrap.
    clockEpoch += Region::NTSC() ? 357368ull : 425568ull;
  }
  lastRawClock = raw;
  return clockEpoch + raw;
}

auto MiraclePiano::queueByte(uint8 value) -> void {
  if(queueSize >= sizeof(queue)) return;
  queue[(queueHead + queueSize) % sizeof(queue)] = value;
  queueSize++;
}

auto MiraclePiano::queueBytes(const uint8* values, uint size) -> void {
  for(uint index : range(size)) queueByte(values[index]);
}

auto MiraclePiano::peekByte() const -> uint8 {
  if(!queueSize) return 0;
  return queue[queueHead];
}

auto MiraclePiano::popByte() -> void {
  if(!queueSize) return;
  queueHead = (queueHead + 1) % sizeof(queue);
  queueSize--;
}

auto MiraclePiano::queueVersionResponse() -> void {
  static const uint8 response[] = {0xf0, 0x00, 0x00, 0x42, 0x01, 0x05, 0x01, 0x0a, 0xf7};
  queueBytes(response, sizeof(response));
}

auto MiraclePiano::queueMemoryTestResponse() -> void {
  static const uint8 response[] = {0xf0, 0x00, 0x00, 0x42, 0x01, 0x0b, 0x01, 0xf7};
  queueBytes(response, sizeof(response));
}

auto MiraclePiano::queueButtonEvent(uint index, bool pressed) -> void {
  queueByte(0xf0);
  queueByte(0x00);
  queueByte(0x00);
  queueByte(0x42);
  queueByte(0x01);
  queueByte(0x01);
  queueByte((index & 7) | (pressed ? 0x08 : 0x00));
  queueByte(0xf7);
}

auto MiraclePiano::queueNoteEvent(uint8 note, uint8 velocity, bool pressed) -> void {
  // The real Miracle Piano sends note-on on channel 0 for both press and
  // release, with velocity 0 indicating note-off.
  queueByte(0x90);
  queueByte(note);
  queueByte(pressed ? velocity : 0x00);
}

auto MiraclePiano::queueSustainEvent(bool pressed) -> void {
  queueByte(0xb0);
  queueByte(0x40);
  queueByte(pressed ? 0x7f : 0x00);
}

auto MiraclePiano::resetParser() -> void {
  sysexActive = false;
  sysexLength = 0;
}

auto MiraclePiano::handleSysex() -> void {
  if(sysexLength < 6) return;
  if(sysexBuffer[0] != 0xf0) return;
  if(sysexBuffer[1] != 0x00) return;
  if(sysexBuffer[2] != 0x00) return;
  if(sysexBuffer[3] != 0x42) return;
  if(sysexBuffer[4] != 0x01) return;

  switch(sysexBuffer[5]) {
  case 0x04:
    queueVersionResponse();
    resetParser();
    return;
  case 0x07:
    queueHead = 0;
    queueSize = 0;
    replyActive = false;
    replyBit = 0;
    bootstrapIdentityPending = true;
    resetParser();
    return;
  case 0x0b:
    queueMemoryTestResponse();
    resetParser();
    return;
  }

  if(sysexLength >= sizeof(sysexBuffer)) {
    resetParser();
  }
}

auto MiraclePiano::processIncomingByte(uint8 value) -> void {
  if(platform) platform->miraclePianoTransmit(value);

  if(value == 0xff) {
    queueHead = 0;
    queueSize = 0;
    replyActive = false;
    replyBit = 0;
    bootstrapIdentityPending = true;
    resetParser();
    return;
  }

  if(value == 0xf7) {
    resetParser();
    return;
  }

  if(value == 0xf0) {
    sysexActive = true;
    sysexLength = 0;
  }

  if(!sysexActive) return;
  if(sysexLength >= sizeof(sysexBuffer)) {
    resetParser();
    return;
  }

  sysexBuffer[sysexLength++] = value;
  handleSysex();
}

auto MiraclePiano::updateInput() -> void {
  Emulator::MiraclePianoState nextState = {};
  if(platform) platform->miraclePianoState(nextState);

  for(uint index : range(Emulator::MiraclePianoNumKeys)) {
    bool pressed = nextState.pressedKeys[index];
    bool wasPressed = previousState.pressedKeys[index];
    if(pressed != wasPressed) {
      uint8 velocity = nextState.velocity[index] ? nextState.velocity[index] : 0x64;
      queueNoteEvent(Emulator::MiraclePianoBaseNote + index, velocity, pressed);
    }
  }

  for(uint index : range(Emulator::MiraclePianoNumButtons)) {
    bool pressed = nextState.pressedButtons[index];
    bool wasPressed = previousState.pressedButtons[index];
    if(pressed != wasPressed) {
      queueButtonEvent(index, pressed);
    }
  }

  if(bool(nextState.sustainPedal) != bool(previousState.sustainPedal)) {
    queueSustainEvent(nextState.sustainPedal);
  }

  state = nextState;
  previousState = nextState;
}

auto MiraclePiano::data() -> uint2 {
  auto now = currentClock();

  if(!captureActive && (longSendArmed || (currentOutBit && (now - strobeStartClock) >= LongPulseMin))) {
    captureActive = true;
    captureByte = 0;
    captureBits = 0;
    longSendArmed = false;
    shortPollPending = false;
  }

  if(captureActive) {
    captureByte = uint8((captureByte << 1) | (currentOutBit ? 1 : 0));
    captureBits++;
    if(captureBits >= 8) {
      processIncomingByte(captureByte);
      captureActive = false;
      captureByte = 0;
      captureBits = 0;
    }
    return 0;
  }

  if(replyActive) {
    uint2 bit = (~replyByte >> (7 - replyBit)) & 1;
    if(++replyBit >= 8) {
      replyActive = false;
      replyBit = 0;
      popByte();
    }
    return bit;
  }

  if(!shortPollPending) return 0;
  shortPollPending = false;

  updateInput();
  if(!queueSize && bootstrapIdentityPending) {
    queueVersionResponse();
    bootstrapIdentityPending = false;
  }
  if(!queueSize) return 0;

  replyActive = true;
  replyByte = peekByte();
  replyBit = 0;
  return 1;
}

auto MiraclePiano::latch(bool data) -> void {
  auto now = currentClock();

  if(!currentOutBit && data) {
    strobeStartClock = now;
  } else if(currentOutBit && !data) {
    uint64 pulseLength = now - strobeStartClock;
    if(pulseLength >= LongPulseMin) {
      longSendArmed = true;
      shortPollPending = false;
    } else if(pulseLength >= ShortPulseMin && pulseLength <= ShortPulseMax) {
      shortPollPending = true;
    }
    updateInput();
  }

  currentOutBit = data;
}
