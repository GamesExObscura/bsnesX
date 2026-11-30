#pragma once
#include "netplay.hpp"

struct NetplayWindow : hiro::Window {
  auto create() -> void;
  auto show(bool host) -> void;
  auto update() -> void;
  bool hosting = true;
  hiro::VerticalLayout layout{this};
  hiro::Label instructions{&layout, hiro::Size{~0, 0}};
  hiro::HorizontalLayout addressRow{&layout, hiro::Size{~0, 0}};
    hiro::Label addressLabel{&addressRow, hiro::Size{100, 0}};
    hiro::LineEdit address{&addressRow, hiro::Size{~0, 0}};
  hiro::HorizontalLayout portRow{&layout, hiro::Size{~0, 0}};
    hiro::Label portLabel{&portRow, hiro::Size{100, 0}};
    hiro::LineEdit port{&portRow, hiro::Size{~0, 0}};
  hiro::HorizontalLayout nameRow{&layout, hiro::Size{~0, 0}};
    hiro::Label nameLabel{&nameRow, hiro::Size{100, 0}};
    hiro::LineEdit nickname{&nameRow, hiro::Size{~0, 0}};
  hiro::HorizontalLayout passRow{&layout, hiro::Size{~0, 0}};
    hiro::Label passLabel{&passRow, hiro::Size{100, 0}};
    hiro::LineEdit passphrase{&passRow, hiro::Size{~0, 0}};
  hiro::HorizontalLayout delayRow{&layout, hiro::Size{~0, 0}};
    hiro::Label delayLabel{&delayRow, hiro::Size{100, 0}};
    hiro::LineEdit delay{&delayRow, hiro::Size{~0, 0}};
  hiro::Label addresses{&layout, hiro::Size{~0, 0}};
  hiro::Label status{&layout, hiro::Size{~0, 48}};
  hiro::HorizontalLayout actions{&layout, hiro::Size{~0, 0}};
    hiro::Button generate{&actions, hiro::Size{0, 0}};
    hiro::Button start{&actions, hiro::Size{0, 0}};
    hiro::Button startGame{&actions, hiro::Size{0, 0}};
    hiro::Button leave{&actions, hiro::Size{0, 0}};
    hiro::Button closeButton{&actions, hiro::Size{0, 0}};
};
extern NetplayWindow netplayWindow;
