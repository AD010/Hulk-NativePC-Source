#include "../src/launcher/native_input_map.h"
#include "../src/launcher/native_menu_press_latch.h"
#include "../src/launcher/native_mouse_rearm.h"
#include <array>
#include <utility>
#include <cstdlib>
#include <iostream>
#define CHECK(x) do { if (!(x)) { std::cerr << "FAIL: " #x << " at line " << __LINE__ << "\n"; std::exit(1); } } while (0)
#include <cstdint>
#include <limits>
using namespace hulk::input;
static int16_t be(const std::array<uint8_t,16>& s, int at) {
 return static_cast<int16_t>((s[at]<<8)|s[at+1]);
}
int main() {
 // Default Escape delivers exactly one original Start pulse, including
 // a physical release/repress occurring entirely between guest polls.
 PauseKeyPulse pause;
 CHECK(!pause.Poll(true,true,false)); // inherited hold on focus gain
 CHECK(!pause.Poll(true,false,false));
 CHECK(pause.Poll(true,true,true));
 CHECK(!pause.Poll(true,true,false));
 for(unsigned i=0;i<100u;++i)CHECK(!pause.Poll(true,true,false));
 CHECK(pause.Poll(true,true,true)); // new physical keydown, no sampled release
 CHECK(!pause.Poll(true,false,true)); // neutral between consecutive Start pulses
 CHECK(pause.Poll(true,false,false)); // queued short tap preserved
 CHECK(!pause.Poll(true,false,false));
 pause.Reset(); // original Settings/Exit consumed the key
 CHECK(!pause.Poll(true,true,false));
 CHECK(!pause.Poll(true,false,false));
 CHECK(pause.Poll(true,false,true));
 CHECK(!pause.Poll(false,true,true)); // focus loss or host overlay
 CHECK(!pause.Poll(true,true,false));
 CHECK(!pause.Poll(true,false,false));
 CHECK(pause.Poll(true,true,false)); // physical fallback after neutral
 Frame pause_frame{};
 pause_frame.keys=Enter;
 std::array<uint8_t,16> pause_state{};
 ApplyFrame(pause_frame,pause_state.data());
 CHECK(be(pause_state,4)==0x0010);
 pause_frame.keys=0;
 ApplyFrame(pause_frame,pause_state.data());
 CHECK(be(pause_state,4)==0);
 // Message-only fallback must not duplicate physical Escape between polls.
 PauseKeyPulse message_pause;
 CHECK(message_pause.PollMessages(true,true));
 CHECK(!message_pause.PollMessages(true,true));
 CHECK(message_pause.PollMessages(true,false));
 CHECK(!message_pause.PollMessages(true,false));
 CHECK(!message_pause.PollMessages(false,true));
 CHECK(!message_pause.PollMessages(true,false));
 // A callback may run while the UI owns an earlier snapshot. Neither
 // taking its local pause nor discarding that snapshot may erase the next.
 MenuInputQueue events;
 for(unsigned a=0;a<256;++a) for(unsigned b=0;b<64;++b) for(unsigned p=0;p<2;++p) {
   events.Queue(a,b,p!=0);
   auto first=events.Take();
   CHECK(first.actions==a && first.frontend==b && first.pause==(p!=0));
   events.Queue(0x80000000u,0x20u,true);
   CHECK(first.TakePause()==(p!=0));
   CHECK(!first.TakePause());
   const auto next=events.Take();
   CHECK(next.actions==0x80000000u && next.frontend==0x20u && next.pause);
   const auto empty=events.Take();
   CHECK(!empty.actions && !empty.frontend && !empty.pause);
 }
 events.Queue(Enter,1u,true);
 events.Queue(Up,16u,false);
 auto combined=events.Take();
 CHECK(combined.actions==(Enter|Up) && combined.frontend==17u && combined.pause);
 events.Queue(0xffffffffu,0xffffffffu,true);events.ClearPause();
 combined=events.Take();
 CHECK(combined.actions==0xffffffffu && combined.frontend==0x7fffffffu && !combined.pause);
 events.Queue(Enter,8u,true);events.Clear();
 combined=events.Take();
 CHECK(!combined.actions && !combined.frontend && !combined.pause);
 // Start/Confirm taps survive a poll gap, but only for one poll.
 MenuPressLatch presses;
 CHECK(presses.Take()==0);
 presses.Queue(Enter);
 CHECK(presses.Take()==Enter && presses.Take()==0);
 presses.Queue(Space);
 presses.Queue(Space);
 CHECK(presses.Take()==Space && presses.Take()==0);
 presses.Queue(Enter);
 presses.Queue(Space);
 Frame pending{};
 pending.keys=presses.Take();
 std::array<uint8_t,16> pending_state{};
 ApplyFrame(pending,pending_state.data());
 CHECK(be(pending_state,4)==0x1010);
 pending.keys=Space;
 presses.Queue(Space);
 pending.keys|=presses.Take();
 ApplyFrame(pending,pending_state.data());
 CHECK(be(pending_state,4)==0x1000);
 // All short navigation/back/tab-switch taps use the existing guest ABI.
 constexpr std::array<std::pair<uint32_t,uint32_t>,9> menu_taps{{
   {Up,0x0001u},{Down,0x0002u},{Left,0x0004u},{Right,0x0008u},
   {E,0x2000u},{F,0x2000u},{MouseRight,0x8000u},{Q,0x0100u},{R,0x0200u}}};
 for(const auto& [key,mask]:menu_taps) {
   presses.Queue(key);
   pending.keys=presses.Take();
   ApplyFrame(pending,pending_state.data());
   CHECK(static_cast<uint16_t>(be(pending_state,4))==mask);
   pending.keys=presses.Take();
   ApplyFrame(pending,pending_state.data());
   CHECK(be(pending_state,4)==0);
   presses.Queue(key);presses.Clear();
   CHECK(presses.Take()==0);
 }
 presses.Queue(Enter);
 presses.Clear();
 CHECK(presses.Take()==0);
 // No menu-owned motion or wheel impulse can be queued for gameplay.
 for(unsigned flags=0;flags<8;++flags) {
   const bool capture=(flags&1)!=0,host=(flags&2)!=0,original=(flags&4)!=0;
   CHECK(QueueGameplayPointerMotion(capture,host,original)==(flags==1));
 }
 CHECK(DiscardPointerMotionOnMenuUpdate(true,false));
 CHECK(DiscardPointerMotionOnMenuUpdate(true,true));
 CHECK(DiscardPointerMotionOnMenuUpdate(false,true));
 CHECK(!DiscardPointerMotionOnMenuUpdate(false,false));
 MouseRearm gate;
 CHECK(gate.Accept(MouseLeft,true));
 gate.OnCapture(MouseLeft|MouseRight);
 CHECK(!gate.Accept(MouseLeft,true));
 CHECK(!gate.Accept(MouseRight,true));
 CHECK(gate.Accept(MouseMiddle,true));
 CHECK(!gate.Accept(MouseLeft,false));
 CHECK(gate.Accept(MouseLeft,true));
 CHECK(!gate.Accept(MouseRight,true));
 gate.OnRelease(MouseRight);
 CHECK(gate.Accept(MouseRight,true));
 gate.OnCapture(MouseMiddle);
 CHECK(gate.Accept(MouseLeft,true));
 CHECK(!gate.Accept(MouseMiddle,true));
 gate.OnCapture(0);
 CHECK(gate.Accept(MouseMiddle,true));
 // Menu-owned press remains blocked on return to gameplay, even when
 // capture itself never changed. Other physical buttons remain independent.
 CHECK(!gate.Accept(MouseLeft,true,false));
 CHECK(!gate.Accept(MouseLeft,true,true));
 CHECK(gate.Accept(MouseRight,true,true));
 CHECK(!gate.Accept(MouseLeft,false,false));
 CHECK(gate.Accept(MouseLeft,true,true));
 CHECK(!gate.Accept(MouseMiddle,true,false));
 gate.OnRelease(MouseMiddle);
 CHECK(gate.Accept(MouseMiddle,true,true));
 std::array<uint8_t,16> s{};
 s.fill(0xCC);
 ApplyFrame({}, s.data());
 CHECK(s[0]==0xCC && s[3]==0xCC); // caller's packet stays untouched
 for(int i=4;i<16;i++) CHECK(s[i]==0);
 Frame f{}; f.keys=W|D|Space|MouseLeft|Up|Shift|Ctrl|Enter;
 f.mouse_dx=5; f.mouse_dy=-3; f.sensitivity=4;
 ApplyFrame(f,s.data());
 CHECK(be(s,4)==static_cast<int16_t>(0x5011)); // X+A+Start+Dpad up
 CHECK(s[6]==255 && s[7]==255);
 CHECK(be(s,8)>0 && be(s,10)>0 && be(s,12)>0 && be(s,14)>0);
 f.keys=A|S|Left|Down|MouseRight|Tab;
 f.mouse_dx=-10000; f.mouse_dy=10000;
 ApplyFrame(f,s.data());
 CHECK(be(s,4)==static_cast<int16_t>(0x8026));
 CHECK(be(s,8)<0 && be(s,10)<0 && be(s,12)==-32767 && be(s,14)==-32767);
 // Even a one-count mouse delta must clear the XInput right-stick deadzone.
 Frame tiny{}; tiny.mouse_dx=1; tiny.sensitivity=0.1f;
 ApplyFrame(tiny,s.data()); CHECK(be(s,12)>8689);
 tiny.mouse_dx=-1; ApplyFrame(tiny,s.data()); CHECK(be(s,12)<-8689);
 tiny.mouse_dx=0; ApplyFrame(tiny,s.data()); CHECK(be(s,12)==0);
 f.keys=W|S|A|D;
 ApplyFrame(f,s.data()); CHECK(be(s,8)==0 && be(s,10)==0);
 // A native guest camera consumes mouse deltas directly. The right stick
 // MUST stay neutral while ordinary keyboard buttons still enter XINPUT_STATE.
 f.keys=W|Space|MouseLeft;
 f.mouse_dx=63; f.mouse_dy=-57;
 f.mouse_as_right_stick=false;
 ApplyFrame(f,s.data());
 CHECK(be(s,12)==0 && be(s,14)==0);
 CHECK(be(s,10)>0);
 CHECK((static_cast<uint16_t>(be(s,4)) & 0x5000)==0x5000);
 // Independent sensitivity values must affect only the corresponding axis.
 Frame axes{};
 axes.mouse_dx = 3; axes.mouse_dy = -3;
 axes.sensitivity_x = 1.0f; axes.sensitivity_y = 12.0f;
 ApplyFrame(axes, s.data());
 CHECK(be(s,14) > be(s,12) && be(s,12) > 8689);
 axes.sensitivity_x = 12.0f; axes.sensitivity_y = 1.0f;
 ApplyFrame(axes, s.data());
 CHECK(be(s,12) > be(s,14));
 // Walk speed is genuinely analog, not a binary walk/run toggle.
 Frame move{};
 move.keys = W;
 move.move_stick_strength = MovementStrength(0, 0.36f);
 ApplyFrame(move, s.data());
 const int16_t slow = be(s, 10);
 CHECK(slow > 7849 && slow < 18000); // clears XInput default deadzone
 move.move_stick_strength = MovementStrength(2, 0.36f);
 ApplyFrame(move, s.data());
 const int16_t medium = be(s, 10);
 CHECK(medium > slow && medium < 32767);
 move.move_stick_strength = MovementStrength(4, 0.36f);
 ApplyFrame(move, s.data());
 CHECK(be(s, 10) == 32767);
 move.keys = W|S;
 ApplyFrame(move, s.data());
 CHECK(be(s, 10)==0);
 move.keys = D|A;
 ApplyFrame(move, s.data());
 CHECK(be(s, 8)==0);
 CHECK(MovementStrength(-10, 0.36f)==MovementStrength(0, 0.36f));
 CHECK(MovementStrength(99, 0.36f)==1.0f);
 CHECK(MovementStrength(0, 0.0f)>=0.26f);
 CHECK(MovementStrength(0, 1.0f)<=0.95f);
 // NativePC mouse options keep an independent effective scale for each axis.
 Frame configured{};
 configured.mouse_dx=3; configured.mouse_dy=-3;
 ConfigureMouse(configured,8.0,0.5,2.0,false,false);
 CHECK(configured.sensitivity==8.0f);
 CHECK(configured.sensitivity_x==4.0f);
 CHECK(configured.sensitivity_y==16.0f);
 ApplyFrame(configured,s.data());
 CHECK(be(s,14)>be(s,12) && be(s,12)>8689);
 // Non-finite settings fall back independently; legal values are clamped.
 ConfigureMouse(configured,std::numeric_limits<double>::quiet_NaN(),
                std::numeric_limits<double>::infinity(),100.0,false,false);
 CHECK(configured.sensitivity==4.0f);
 CHECK(configured.sensitivity_x==4.0f);
 CHECK(configured.sensitivity_y==16.0f);
 ConfigureMouse(configured,100.0,0.0,1.0,false,false);
 CHECK(configured.sensitivity==20.0f);
 CHECK(configured.sensitivity_x==5.0f);
 CHECK(configured.sensitivity_y==20.0f);
 // Axis inversion is applied before conversion. Saturating negation avoids
 // signed overflow for the extreme Raw Input accumulator value.
 configured.mouse_dx=3; configured.mouse_dy=-3;
 ConfigureMouse(configured,4.0,1.0,1.0,true,false);
 CHECK(configured.mouse_dx==-3 && configured.mouse_dy==-3);
 configured.mouse_dx=std::numeric_limits<int32_t>::min();
 ConfigureMouse(configured,4.0,1.0,1.0,true,false);
 CHECK(configured.mouse_dx==std::numeric_limits<int32_t>::max());
 // The packet number is owned by the XInput hook, not the pure mapping layer.
 CHECK(s[0]==0xCC && s[3]==0xCC);
 return 0;
}
