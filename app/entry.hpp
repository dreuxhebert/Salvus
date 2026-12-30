// Numbers typed into the flight computer, digit by digit, with the keypad on a display or the
// keyboard. No graphics, so that the tests can type too.
#pragma once
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include "salvus/sim.hpp"

namespace salvus {

class Entry {
public:
    enum Field { Start, Ahead, Up, Right, Reading, None };       // the first four are the burn

    Field field() const { return field_; }
    bool typing() const { return field_ != None; }
    Read reading() const { return read_; }
    void begin(Field f, Read r = Read::Altitude) { field_ = f; read_ = r; if (f == Reading) typed_[Reading].clear(); fresh_ = true; }
    void leave() { field_ = None; }
    void reset() { *this = Entry{}; }

    // 0 to 9, '.', '-', '<' takes the last one back, 'C' clears
    void key(char k) {
        if (!typing()) return;
        std::string& s = typed_[size_t(field_)];
        if (fresh_ && k != '<') s.clear();                       // a new number replaces the old one
        fresh_ = false;
        if (k == 'C') s.clear();
        else if (k == '<') { if (!s.empty()) s.pop_back(); }
        else if (k >= '0' && k <= '9') { if (s.size() < (field_ == Start ? 6u : 8u)) s += k; }
        else if (field_ == Start) return;
        else if (k == '.' && s.find('.') == std::string::npos) s += k;
        else if (k == '-' && s.empty()) s += k;
    }
    // On to the next line of the burn. After the last one nothing is being typed
    void next() { if (field_ < Right) begin(Field(field_ + 1)); else leave(); }

    const std::string& typed(Field f) const { return typed_[size_t(f)]; }
    bool filled(Field f) const { return typed_[size_t(f)].find_first_of("0123456789") != std::string::npos; }
    double value(Field f) const {
        const std::string& s = typed_[size_t(f)];
        if (f != Start) return std::atof(s.c_str());
        const int n = std::atoi(s.c_str());                      // 10640 is 1:06:40
        return n / 10000 * 3600 + n / 100 % 100 * 60 + n % 100;
    }
    std::string shown(Field f) const {
        if (f != Start) return typed_[size_t(f)];
        if (typed_[Start].empty()) return "";
        const int n = std::atoi(typed_[Start].c_str());
        char b[24];
        std::snprintf(b, sizeof b, "%02d:%02d:%02d", n / 10000, n / 100 % 100, n % 100);
        return b;
    }
    bool complete() const { return filled(Start) && filled(Ahead) && filled(Up) && filled(Right); }
    // The clock on board starts at liftoff
    double start(const Sim& sim) const { return value(Start) + sim.time() - sim.clock(sim.time()); }
    Vec3 speed() const { return {value(Ahead), value(Up), value(Right)}; }

private:
    Field field_ = None;
    Read read_ = Read::Altitude;
    bool fresh_ = false;
    std::array<std::string, 5> typed_;
};

}  // namespace salvus
