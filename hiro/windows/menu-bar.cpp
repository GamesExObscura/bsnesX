#if defined(Hiro_MenuBar)

namespace hiro {

auto pMenuBar::construct() -> void {
  _update();
}

auto pMenuBar::destruct() -> void {
  if(hmenu) { DestroyMenu(hmenu); hmenu = nullptr; }
  if(auto parent = _parent()) {
    SetMenu(parent->hwnd, nullptr);
  }
}

auto pMenuBar::append(sMenu) -> void {
  _update();
}

auto pMenuBar::remove(sMenu) -> void {
  _update();
}

auto pMenuBar::setEnabled(bool enabled) -> void {
  _update();
}

auto pMenuBar::setFont(const Font& font) -> void {
  //unsupported
}

auto pMenuBar::setVisible(bool visible) -> void {
  if(auto parent = _parent()) {
    RECT bounds;
    GetWindowRect(parent->hwnd, &bounds);
    SetMenu(parent->hwnd, visible ? hmenu : nullptr);
    if(parent->state().fullScreen) {
      // Keep the monitor-sized outer frame fixed while the menu changes client height.
      SetWindowPos(parent->hwnd, nullptr, bounds.left, bounds.top,
        bounds.right - bounds.left, bounds.bottom - bounds.top,
        SWP_NOACTIVATE | SWP_NOZORDER | SWP_FRAMECHANGED);
    } else {
      parent->setGeometry(parent->state().geometry);
    }
    DrawMenuBar(parent->hwnd);
  }
}

auto pMenuBar::_parent() -> maybe<pWindow&> {
  if(auto parent = self().parentWindow(true)) {
    if(auto self = parent->self()) return *self;
  }
  return nothing;
}

auto pMenuBar::_update() -> void {
  if(hmenu) DestroyMenu(hmenu);
  hmenu = CreateMenu();

  MENUINFO mi{sizeof(MENUINFO)};
  mi.fMask = MIM_STYLE;
  mi.dwStyle = MNS_NOTIFYBYPOS;  //| MNS_MODELESS;
  SetMenuInfo(hmenu, &mi);

  unsigned position = 0;

  #if defined(Hiro_Menu)
  for(auto& menu : state().menus) {
    unsigned enabled = menu->enabled() ? 0 : MF_GRAYED;

    MENUITEMINFO mii{sizeof(MENUITEMINFO)};
    mii.fMask = MIIM_DATA;
    mii.dwItemData = (ULONG_PTR)menu.data();

    if(menu->visible()) {
      if(auto self = menu->self()) {
        self->_update();
        AppendMenu(hmenu, MF_STRING | MF_POPUP | enabled, (UINT_PTR)self->hmenu, utf16_t(menu->text()));
        SetMenuItemInfo(hmenu, position++, true, &mii);
      }
    }
  }
  #endif

  if(auto parent = _parent()) {
    SetMenu(parent->hwnd, self().visible(true) ? hmenu : nullptr);
    parent->setGeometry(parent->state().geometry);
  }
}

}

#endif
