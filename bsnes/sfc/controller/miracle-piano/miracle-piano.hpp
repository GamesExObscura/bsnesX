struct MiraclePiano : Controller {
  MiraclePiano(uint port);

  auto data() -> uint2 override;
  auto latch(bool data) -> void override;

private:
  auto rawClock() const -> uint32;
  auto currentClock() -> uint64;
  auto queueByte(uint8 value) -> void;
  auto queueBytes(const uint8* values, uint size) -> void;
  auto peekByte() const -> uint8;
  auto popByte() -> void;
  auto queueVersionResponse() -> void;
  auto queueMemoryTestResponse() -> void;
  auto queueButtonEvent(uint index, bool pressed) -> void;
  auto queueNoteEvent(uint8 note, uint8 velocity, bool pressed) -> void;
  auto queueSustainEvent(bool pressed) -> void;
  auto resetParser() -> void;
  auto handleSysex() -> void;
  auto processIncomingByte(uint8 value) -> void;
  auto updateInput() -> void;

  static constexpr uint ShortPulseMin = 64;
  static constexpr uint ShortPulseMax = 320;
  static constexpr uint LongPulseMin = 384;

  Emulator::MiraclePianoState state;
  Emulator::MiraclePianoState previousState;
  uint8 queue[512] = {};
  uint queueHead = 0;
  uint queueSize = 0;

  bool currentOutBit = false;
  uint32 lastRawClock = 0;
  uint64 clockEpoch = 0;
  uint64 strobeStartClock = 0;
  bool shortPollPending = false;
  bool longSendArmed = false;
  bool captureActive = false;
  uint8 captureByte = 0;
  uint captureBits = 0;

  bool replyActive = false;
  uint8 replyByte = 0;
  uint replyBit = 0;

  bool sysexActive = false;
  uint8 sysexBuffer[16] = {};
  uint sysexLength = 0;
  bool bootstrapIdentityPending = true;
};
