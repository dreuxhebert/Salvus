#include "salvus/sim.hpp"
namespace salvus {
void Sim::press(Switch s, bool on, Who who) { panel_.switches_[size_t(s)] = on; Action a; a.time = time_; a.who = who; a.flip = s; a.on = on; a.page = info(s).page; panel_.log_.push_back(a); }
void Sim::run(Check c, Who who) { Action a; a.time = time_; a.who = who; a.what = Action::Tested; a.test = c; a.page = info(c).page; panel_.log_.push_back(a); }
void Sim::acknowledge(Who) { for (Alert& a : panel_.alarms_) a.acknowledged = true; panel_.ringing_ = false; }
void Sim::acknowledge(AlarmId id, Who) { for (Alert& a : panel_.alarms_) if (a.id == id) a.acknowledged = true; }
void Sim::silence(Who) { panel_.ringing_ = false; }
void Sim::look(Page p, Who who) { Action a; a.time = time_; a.who = who; a.what = Action::Looked; a.page = p; panel_.log_.push_back(a); }
}  // namespace salvus
