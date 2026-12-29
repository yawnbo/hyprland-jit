#include "JitBudget.hpp"
#include <cassert>
#include <iostream>
#include <string_view>
using Monitor::CJitBudget;
constexpr int64_t P = 16667, reserve = 1840;
struct Run {
  CJitBudget b;
  int64_t t = 1000000, period;
  Run(bool tail, int64_t p = P) : period(p) {
    b.configure(2, p, tail);
    for (int i = 0; i < 5; i++)
      b.presented(t += period);
  }
  void frame(int64_t cost, bool missed, bool probe = false,
             int64_t margin = reserve) {
    auto w = b.wake(t + 300, margin);
    assert(w && w + b.budget(margin) == b.target());
    b.rendered(w + 25, w + cost, w, b.target());
    b.presented(t += period * (missed ? 2 : 1), probe);
  }
};
int main() {
  Run r(true);
  r.frame(3200, true, true);
  assert(!r.b.guard() && !r.b.tailCost());
  r.frame(2700, false);
  assert(!r.b.tailCost());
  r.frame(2700, true);
  assert(r.b.tailCost() == 2700 && r.b.guard() == 125);
  for (int i = 0; i < 126; i++)
    r.frame(1500, false);
  assert(r.b.tailCost() == 2700 && r.b.guard() == 110);
  r.frame(1500, false);
  assert(r.b.tailCost() == 1500);
  for (int i = 127; i < 1000; i++)
    r.frame(1500, false);
  assert(!r.b.guard());
  for (int i = 0; i < 15; i++)
    r.frame(1600, true);
  assert(r.b.guard() == 1250);
  assert(r.b.configure(2, P, false) && !r.b.guard() && !r.b.tailCost());
  Run fast(true, 4167);
  for (int i = 0; i < 300; i++) {
    fast.b.rendered(fast.t, fast.t + 600, 0, 0);
    fast.b.presented(fast.t += fast.period);
  }
  for (int i = 0; i < 2; i++) {
    fast.frame(2600, true, false, 0);
    for (int j = 0; j < 400; j++) {
      fast.b.rendered(fast.t, fast.t + 600, 0, 0);
      fast.b.presented(fast.t += fast.period);
    }
  }
  assert(fast.b.tailCost() == 2083 && fast.b.wake(fast.t + 300));
  std::cout << "PASS: probe exclusion, rolling tail, guard decay/cap, toggle "
               "and overload recovery\n";
}
