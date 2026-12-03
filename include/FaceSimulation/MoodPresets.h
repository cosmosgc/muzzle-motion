#pragma once
#include "MoodTypes.h"
#include "Moods/Happy.h"
#include "Moods/Neutral.h"
#include "Moods/Angry.h"
#include "Moods/Sad.h"
#include "Moods/Sleepy.h"
#include "Moods/Surprised.h"
#include "Moods/Wink.h"
#include "Moods/Heart.h"

namespace facefx { namespace mooddata {
inline const float* poseFor(Mood mood) {
  switch (mood) {
    case Happy: return HappyPose;
    case Neutral: return NeutralPose;
    case Angry: return AngryPose;
    case Sad: return SadPose;
    case Sleepy: return SleepyPose;
    case Surprised: return SurprisedPose;
    case Wink: return WinkPose;
    case Heart: return HeartPose;
    default: return NeutralPose;
  }
}
}}
