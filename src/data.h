/* Fleet data and live demo telemetry. All numbers are made up. */
#pragma once
#include "models.h"

typedef struct {
  const char *id, *name, *callsign, *type, *role, *status;
  const char *sensor_label, *payload_label;
  const char *payload[4];
  float fuel, alt, spd, dist, brg, link;
  DroneShape shape;
} DroneInfo;

typedef struct {
  const char *id, *name, *callsign, *type, *role, *status;
  float slot[3], real_length, fuel, alt, spd;
  const char *loadout[4];
  const char *tail_text;      /* non-NULL: a KAAN airframe */
  DroneShape shape;
} FighterInfo;

#define DRONE_COUNT 8
#define FIGHTER_COUNT 5
extern const DroneInfo DRONES[DRONE_COUNT];
extern const FighterInfo FIGHTERS[FIGHTER_COUNT];

typedef struct {
  float rpm1, rpm2, egt1, egt2, oil1, oil2, ff1, ff2, vib1, vib2;
  float fuel, hyd_a, hyd_b, gun, pitch, roll, alt, spd, hdg, mach, g, aoa;
  float tr_modules, tracks, coolant;
  /* drones */
  float rpm, temp, fuel_pct, link, gimbal_az, gimbal_el;
} Telemetry;

void telemetry_jet(float t, Telemetry *o);
void telemetry_drone(const DroneInfo *d, int index, float t, Telemetry *o);
