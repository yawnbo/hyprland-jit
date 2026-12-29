#include "JitBudget.hpp"
#include <cassert>
#include <iostream>
#include <limits>

using Monitor::CJitBudget;
static int64_t warm(CJitBudget &b, int64_t period) {
  int64_t t = 1000000;
  for (int i = 0; i < 4; i++) {
    b.presented(t);
    assert(!b.wake(t));
    t += period;
  }
  b.presented(t);
  return t;
}

int main() {
  constexpr int64_t P = 16667;
  CJitBudget b;
  assert(b.configure(1, P));
  auto t = warm(b, P);
  const auto wake = b.wake(t + 1000);
  assert(wake == t + P - 5000);
  assert(!b.configure(1, P));
  assert(wake == b.wake(t + 8000));
  assert(!b.wake(wake - 1000));
  assert(b.wake(wake - 1001) == wake);
  assert(!b.wake(t - 100) && !b.wake(t + P) && !b.wake(t + 200 * P));
  b.rendered(wake + 50, wake + 600, wake, t + P);
  b.presented(t += P);
  assert(!b.backoff());
  const auto w = b.wake(t);
  auto before = b.budget();
  b.rendered(w, w + 1000, w, t + P);
  b.presented(t += 2 * P);
  assert(b.budget() > before && b.backoff() == 250);
  auto cycle = [&](int64_t dt) {
    const auto w = b.wake(t + 300);
    assert(w && w + b.budget() == t + P);
    b.rendered(w, w + 1000, w, t + P);
    b.presented(t += dt);
  };
  for (int i = 1; i <= 10; ++i) {
    cycle(P);
    assert(b.backoff() == 250 - 25 * i);
  }
  for (int penalty : {250, 750, 1750, 2750, 3000, 3000}) {
    cycle(P * 2 - 1);
    assert(b.backoff() == penalty);
  }
  cycle(P);
  assert(b.backoff() == 2975);
  cycle(P * 2 + P / 4);
  assert(!b.wake(t) && !b.backoff());
  t = warm(b, P);
  b.presented(t += P * 2);
  assert(!b.wake(t) && !b.backoff());
  t = warm(b, P);
  cycle(3 * P);
  assert(!b.wake(t) && !b.backoff());
  t = warm(b, P);
  b.rendered(t, t + 20000, 0, 0);
  assert(b.budget() > P && !b.wake(t));
  b.presented(0);
  assert(!b.wake(t));
  assert(!CJitBudget::periodFor(0) &&
         !CJitBudget::periodFor(std::numeric_limits<double>::quiet_NaN()));
  assert(CJitBudget::periodFor(59.94) == 16683);
  assert(CJitBudget::periodFor(360) == 2778);
  for (int profile : {-1, 0, 4}) {
    b.configure(profile, P);
    assert(!b.enabled());
  }
  for (int hz : {60, 120, 144, 165, 240, 360}) {
    auto period = CJitBudget::periodFor(hz);
    for (int profile : {1, 2, 3}) {
      b.configure(profile, period);
      assert(!b.wake(t));
      t = warm(b, period);
      for (int i = 0; i < 600; i++) {
        b.rendered(t, t + 500, 0, 0);
        b.presented(t += period);
      }
      auto fire = b.wake(t + 300);
      if (fire)
        assert(fire > t + 1300 && fire + b.budget() == t + period);
      if (hz == 360)
        assert(!fire && !b.enabled());
      if (hz <= 165)
        assert(fire);
      if (hz == 240)
        assert(bool(fire) == (profile >= 2));
    }
  }
  std::cout << "PASS: deadlines, overload, gradual backoff, mode and profile "
               "changes, "
               "refresh gating\n";
}
