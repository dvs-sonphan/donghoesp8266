// Mè's behaviour: daily routine, weighted clip choice, fan reactions.
// Pure C++ (host-testable); decisions only happen between clips.
#pragma once
#include <stdint.h>

#include "MeAssets.h"

enum MePhase : uint8_t {
  PH_NIGHT,      // 23:00  curled asleep
  PH_WAKEUP,     // 05:00  wakes, stretches
  PH_BREAKFAST,  // 07:00  eats once
  PH_ACTIVE,     // 08:30  plays, watches
  PH_GROOMREST,  // 10:30  grooms, lies down
  PH_NAP,        // 12:00  midday nap (curled)
  PH_EXPLORE,    // 14:00  active again
  PH_DINNER,     // 16:30  eats once
  PH_EVENING,    // 18:00  calm, sitting / lying
  PH_WINDDOWN,   // 21:00  sleepy, lies down
  PH_COUNT
};

struct MeWorld {
  bool timeValid = false;
  uint16_t minuteOfDay = 0;  // local time, 0..1439
  uint16_t dayOfYear = 0;
  // fan (see MePet): speed 0..3, side 'L' / 'R' / 'D' (ceiling), breeze reaching Mè now
  uint8_t fanSpeed = 0;
  char fanSide = 0;
  bool fanOnMe = false;
  bool fanJustOn = false;   // switched on recently and Mè has not reacted yet
  bool hot = false;         // heat index >= 35 °C: Mè prefers lying flat
  bool batteryLow = false;  // sustained low battery: Mè gets sleepy
  // set by the owner from the web page: Mè keeps this pose (POSE_COUNT = no hold)
  uint8_t holdPose = POSE_COUNT;
};

class MeBrain {
 public:
  static const uint32_t RARE_COOLDOWN_MS = 20UL * 60000;
  // litter box: at most LITTER_PER_DAY visits a day, at least LITTER_GAP_MS apart; likelier soon after a meal
  static const uint32_t LITTER_GAP_MS = 150UL * 60000, LITTER_AFTER_MEAL_MS = 40UL * 60000;
  static const uint8_t LITTER_PER_DAY = 4;

  void begin(uint32_t seed, MePose start = POSE_SIT);
  MePose pose() const { return pose_; }

  // Choose the next clip to play from the current pose (index into the clip table, see meClip()),
  // or -1 to stay still. `nowMs` is a monotonic clock.
  int next(const MeWorld& w, uint32_t nowMs);
  // The clip finished (or was skipped while the screen was elsewhere): take its end pose.
  void finished(int clip, uint32_t nowMs, const MeWorld& w);
  // Pause before the next decision.
  uint32_t gapMs(const MeWorld& w);
  // A watch clip for the fan was played (consumes fanJustOn).
  bool reactedToFan() const { return reactedFan_; }
  void clearFanReaction() { reactedFan_ = false; }

  // Next transition clip on the way to `target` (-1: already there / no path).
  int stepToward(MePose target);

  MePhase phase(const MeWorld& w) const;
  MePose desired(const MeWorld& w) const;
  uint32_t rand32();

 private:
  int pickTransition(MePose to);
  float weight(int c, const MeWorld& w, MePhase ph, uint32_t nowMs) const;
  static int phaseStart(int i, uint16_t day);

  uint32_t rng_ = 1;
  MePose pose_ = POSE_SIT;
  int last_[3] = {-1, -1, -1};
  uint32_t lastRare_ = 0;
  bool rareEver_ = false;
  int ateDay_ = -1, atePhase_ = -1;
  bool reactedFan_ = false;
  uint32_t lastLitter_ = 0, ateMs_ = 0;
  bool litterEver_ = false, ateEver_ = false;
  int litterDay_ = -1;
  uint8_t litterCount_ = 0;
};
