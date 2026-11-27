#include "data.h"
#include <math.h>
#include <string.h>

#define W(x_, root_, tip_, span_, sweep_, y_, thick_, dih_) { x_, root_, tip_, span_, sweep_, y_, thick_, dih_ }

const DroneInfo DRONES[DRONE_COUNT] = {
  { "kizilelma", "KIZILELMA", "KZL-1", "UNMANNED FIGHTER", "AIR COMBAT", "ON STATION", "AESA", "WEAPONS",
    { "GÖKDOĞAN x2 (INT)", "BOZDOĞAN x2 (INT)" }, 78, 32000, 520, 4.2f, 35, 98,
    { BODY_JET, 14, 0.95f, POWER_JET, TAIL_TWIN, 1, 1, 0, 0, 0, 0, 0, 0, 0, W(1.5f, 6.2f, 1.1f, 5.0f, 4.6f, -0.1f, 0.1f, 0) } },
  { "anka3", "ANKA-3", "ANK-3", "FLYING WING UCAV", "DEEP STRIKE", "ON STATION", "SAR", "WEAPONS",
    { "SOM-J x2 (INT)" }, 64, 36000, 430, 9.8f, 310, 94,
    { BODY_WING, 9, 1.0f, POWER_JET, TAIL_NONE, 0, 1, 1, 0, 0, 0, 0, 0, 0, W(3.4f, 6.6f, 0.9f, 12, 8.4f, 0, 0.14f, 0) } },
  { "akinci", "AKINCI", "AKN-2", "HALE UCAV", "STRIKE / ISR", "LOITER", "EO/IR", "PAYLOAD",
    { "KUZGUN x2", "MAM-T x2", "TEBER x2" }, 71, 30000, 195, 14.5f, 80, 91,
    { BODY_MALE, 12.2f, 0.75f, POWER_TWIN_PROP, TAIL_V, 0, 0, 0, 6, 0, 0, 0, 0, 0, W(0.9f, 2.2f, 0.9f, 10, 0.9f, 0.35f, 0.13f, 0.05f) } },
  { "tb3", "TB3", "TB3-1", "NAVAL MALE UCAV", "MARITIME STRIKE", "RTB", "EO/IR", "PAYLOAD",
    { "MAM-L x4" }, 22, 18000, 150, 21.0f, 190, 86,
    { BODY_MALE, 8.4f, 0.55f, POWER_PUSHER, TAIL_INV_V, 0, 0, 0, 4, 0, 0, 0, 0, 0, W(0.6f, 1.6f, 0.7f, 7.0f, 0.5f, 0.45f, 0.1f, 0) } },
  { "tb2", "TB2", "TB2-4", "MALE UCAV", "ISR / STRIKE", "ON STATION", "EO/IR", "PAYLOAD",
    { "MAM-L x2", "MAM-C x2" }, 55, 16000, 110, 11.3f, 140, 93,
    { BODY_MALE, 6.5f, 0.42f, POWER_PUSHER, TAIL_INV_V, 0, 0, 0, 4, 0, 0, 0, 0, 0, W(0.35f, 1.1f, 0.55f, 6.0f, 0.2f, 0.36f, 0.08f, 0) } },
  { "aksungur", "AKSUNGUR", "AKS-1", "HALE UAV", "MARITIME PATROL", "LOITER", "SAR/EO", "PAYLOAD",
    { "SONOBUOY POD", "TEBER x2" }, 83, 25000, 170, 26.4f, 260, 89,
    { BODY_MALE, 11.6f, 0.7f, POWER_TWIN_PROP, TAIL_T, 0, 0, 0, 2, 0, 0, 0, 0, 0, W(0.8f, 2.0f, 0.8f, 12, 0.5f, 0.5f, 0.12f, 0) } },
  { "anka", "ANKA", "ANK-S", "MALE UAV", "ISR / RELAY", "RELAY", "EO/IR", "PAYLOAD",
    { "SATCOM RELAY", "MAM-L x2" }, 61, 22000, 140, 17.9f, 225, 97,
    { BODY_MALE, 8.6f, 0.58f, POWER_PUSHER, TAIL_CONV, 0, 0, 0, 2, 0, 0, 0, 0, 0, W(0.7f, 1.5f, 0.6f, 8.6f, 0.3f, 0.42f, 0.1f, 0) } },
  { "simsek", "ŞİMŞEK", "SMK-7", "JET TARGET / DECOY", "DECOY", "STANDBY", "SEEKER", "PAYLOAD",
    { "RCS ENHANCER", "IR FLARE POD" }, 90, 12000, 380, 6.1f, 0, 99,
    { BODY_JET, 4.2f, 0.24f, POWER_JET, TAIL_CONV, 0, 0, 0, 2, 0, 0.7f, 0.9f, 0, 0, W(0.2f, 1.0f, 0.45f, 1.6f, 0.55f, -0.05f, 0.05f, 0) } },
};

