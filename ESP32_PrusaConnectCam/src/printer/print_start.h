/**
   @file print_start.h

   @brief Detects when the printer really starts to print. PrusaLink reports PRINTING from the start of the job, also during homing,
          heat soaking, bed levelling and heating. The signal is the nozzle target: a job sets the levelling temperature first and
          then the printing temperature, the first target above all earlier ones. The delays count from the moment when the nozzle
          reaches it. Without this step (other printers and filaments) a nozzle that stays hot is enough, and at the latest
          PRINT_START_MAX_WAIT_MS after the start of the job the print counts as started.
          Based on the detection by Sam Lovick, https://github.com/SamLovick/Prusa-Firmware-ESP32-Cam (1.1.2-xiao-ov5640.50).
          No Arduino functions, the time is a parameter.

   @bug: no known bug
*/
#pragma once

#include <stdint.h>

#include "../../mcu_cfg.h"

class PrintStart {
public:
  struct Actions {
    bool Focus;   ///< focus the camera now
    bool Record;  ///< start the timelapse video now
  };

  /**
     @brief Evaluate one poll of the printer
     @param bool - print is active (PRINTING or PAUSED)
     @param bool - state is PRINTING
     @param int32_t - job id, -1 = unknown
     @param float - nozzle temperature [C]
     @param float - nozzle target [C]
     @param uint32_t - time [ms]
     @return Actions - each action is reported once
  */
  Actions Update(bool i_active, bool i_printing, int32_t i_job, float i_temp, float i_target, uint32_t i_now) {
    Actions ret = { false, false };
    if (false == i_active) {
      SeenIdle = true;
      Active = false;
      return ret;
    }

    if (false == Active) {
      Active = true;
      if ((i_job >= 0) && (i_job == Job)) {
        /* the same job continues, e.g. after the state ATTENTION. The recording was stopped, it goes on without waiting */
        ret.Record = RecordDone;
      } else {
        Job = i_job;
        JobStart = i_now;
        MaxTarget = 0;
        Timing = false;
        FocusDone = false;
        RecordDone = false;
        /* the camera started during a print: there is no temperature step to see, a hot nozzle is enough */
        Heating = (false == SeenIdle) && (i_target >= PRINT_START_MIN_NOZZLE_TEMP);
      }
    } else if (Job < 0) {
      Job = i_job;
    }

    /* the first seconds are skipped: the target can be from the preheating by hand */
    if (((uint32_t)(i_now - JobStart) >= PRINT_START_IGNORE_MS) && (i_target > MaxTarget)) {
      if ((MaxTarget >= PRINT_START_MIN_LEVEL_TEMP) && (false == Heating)) {
        Heating = true;
        Timing = false;
      }
      MaxTarget = i_target;
    }

    const bool hot = (true == i_printing) && (i_target >= PRINT_START_MIN_LEVEL_TEMP) && (i_temp >= (i_target - 5.0f)) &&
                     ((true == Heating) || (i_target >= PRINT_START_MIN_NOZZLE_TEMP));
    if (false == hot) {
      Timing = false;
    } else if (false == Timing) {
      Timing = true;
      HotSince = i_now;
    }
    const uint32_t hot_ms = (true == Timing) ? (uint32_t)(i_now - HotSince) : 0;
    const uint32_t extra = (true == Heating) ? 0 : PRINT_START_NO_STEP_MS;
    const bool waited = ((uint32_t)(i_now - JobStart) >= PRINT_START_MAX_WAIT_MS);

    if ((false == FocusDone) && ((hot_ms >= (extra + PRINT_START_FOCUS_DELAY_MS)) || (true == waited))) {
      FocusDone = true;
      ret.Focus = true;
    }
    if ((false == RecordDone) && ((hot_ms >= (extra + PRINT_START_RECORD_DELAY_MS)) || (true == waited))) {
      RecordDone = true;
      ret.Record = true;
    }
    return ret;
  }

private:
  bool SeenIdle = false;    ///< the printer was seen without a print since the start of the camera
  bool Active = false;
  int32_t Job = -1;
  uint32_t JobStart = 0;
  float MaxTarget = 0;      ///< highest nozzle target of this job
  bool Heating = false;     ///< the target is the printing temperature
  bool Timing = false;      ///< the nozzle is hot since HotSince
  uint32_t HotSince = 0;
  bool FocusDone = false;
  bool RecordDone = false;
};

/* EOF */
