#pragma once

namespace bsnesx::netplay_ui {

template<typename Control>
auto setEnabledIfChanged(Control& control, bool enabled) -> void {
  // Windows menu setters rebuild the native menu bar and window layout.
  // A periodic room-status refresh must not repeat that work for equal state.
  if(control.enabled() != enabled) control.setEnabled(enabled);
}

template<typename Presentation>
auto applyMenuState(Presentation& presentation, bool busy, bool lobby, bool loaded) -> void {
  setEnabledIfChanged(presentation.netplayHost, !busy);
  setEnabledIfChanged(presentation.netplayJoin, !busy);
  setEnabledIfChanged(presentation.netplayLeave, busy);
  setEnabledIfChanged(presentation.systemMenu, true);
  setEnabledIfChanged(presentation.loadGame, !busy || lobby);
  setEnabledIfChanged(presentation.loadRecentGame, !busy || lobby);
  setEnabledIfChanged(presentation.unloadGame, loaded && (!busy || lobby));
  setEnabledIfChanged(presentation.resetSystem, loaded && !busy);
  setEnabledIfChanged(presentation.controllerPort1, !busy);
  setEnabledIfChanged(presentation.controllerPort2, !busy);
  setEnabledIfChanged(presentation.expansionPort, !busy);
  setEnabledIfChanged(presentation.settingsMenu, !busy);
  setEnabledIfChanged(presentation.toolsMenu, !busy);
}

}
