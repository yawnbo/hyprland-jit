#include "JitBudget.hpp"
#include "JitCalibration.hpp"
#include <cassert>
#include <fstream>
#include <iostream>
using namespace Monitor;
constexpr int64_t period = 16667;
static SJitSample sample(int64_t lead, bool missed, int64_t cost = 850,
                         int64_t target = 100000) {
  SJitSample s;
  s.period = period;
  s.target = target;
  s.planned = s.target - lead - cost;
  s.start = s.planned + 25;
  s.cpuEnd = s.commitEnd = s.start + 300;
  s.attempts = 1;
  s.finish(s.target - lead, s.target + (missed ? period : 0));
  return s;
}
static void cacheTest() {
  char tmp[] = "/tmp/hypr-jit-cache-XXXXXX";
  assert(mkdtemp(tmp));
  assert(setenv("XDG_CACHE_HOME", tmp, 1) == 0);
  auto init = [](CJitCalibration &x) {
    x.configure(period, 2560, 1440, "eDP-1", "panel A");
  };
  CJitCalibration a;
  init(a);
  assert(!a.locked());
  a.observe(sample(1700, false), false);
  a.observe(sample(1650, true), true);
  assert(a.locked());
  auto save = a.cacheWriter();
  a.configure(period, 1920, 1080, "DP-1", "panel B");
  save();
  CJitCalibration b;
  init(b);
  assert(b.locked() && b.reserve() == 1950 &&
         b.describe().find("cached") != std::string::npos);
  for (int i = 0; i < 120; i++)
    b.observe(sample(3000, false), false);
  assert(!b.probeBudget(10000000));
  b.configure(period, 2560, 1440, "eDP-1", "panel B");
  assert(!b.locked());
  b.configure(period, 2560, 1440, "DP-2", "panel A");
  assert(!b.locked());
  b.configure(period, 1920, 1080, "eDP-1", "panel A");
  assert(!b.locked());
  b.configure(8333, 2560, 1440, "eDP-1", "panel A");
  assert(!b.locked());
  auto path = SJitCache::forMode("eDP-1", "panel A", 2560, 1440, period).file;
  for (auto bad : {"bad", "1650 1700 extra", "0 1", "3000 1000", "1000 2000",
                   "9000 9001"}) {
    std::ofstream(path) << bad;
    CJitCalibration c;
    init(c);
    assert(!c.locked() && !c.reserve());
  }
  save();
  CJitCalibration d;
  init(d);
  assert(d.locked());
  std::filesystem::remove_all(tmp);
  std::cout << "PASS: cache roundtrip, mode isolation, invalid entries\n";
}
static void limitsTest() {
  CJitCalibration slow;
  slow.configure(period, 2560, 1440);
  slow.observe(sample(3000, false), false);
  slow.observe(sample(1200, true), true);
  for (int i = 0; i < 6; ++i)
    slow.observe(sample(3000, false, 850, 200000 + i * period), false);
  assert(slow.probeBudget(6000000) && !slow.probeBudget(6100000));
  slow.observe(sample(1210, false, 850, 6200000), false);
  assert(!slow.locked() && slow.describe().contains("limited"));
  CJitCalibration noisy;
  noisy.configure(period, 2560, 1440);
  for (int i = 0; i < 20; ++i) {
    auto now = 1000000 + i * 280000;
    for (int j = 0; j < 6; ++j)
      noisy.observe(sample(3000, false, 850, now - (6 - j) * period), false);
    assert(noisy.probeBudget(now));
    auto invalid = sample(1600, false, 850, now + period);
    invalid.ready = 0;
    noisy.observe(invalid, true);
  }
  assert(!noisy.locked() && noisy.describe().contains("limited") &&
         noisy.describe().contains("probes=20 "));
  CJitBudget b;
  b.configure(2, period);
  int64_t t = 1000000;
  for (int i = 0; i < 5; ++i)
    b.presented(t += period);
  for (bool probe : {true, false}) {
    const auto wake = b.wake(t + 300);
    assert(wake);
    b.rendered(wake + 25, wake + 850, wake, b.target());
    b.presented(t += period * 2, probe);
    assert(b.backoff() == (probe ? 0 : 250));
  }
  std::cout << "PASS: six-second timeout, 20 invalid probes, isolated probe "
               "backoff\n";
}
int main() {
  limitsTest();
  cacheTest();
  CJitCalibration c;
  assert(c.configure(period, 2560, 1440));
  for (int i = 0; i < 6; i++)
    c.observe(sample(3000, false), false);
  assert(c.probeBudget(400000) == 2350);
  c.observe(sample(1550, true), true);
  assert(c.reserve() == 1800 && !c.probeBudget(400000));
  for (int i = 0; i < 6; i++)
    c.observe(sample(3000, false), false);
  assert(c.probeBudget(400000) == 3125);
  assert(!c.probeBudget(366666));
  c.observe(sample(1600, false, 850, 400000), true);
  assert(c.reserve() == 1850 && !c.probeBudget(400000));
  assert(!c.configure(period, 2560, 1440) && c.reserve() == 1850);
  assert(c.configure(period, 1920, 1080) && !c.reserve());
  for (int i = 0; i < 10; i++) {
    auto s = sample(1700, false);
    s.ready = 0;
    c.observe(s, false);
    s = sample(1700, false);
    s.attempts = 2;
    c.observe(s, false);
    s = sample(1700, false);
    s.presented += 2 * period;
    c.observe(s, false);
    s = sample(1700, false);
    s.planned = 0;
    c.observe(s, false);
  }
  assert(!c.probeBudget(400000) && !c.reserve());
  for (int i = 0; i < 6; i++)
    c.observe(sample(3000, false, i % 2 ? 850 : 1900), false);
  assert(!c.probeBudget(400000));
  // One isolated outlier need not stall a cold search; overload still must.
  for (int high : {1900, 6000}) {
    c.pause();
    for (int i = 0; i < 6; ++i)
      c.observe(sample(3000, false, i == 1 ? high : 850), false);
    assert(bool(c.probeBudget(400000)) == (high == 1900));
  }
  c.pause();
  for (int i = 0; i < 10; i++) {
    for (int n = 0; n < 6; n++)
      c.observe(sample(3000, false), false);
    assert(c.probeBudget(400000 + i * 300000));
    c.observe(sample(1200, true, 850, 410000 + i * 300000), true);
  }
  for (int n = 0; n < 8; n++)
    c.observe(sample(3000, false), false);
  assert(!c.probeBudget(400000) && c.reserve() == 3250 &&
         c.describe().find("limited") != std::string::npos);
  assert(c.configure(0, 1920, 1080));
  for (int i = 0; i < 20; i++)
    c.observe(sample(3000, false), false);
  assert(!c.probeBudget(400000) && !c.reserve());
  for (int threshold : {500, 1000, 1700, 2200, 2600}) {
    CJitCalibration panel;
    panel.configure(period, 2560, 1440);
    CJitBudget b;
    b.configure(2, period);
    int64_t t = 1000000;
    for (int i = 0; i < 5; i++)
      b.presented(t += period);
    int probes = 0, misses = 0;
    int64_t prev = 0;
    for (int i = 1; i <= 420; i++) {
      const auto wake = b.wake(t + 300, panel.reserve());
      assert(wake);
      const auto test = panel.probeBudget(t + 300);
      const auto planned = test ? b.target() - test : wake;
      int64_t cost = 850 + (i % 5 - 2) * 17;
      auto lead = b.target() - planned - cost;
      bool late = lead < threshold;
      auto s = sample(lead, late, cost, b.target());
      if (test) {
        assert(t + 300 - prev >= 250000);
        prev = s.presented;
        ++probes;
        misses += late;
      }
      panel.observe(s, test != 0);
      b.rendered(planned + 25, planned + cost, planned, b.target());
      t += (late ? 2 : 1) * period;
      b.presented(t, test != 0);
      if (i > 390)
        assert(!late);
    }
    assert(probes > 0 && probes <= 20 && misses <= 10);
    assert(panel.reserve() >= threshold + 250 &&
           panel.reserve() <= threshold + 450);
  }
}
