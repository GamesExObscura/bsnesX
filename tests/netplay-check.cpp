#include "../bsnes/target-bsnes/netplay/netplay.hpp"
#include <array>
#include <chrono>
#include <iostream>
#include <map>
#include <stdexcept>
#include <thread>
using namespace bsnesx::net;
using namespace std::chrono_literals;
std::string testAddress="127.0.0.1";
void require(bool ok,const char* reason){if(!ok)throw std::runtime_error(reason);}
template<class F> void wait_for(F ready,int milliseconds=10000){auto end=std::chrono::steady_clock::now()+std::chrono::milliseconds(milliseconds);while(!ready()){if(std::chrono::steady_clock::now()>end)throw std::runtime_error("timeout");std::this_thread::sleep_for(1ms);}}
Hooks hooks(uint64_t rom,std::vector<uint8_t>& state,bool refuse=false){Hooks h;h.rom_fingerprint=[rom]{return rom;};h.capture_state=[&state]{return state;};h.restore_state=[&state,refuse](const auto& blob,std::string& error){if(refuse){error="test refusal";return false;}state=blob;return true;};return h;}
void play(Session& host,Session& guest,int port,bool latency){
  std::vector<uint8_t> state(65536,0xa5),guestState{0};std::string error;
  host.set_delay(4);guest.set_delay(11);
  host.set_simulated_latency(latency?40:0,latency?20:0);guest.set_simulated_latency(latency?40:0,latency?20:0);
  require(host.host(port,"Host","private-room-test",hooks(42,state),error),error.c_str());
  require(guest.join(testAddress,port,"Guest","private-room-test",hooks(42,guestState),error),error.c_str());
  std::map<uint32_t,std::array<uint16_t,2>> a,b;
  const uint32_t frames=latency?360:1500;
  auto end=std::chrono::steady_clock::now()+40s;
  while(a.size()<frames||b.size()<frames){
    require(host.status()!=Status::failed && guest.status()!=Status::failed,"session failed");
    if(std::chrono::steady_clock::now()>end)throw std::runtime_error("exchange timeout: "+host.message()+" / "+guest.message());
    uint16_t first=0,second=0;
    if(a.size()<frames){auto f=host.frame();if(host.exchange((uint16_t)(f^0x55aa),first,second))a[f]={first,second};}
    if(b.size()<frames){auto f=guest.frame();if(guest.exchange((uint16_t)(f^0xaa55),first,second))b[f]={first,second};}
    std::this_thread::sleep_for(1ms);
  }
  require(state==guestState,"starting state differs");require(host.delay()==4&&guest.delay()==4,"host delay not adopted");require(a==b,"controller streams differ");
  for(auto& [frame,inputs]:a){if(frame<4)require(inputs==std::array<uint16_t,2>{0,0},"delay startup");else require(inputs==std::array<uint16_t,2>{(uint16_t)((frame-4)^0x55aa),(uint16_t)((frame-4)^0xaa55)},"input dropped or duplicated");}
  host.report_state_hash(300,0x1234);guest.report_state_hash(300,0x1234);
  host.report_state_hash(600,0x5678);guest.report_state_hash(600,0xdead);
  // The production adapter closes the first endpoint detecting a mismatch.
  // If its local hash arrives after the peer's, report_state_hash detects the
  // mismatch before sending another hash; the peer then sees a disconnect.
  wait_for([&]{return host.desynced()||guest.desynced();});
  if(host.desynced()){host.close();wait_for([&]{return !guest.active();});guest.close();}
  else {guest.close();wait_for([&]{return !host.active();});host.close();}
  std::cout<<"PASS "<<frames<<" frames "<<(latency?"with 40-60 ms each way":"without artificial latency")<<", exact inputs, host delay, state transfer, desync detection and peer disconnect\n";
}
void lobby(){
  Session host,guest;std::string error;
  std::vector<uint8_t> state(65536,0x6b),guestState{0};
  host.set_lobby_mode(true);guest.set_lobby_mode(true);
  require(host.host(47307,"Player 1","private-room-test",hooks(0,state),error),"host lobby");
  require(guest.join(testAddress,47307,"Player 2","private-room-test",hooks(0,guestState),error),"join lobby");
  wait_for([&]{return host.status()==Status::lobby&&guest.status()==Status::lobby;});
  require(host.peer().nickname=="Player 2"&&guest.peer().nickname=="Player 1","generic nicknames");
  require(!host.can_start_game()&&!host.start_game(error),"empty lobby started");
  std::this_thread::sleep_for(17s);
  require(host.status()==Status::lobby&&guest.status()==Status::lobby,"idle lobby disconnected");
  require(host.frame()==0&&guest.frame()==0&&guestState==std::vector<uint8_t>{0},"frames/state transferred before start");
  host.publish_game(42,true);guest.publish_game(43,true);
  std::this_thread::sleep_for(200ms);
  require(!host.can_start_game()&&!host.start_game(error),"mismatched lobby started");
  guest.publish_game(42,true);
  wait_for([&]{return host.can_start_game();});
  require(host.start_game(error),error.c_str());
  std::map<uint32_t,std::array<uint16_t,2>> a,b;
  auto end=std::chrono::steady_clock::now()+10s;
  while(a.size()<600||b.size()<600){
    require(std::chrono::steady_clock::now()<end,"lobby gameplay timeout");
    uint16_t first=0,second=0;
    if(a.size()<600){auto frame=host.frame();if(host.exchange(frame^0x66,first,second))a[frame]={first,second};}
    if(b.size()<600){auto frame=guest.frame();if(guest.exchange(frame^0x99,first,second))b[frame]={first,second};}
    std::this_thread::sleep_for(1ms);
  }
  require(a==b&&state==guestState,"lobby input/state mismatch");
  host.close();wait_for([&]{return !guest.active();});guest.close();
  std::cout<<"PASS IP lobby before game, 17 second idle, mismatch refusal, later start, 600 matching frames, generic names and host close\n";
  require(host.host(47307,"Player 1","private-room-test",hooks(0,state),error),"lobby reopen");
  require(guest.join(testAddress,47307,"Player 2","private-room-test",hooks(0,guestState),error),"lobby rejoin");
  wait_for([&]{return host.status()==Status::lobby&&guest.status()==Status::lobby;});
  guest.close();wait_for([&]{return !host.active();});host.close();
  std::cout<<"PASS lobby reopens on same port and guest leave disconnects host\n";
}
int main(int argc,char** argv){try{
  std::cout<<std::unitbuf;
  if(argc>1)testAddress=argv[1];
  std::cout<<"Background transport address: "<<testAddress<<'\n';
  Session host,guest;play(host,guest,47301,false);play(host,guest,47302,true);play(host,guest,47303,false);
  for(bool wrongPass:{true,false}){
    std::vector<uint8_t> a{1,2,3},b{4};std::string error;
    require(host.host(47304,"Host","correct",hooks(42,a),error),"host rejection test");
    require(guest.join(testAddress,47304,"Guest",wrongPass?"incorrect":"correct",hooks(wrongPass?42:43,b),error),"join rejection test");
    wait_for([&]{return host.status()==Status::failed&&guest.status()==Status::failed;});
    require(b==std::vector<uint8_t>{4},"rejected client received state");guest.close();host.close();
    std::cout<<"PASS "<<(wrongPass?"wrong passphrase":"mismatched game")<<" rejected before state transfer\n";
  }
  std::vector<uint8_t>a{1};std::string error;require(!host.host(47305,"Host","",hooks(42,a),error),"empty passphrase accepted");
  require(host.host(47305,"Host","correct",hooks(42,a),error),"listen cancel");auto start=std::chrono::steady_clock::now();host.close();require(std::chrono::steady_clock::now()-start<2s,"listen cancellation hangs");
  require(guest.join("127.0.0.1",47306,"Guest","correct",hooks(42,a),error),"join refused-port init");wait_for([&]{return guest.status()==Status::failed;});guest.close();
  std::cout<<"PASS reused session reconnects, empty passphrase refusal, waiting-host cancellation and refused connection\n";
  lobby();return 0;
}catch(const std::exception&e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
