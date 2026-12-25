#ifndef SONAR_CONFIG_H
#define SONAR_CONFIG_H
/* Keep the original acquisition baseline. Change one parameter per experiment. */
#ifndef SONAR_THRESHOLD
#define SONAR_THRESHOLD 780
#endif
#ifndef SONAR_GATE_START_US
#define SONAR_GATE_START_US 54
#endif
#ifndef SONAR_GATE_END_US
#define SONAR_GATE_END_US 84
#endif
#if SONAR_THRESHOLD < 0 || SONAR_THRESHOLD > 1023
#error Invalid first-wave threshold
#endif
#if SONAR_GATE_START_US < 0 || SONAR_GATE_END_US <= SONAR_GATE_START_US || SONAR_GATE_END_US > 500
#error Invalid gate
#endif
/* Driver GateLen is uint8_t in 125 ns ticks; avoid silent wrap on wider gates. */
#if (SONAR_GATE_END_US - SONAR_GATE_START_US) * 8 > 255
#error Gate duration exceeds the driver GateLen field
#endif
#define SONAR_FIX_VERSION "26-tof-fix1-20261207"
#endif
