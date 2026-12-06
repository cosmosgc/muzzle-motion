#pragma once
#include <stdint.h>

namespace facefx {
struct MoodCycleSettings {
  bool enabled = false, avoidRepeat = true;
  uint16_t minSeconds = 15, maxSeconds = 45;
  uint8_t weights[8] = {35,30,4,3,10,5,10,3};
  bool valid() const {
    if (minSeconds < 5 || maxSeconds > 3600 || minSeconds > maxSeconds) return false;
    int total = 0;
    for (int i=0;i<8;++i) {
      if (weights[i]>100) return false;
      total += weights[i];
    }
    return total > 0;
  }
};
// Wall-clock countdown, independent of animation speed. Caller supplies elapsed
// unsigned milliseconds (wrap-safe) and pauses it while a tool/reaction is active.
class MoodCycle {
  uint32_t rng = 1, remaining = 0;
  uint32_t random() {
    rng ^= rng<<13; rng ^= rng>>17; rng ^= rng<<5;
    return rng;
  }
 public:
  void seed(uint32_t value) { rng=value?value:1; }
  void restart(const MoodCycleSettings& s) {
    remaining = s.valid() ?
      (s.minSeconds + random() % (s.maxSeconds-s.minSeconds+1)) * 1000u : 0;
  }
  uint32_t remainingMs() const { return remaining; }
  // roll is injectable so exact weighting can be exhaustively tested.
  static int choose(const MoodCycleSettings& s,int current,uint32_t roll) {
    int total=0, alternatives=0;
    for(int i=0;i<8;++i) {
      total+=s.weights[i];
      if(i!=current)alternatives+=s.weights[i];
    }
    bool exclude=s.avoidRepeat && alternatives>0;
    if(exclude)total=alternatives;
    if(!total)return current;
    int ticket=roll%total;
    for(int i=0;i<8;++i) {
      if(exclude&&i==current)continue;
      if(ticket<s.weights[i])return i;
      ticket-=s.weights[i];
    }
    return current;
  }
  int advance(uint32_t elapsed,const MoodCycleSettings& s,int current,bool paused) {
    if(!s.enabled||paused)return -1;
    if(!remaining)restart(s);
    if(elapsed<remaining){remaining-=elapsed;return -1;}
    int next=choose(s,current,random());
    restart(s); // a long stall never causes a catch-up burst
    return next;
  }
};
}
