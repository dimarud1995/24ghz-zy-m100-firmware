/* All tunables in one place (README §4.5). Items tagged Ux are placeholders until phase 1/2
 * answers that unknown (README §5). */
#ifndef CONFIG_H
#define CONFIG_H

/* ---------------- Identity (U1) ---------------- */
/* Reply to Tuya cmd 0x01. Copied from the stock dump (backup/stock_flash_20261129-194737.bin). */
#define TUYA_PRODUCT_INFO_JSON      "{\"p\":\"ijxvkhd0\",\"v\":\"1.1.24\"}"
/* Reply to Tuya cmd 0x0B: (major<<6)|((minor&3)<<4)|(patch&0xF) of 1.1.24 = 0x58, as stock. */
#define TUYA_MCU_VERSION_BYTE       0x58
#define TUYA_PROTO_VERSION          0x02

/* ---------------- Datapoint ids (stock Z2M converter, README §3.3) ---------------- */
#define DP_ILLUM_THR_MAX            102
#define DP_ILLUM_THR_MIN            103
#define DP_ILLUMINANCE              104
#define DP_STATE                    105
#define DP_MOTION_SENS              106
#define DP_MAX_RANGE                107
#define DP_DISTANCE                 109
#define DP_PRESENCE_TIMEOUT         110
#define DP_PRESENCE_SENS            111
#define DP_PRESENCE                 112

/* ---------------- Datapoint types we send (U3) ----------------
 * Z2M `trueFalse1` tests `v === 1` on a number: a bool DP decodes to `true` and never matches,
 * so presence must go out as enum (or value). Types below match the stock DP table at 0x08005ED0.
 * Stock also registers DP 1, 2 (bool), 7, 8 (value), 101, 108 (enum); Z2M ignores them, we skip. */
#define DP_TYPE_PRESENCE            TUYA_TYPE_ENUM
#define DP_TYPE_STATE               TUYA_TYPE_ENUM
#define DP_TYPE_DISTANCE            TUYA_TYPE_VALUE
#define DP_TYPE_ILLUMINANCE         TUYA_TYPE_VALUE
#define DP_TYPE_SENS                TUYA_TYPE_VALUE
#define DP_TYPE_MAX_RANGE           TUYA_TYPE_VALUE
#define DP_TYPE_PRESENCE_TIMEOUT    TUYA_TYPE_VALUE
#define DP_TYPE_ILLUM_THR           TUYA_TYPE_VALUE

/* Z2M `divideBy10FromOnly`: HA writes 1..10 raw, reads device value / 10 → device reports ×10. */
#define SENS_REPORT_SCALE           10

/* ---------------- Report filter (README §4.5) ---------------- */
#define FILTER_DISTANCE_MIN_DELTA_CM    30
#define FILTER_DISTANCE_MIN_INTERVAL_MS 5000u
#define FILTER_ILLUM_MIN_DELTA_LX       5u
#define FILTER_ILLUM_MIN_DELTA_PCT      20u
#define FILTER_ILLUM_MIN_INTERVAL_MS    10000u
#define FILTER_FULL_REFRESH_MS          600000u
/* Radar state debounce (track.c). */
#define TRACK_PRESENCE_DEBOUNCE_MS      500u     /* anyone <-> nobody */
#define TRACK_MOVE_STATIC_DEBOUNCE_MS   5000u    /* move <-> still */
#define TRACK_DIST_MIN_ENERGY           50u      /* stock: still-target energy gate for distance */
/* move<->presence flips while someone sits still. 0 = report immediately (spec). Never applies
 * to transitions from/to "none". */
#define FILTER_STATE_FLAP_HOLD_MS       0u

/* ---------------- Tuya link ---------------- */
#define TUYA_BAUD                       115200u  /* U2: stock dump 0x08002630 sets USART1 to 115200 */
#define TUYA_TX_MAX_FRAME               62u      /* bytes incl. header + checksum */
#define REPORT_DELAY_AFTER_PAIR_MS      5000u    /* Tuya recommendation */
/* GD32 may reset alone while the module stays paired and never re-sends 0x02. */
#define REPORT_ASSUME_PAIRED_AFTER_MS   10000u
/* First report waits for the first radar frame, at most this long after boot. */
#define REPORT_WAIT_RADAR_MAX_MS        15000u

/* ---------------- Radar (X-RA2413MT) ---------------- */
#define RADAR_BAUD                      256000u
#define RADAR_GATE_CM                   75u
#define RADAR_GATE_MIN                  2u
#define RADAR_GATE_MAX                  6u
#define RADAR_ACK_TIMEOUT_MS            300u
#define RADAR_CMD_RETRIES               3u
#define RADAR_CFG_RETRY_MS              10000u   /* after a failed config session */
#define RADAR_BOOT_DELAY_MS             1000u    /* before first config session */
#define RADAR_SILENCE_MS                5000u    /* no frame → kick radar out of config mode */

/* HA sensitivity 1..10 → radar gate energy threshold 1..100 (U4). Lower threshold = more
 * sensitive (LD2410 family); index 0 = HA 1. Derive the real table from the Tap B capture. */
#define SENS_MOTION_MAP     { 95, 85, 75, 65, 55, 45, 35, 25, 20, 15 }
#define SENS_PRESENCE_MAP   { 95, 85, 75, 65, 55, 45, 35, 30, 25, 20 }

/* ---------------- Illuminance (U6) ---------------- */
#define ILLUM_SAMPLE_MS                 1000u
/* Stock formula (dump 0x08002994): lx = (4095 - raw) * 660 / 1024, EMA 1/4, max 2000.
 * Inverted: more light → lower ADC reading. */
#define ILLUM_ADC_FULL                  4095u
#define ILLUM_LX_MUL                    660u
#define ILLUM_LX_SHIFT                  10u
#define ILLUM_LX_MAX                    2000u
#define ILLUM_EMA_SHIFT                 2u       /* EMA weight 1/4 */

/* ---------------- Settings defaults + persistence ---------------- */
#define DEFAULT_MAX_RANGE_CM            450u
#define DEFAULT_PRESENCE_TIMEOUT_S      30u
#define DEFAULT_MOTION_SENS             7u
#define DEFAULT_PRESENCE_SENS           7u
#define DEFAULT_ILLUM_THR_MAX           0
#define DEFAULT_ILLUM_THR_MIN           0
#define SETTINGS_SAVE_DELAY_MS          2000u    /* coalesce several HA writes into one erase */

#endif