#define F16_SHAPE { BODY_JET, 15, 0.82f, POWER_JET, TAIL_CONV, 0, 0, 0, 4, 1, 2.6f, 3.0f, 0.2f, 0.13f, W(1.2f, 5.2f, 1.1f, 4.9f, 4.0f, 0, 0.1f, 0) }
const FighterInfo FIGHTERS[FIGHTER_COUNT] = {
  { "kaan", "KAAN", "KAAN 1", "5TH GEN FIGHTER", "FLIGHT LEAD", "LEAD", { 0, 0, 0 }, 21, 72, 28450, 452,
    { "GÖKDOĞAN x2", "BOZDOĞAN x2", "GUN 180 RD" }, "TC-KAAN", { 0 } },
  { "kaan2", "KAAN", "KAAN 2", "5TH GEN FIGHTER", "WINGMAN", "IN FORMATION", { -34, 4, 40 }, 21, 69, 28600, 452,
    { "GÖKDOĞAN x4", "GUN 180 RD" }, "TC-KAAN 2", { 0 } },
  { "viper1", "F-16C BLK 70", "VIPER 1", "4TH GEN FIGHTER", "ESCORT", "IN FORMATION", { -58, -3, -46 }, 15, 64, 28100, 455,
    { "AIM-120 x4", "AIM-9X x2", "EFT x2" }, 0, F16_SHAPE },
  { "viper2", "F-16C BLK 70", "VIPER 2", "4TH GEN FIGHTER", "ESCORT", "IN FORMATION", { -92, 6, -84 }, 15, 61, 28900, 455,
    { "AIM-120 x2", "AIM-9X x2", "SOM-J x2" }, 0, F16_SHAPE },
  { "hurjet", "HÜRJET", "HÜRJET 1", "LIGHT COMBAT JET", "CAS / TRAINER", "IN FORMATION", { -80, 1, 74 }, 13.6f, 58, 27800, 448,
    { "GÖKDOĞAN x2", "TEBER x2" }, 0,
    { BODY_JET, 13.6f, 0.74f, POWER_JET, TAIL_CONV, 0, 0, 0, 4, 0, 2.4f, 2.9f, 0.24f, 0.17f, W(0.6f, 3.6f, 1.3f, 5.2f, 2.0f, -0.1f, 0.1f, 0) } },
};

static float nz(float t, float f, float a, float p) { return sinf(t * f + p) * a + sinf(t * f * 2.3f + p * 1.7f) * a * 0.4f; }

void telemetry_jet(float t, Telemetry *o) {
  memset(o, 0, sizeof *o);
  o->rpm1 = 88 + nz(t, .7f, .4f, 0); o->rpm2 = 87.3f + nz(t, .6f, .4f, 2);
  o->egt1 = 716 + nz(t, .5f, 3, 0); o->egt2 = 718 + nz(t, .45f, 3, 1);
  o->oil1 = 46 + nz(t, .3f, 1, 0); o->oil2 = 45 + nz(t, .32f, 1, 3);
  o->ff1 = 3120 + nz(t, .4f, 40, 0); o->ff2 = 3080 + nz(t, .38f, 40, 1);
  o->vib1 = .42f + nz(t, 1.1f, .04f, 0); o->vib2 = .47f + nz(t, 1.f, .04f, 2);
  o->fuel = 6450 - fmodf(t * .9f, 400);
  o->hyd_a = 3000 + nz(t, .8f, 8, 0); o->hyd_b = 3020 + nz(t, .7f, 8, 1);
  o->gun = 180;
  o->pitch = 2.4f + nz(t, .22f, 1.2f, 0); o->roll = nz(t, .16f, 6, 1);
  o->alt = 28450 + nz(t, .1f, 60, 0); o->spd = 452 + nz(t, .2f, 4, 0);
  o->hdg = fmodf(312 + nz(t, .05f, 3, 0) + 360, 360);
  o->mach = .78f + nz(t, .2f, .01f, 0); o->g = 1 + nz(t, .5f, .06f, 0); o->aoa = 3.2f + nz(t, .3f, .3f, 0);
  o->tr_modules = 99.2f; o->tracks = 6; o->coolant = 31 + nz(t, .2f, .6f, 0);
}

void telemetry_drone(const DroneInfo *d, int k, float t, Telemetry *o) {
  memset(o, 0, sizeof *o);
  float p = (float)k;
  o->rpm = 92 + nz(t, .6f, 1.2f, p); o->temp = 88 + nz(t, .4f, 2, p);
  o->fuel_pct = d->fuel + nz(t, .05f, .3f, p); o->link = fminf(100, d->link + nz(t, .9f, 1.2f, p));
  o->alt = d->alt + nz(t, .12f, 80, p); o->spd = d->spd + nz(t, .3f, 3, p);
  o->hdg = fmodf(d->brg + 180 + nz(t, .06f, 5, p) + 360, 360);
  o->pitch = 2 + nz(t, .25f, 1, p); o->roll = nz(t, .17f, 5, p);
  o->gimbal_az = nz(t, .15f, 40, p); o->gimbal_el = -20 + nz(t, .2f, 8, p);
  o->mach = o->spd / 660; o->g = 1; o->aoa = o->pitch;
}
