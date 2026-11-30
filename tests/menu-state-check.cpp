#define NOMINMAX
#include <hiro/hiro.hpp>
#include <windows.h>
#include <commctrl.h>
#include <cstdio>
#include <stdexcept>
#include <bsnes/target-bsnes/netplay/menu-state.hpp>

using namespace hiro;

struct Fixture {
  Window window;
  MenuBar menuBar{&window};
  Menu systemMenu{&menuBar};
  MenuItem loadGame{&systemMenu};
  Menu loadRecentGame{&systemMenu};
  MenuItem resetSystem{&systemMenu};
  MenuItem unloadGame{&systemMenu};
  Menu controllerPort1{&systemMenu};
  Menu controllerPort2{&systemMenu};
  Menu expansionPort{&systemMenu};
  Menu netplayMenu{&menuBar};
  MenuItem netplayHost{&netplayMenu};
  MenuItem netplayJoin{&netplayMenu};
  MenuItem netplayLeave{&netplayMenu};
  Menu settingsMenu{&menuBar};
  Menu toolsMenu{&menuBar};
  VerticalLayout layout{&window};
  Viewport viewport{&layout,Size{~0,~0}};
  Fixture() {
    // Model a visible presentation for menu inheritance without ever showing
    // the native test HWND. No ShowWindow/activation/input is requested.
    window.self().mObject::state.visible=true;
    window.setTitle("Hidden menu regression").setGeometry({0,0,640,480});
    systemMenu.setText("System"); netplayMenu.setText("NetPlay");
    settingsMenu.setText("Settings"); toolsMenu.setText("Tools");
    loadGame.setText("Load"); loadRecentGame.setText("Recent");
    resetSystem.setText("Reset"); unloadGame.setText("Unload");
    controllerPort1.setText("Controller 1"); controllerPort2.setText("Controller 2");
    expansionPort.setText("Expansion");netplayHost.setText("Host");
    netplayJoin.setText("Join");netplayLeave.setText("Leave");
  }
};

unsigned windowPositions=0,viewportPositions=0;
LRESULT CALLBACK observe(HWND hwnd,UINT message,WPARAM wparam,LPARAM lparam,UINT_PTR id,DWORD_PTR) {
  if(message==WM_WINDOWPOSCHANGING) (id==1?windowPositions:viewportPositions)++;
  return DefSubclassProc(hwnd,message,wparam,lparam);
}
auto require(bool condition,const char* message) -> void {if(!condition)throw std::runtime_error(message);}
auto enabled(HMENU menu,unsigned position) -> bool {
  auto state=GetMenuState(menu,position,MF_BYPOSITION);
  require(state!=UINT(-1),"Missing native menu item");
  return (state&(MF_DISABLED|MF_GRAYED))==0;
}
auto verify(Fixture& p,bool busy,bool lobby,bool loaded) -> void {
  auto root=GetMenu((HWND)p.window.handle());
  require(root!=nullptr,"Missing native menu");
  auto system=GetSubMenu(root,0);auto netplay=GetSubMenu(root,1);
  require(enabled(netplay,0)==!busy && enabled(netplay,1)==!busy && enabled(netplay,2)==busy,"Wrong host/join/leave state");
  require(enabled(system,0)==(!busy||lobby) && enabled(system,1)==(!busy||lobby),"Wrong lobby load state");
  require(enabled(system,2)==(loaded&&!busy) && enabled(system,3)==(loaded&&(!busy||lobby)),"Wrong reset/unload state");
  require(enabled(system,4)==!busy && enabled(system,5)==!busy && enabled(system,6)==!busy,"Wrong controller state");
  require(enabled(root,0) && enabled(root,2)==!busy && enabled(root,3)==!busy,"Wrong top-level menu state");
}
int main() {
  try {
    Fixture p;
    auto hwnd=(HWND)p.window.handle();auto viewport=(HWND)p.viewport.handle();
    require(!IsWindowVisible(hwnd),"Test window must remain hidden");
    require(SetWindowSubclass(hwnd,observe,1,0) && SetWindowSubclass(viewport,observe,2,0),"Cannot observe own hidden windows");
    unsigned totalPositions=0,totalViewport=0,cases=0;
    for(bool fullscreen:{false,true}) {
      p.window.setFullScreen(fullscreen);
      // Exercise the native fullscreen menu while the test window stays hidden.
      for(auto state:{0,1,2,3,4,5}) {
        bool busy=state==1||state==2||state==3;
        bool lobby=state==1||state==2;
        bool loaded=state==2||state==3||state==4;
        bsnesx::netplay_ui::applyMenuState(p,busy,lobby,loaded);
        verify(p,busy,lobby,loaded);
        auto menu=GetMenu(hwnd);
        RECT before{},after{};GetClientRect(hwnd,&before);
        windowPositions=viewportPositions=0;
        for(unsigned refresh=0;refresh<100;++refresh)
          bsnesx::netplay_ui::applyMenuState(p,busy,lobby,loaded);
        GetClientRect(hwnd,&after);
        require(!IsWindowVisible(hwnd),"Test window became visible");
        require(EqualRect(&before,&after),"Steady UI refresh changed client bounds");
        totalPositions+=windowPositions;totalViewport+=viewportPositions;++cases;
        std::printf("case=%u fullscreen=%u window_layouts=%u viewport_layouts=%u menu_stable=%u\n",cases,fullscreen,windowPositions,viewportPositions,GetMenu(hwnd)==menu);
      }
    }
    RemoveWindowSubclass(viewport,observe,2);RemoveWindowSubclass(hwnd,observe,1);
    std::printf("summary cases=%u steady_window_layouts=%u steady_viewport_layouts=%u visible_windows=0\n",cases,totalPositions,totalViewport);
    return totalPositions||totalViewport?2:0;
  }catch(const std::exception& e){std::fprintf(stderr,"FAIL: %s\n",e.what());return 1;}
}
