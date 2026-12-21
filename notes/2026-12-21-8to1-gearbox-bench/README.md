# 8:1 gearbox bench session, 2026-12-21

User confirms 8:1 reducers, encoders on motor shafts, no legs/linkages.
User observed normal mechanical rotation in the preceding low-speed test.
All command/telemetry angles and speeds remain MOTOR-shaft units.

## Active firmware

Active desktop project and board restored to ced65ed (encoder freshness guard).
Keil recompiled joint_bringup.c after rollback: 0 errors, 0 warnings.
ST-LINK programming and readback verification passed. Both motors stopped.
Original board flash backup: C:/Users/Temp/g474-before-encoder-guard-20261221.bin.

## Baseline speed test

Targets +20, +60, -20 motor RPM, each for about 3.2 seconds.
Approximate angle-derived mean RPM over late telemetry windows:

| Target | M1 | M2 |
|---|---|---|
| +20 | +22.4 | +18.7 |
| +60 | +58.6 | +57.5 |
| -20 | -18.7 | -20.4 |

Host-arrival timestamps and 250-ms telemetry are approximate measurements,
not an independent tachometer or evidence of instantaneous speed stability.
Instantaneous telemetry varied widely. STOP returned ERR=0 FLT=0,0.

## Candidate rejected for further testing

Candidate normalized outer-loop ramp, filter and integral updates to actual
elapsed time, with unchanged nominal 10-ms tuning; host tests and compile passed.
In its first +20 RPM run, M1 measured Iq telemetry reached 0.61 A, exceeding
this session's provisional 0.60 A host guard. Script sent STOP immediately;
DUAL_END ERR=0 FLT=0,0. Test aborted; no claims of improved control are made.
This alone does not prove the change caused the increase. Startup alignment,
friction, zero calibration and run-to-run variation remain confounders.
The candidate was NOT adopted or pushed as active source.

## Software current-fault regression after rollback

SFT: SAFETY=2 FAULT=2,0 MOE=0,0 EN=0,0.
SF2: SAFETY=2 FAULT=0,2 MOE=0,0 EN=0,0.
These are synthetic ADC-fault tests with outputs already off; they do not
measure shutdown latency under real current or validate encoder fault timing.

## Remaining work

Independent current calibration, repeatable electrical zero calibration,
encoder fault-injection timing, persistent zero, output-angle conversion,
soft limits and voltage/temperature protection remain incomplete.
Do not install leg linkages or raise current limits based on these tests.

## Follow-up: startup zero repeatability

Active firmware now appends ZERO=M1,M2 raw encoder counts to DUAL_END;
control parameters and alignment procedure unchanged. Build: 0 errors/warnings;
ST-LINK program/readback verification passed. Three short DUAL holds stopped
normally with ERR=0 FLT=0,0. Outputs are off at session end.

| Run | M1 raw zero | M2 raw zero | Late motor degrees M1/M2 |
|---|---|---|---|
| 1 | 2265 | 12740 | 5.9 / -7.8 |
| 2 | 2265 | 12739 | 6.3 / -7.6 |
| 3 | 2283 | 12739 | 5.9 / -7.7 |

M1 raw-zero span 18 counts = 0.396 motor degrees, 2.77 electrical degrees
at 7 pole pairs. M2 span 1 count = 0.022 motor degrees. This is repeatability
at one local mechanical region, not evidence of absolute electrical accuracy
or behavior across a full revolution. No zero was written to Flash.

Existing position control is PD with no position integral. Static error under
friction is possible; no claim is made that friction alone causes the measured
errors. Current calibration and electrical-zero accuracy remain unverified.
The unrelated timing candidate remains rejected; only diagnostics changed.

## Forward/reverse rotation acceptance

Active firmware 8628f30; no control changes in this test. Each nonzero
speed segment lasted about 5.2 seconds, with zero-speed segments between.
Means use late-window encoder angle difference divided by host arrival time.

| Motor target RPM | M1 mean RPM | M2 mean RPM | Inferred output M1/M2 RPM |
|---|---|---|---|
| +60 | +60.04 | +59.80 | +7.51 / +7.48 |
| -60 | -60.98 | -60.73 | -7.62 / -7.59 |
| final 0 | 0.00 | 0.00 | 0.00 / 0.00 |

Maximum sampled Iq telemetry during positive run: 0.35/0.50 A;
negative run: 0.35/0.46 A. Values use uncalibrated nominal current conversion;
250-ms telemetry does not bound instantaneous current peaks.
Final STOP: RES=4 ERR=0 FLT=0,0 CYC=358540,358540.

Both axes passed this limited short-run direction, mean-speed and stop test.
No claim of precise instantaneous speed regulation, long-run reliability,
load/thermal capability, output-shaft accuracy or full protection validation.
No output-shaft sensor is installed; output RPM is motor RPM / 8.
Motors left disabled at session end. Legs/linkages remain uninstalled.

## Bounded position-integral candidate (not adopted)

Candidate added a nominal +/-0.12 A integral trim near target, gated by
motor speed <=10 RPM and motor position error <=12 degrees. Host limit,
deadband, time scaling and gating tests passed; build and readback passed.
No current-loop gains or hardware current limit were raised.

Test: output targets 0,+2,0,-2,0 degrees, each 5 seconds. Late inferred output
positions: (0.0,0.0), (1.6,1.8), (1.1,0.5), (-1.9,-1.5), (-1.1,-1.0).
Last two returns to zero retained significant static error; nominal Iq rose
to about +/-0.28 A. STOP ERR=0 FLT=0,0. No precision acceptance claimed.
Candidate reverted to output-interface firmware 860ee78; no integral trim
is retained in active source. This is not proof of a single root cause;
friction, actual current gain, electrical calibration and geometry remain
possible contributors. No legs/linkages attached. Raw serial log included.

## Printed reducer speed sweep and softer command acceleration

User identified reducer as PLA/PETG printed. No gain increase was made to
compensate for presumed backlash, which is unmeasured at the output shaft.
Original-ramp +/-3,+/-5,+/-7.5 output RPM sweep completed, STOP ERR=0 FLT=0,0.
Motor-encoder-derived late mean output RPM (M1/M2):
+3: 3.04/2.83; +5: 4.86/5.13; +7.5: 7.60/7.47;
-3: -3.00/-3.05; -5: -4.85/-4.98; -7.5: -7.74/-7.49.
Both zero-speed segments reached zero. Max sampled nominal Iq was 0.60 A.

JV command ramp changed to 3 output RPM/s; current gains/limits unchanged,
STOP still directly disables. Tests and compile passed, board verified.
Repeat +/-5 and zero: late means 4.27/5.78 and -4.94/-5.38, final zeros 0/0.
No claim of better physical speed ripple or lower current from this short,
non-identical sample set. Only commanded acceleration is explicitly bounded.
Max sampled nominal Iq 0.51 A. Final STOP ERR=0 FLT=0,0.
Desktop, board and portable ZIP updated, motors left disabled.

## JV heartbeat timeout

See OUTPUT_INTERFACE.md. 100-ms heartbeat sustained a +3 output-RPM run; withholding it caused ERR=14 received after 0.526 seconds from last host send. Heartbeat alone did not restart. STOP sent at end. Software timeout observation, not measured hardware latency. Board, desktop and ZIP updated.

## Session origin and travel cutoff bench

New JZ1/JZ2 captures a low-speed FREE-position pose and arms motor-derived +/-10-output-degree cutoff. JARM=3 verified. Small position commands responded with known static error. Separate M1 positive and M2 negative speed runs, with continuing heartbeat, each triggered ERR=15. Heartbeat alone did not restart. Compile 0 errors/warnings, program verification passed. Startup alignment, volatile origin, coast/backlash, unarmed modes and lack of hardware protection remain limitations; see OUTPUT_INTERFACE.md. Motors left disabled.

## Persistent electrical calibration and normal startup without alignment

See projects/5010-joint-firmware/stm32/PERSISTENT_CALIBRATION.md. Blank record refused DUAL (ERR=16, CYC=0); explicit CALDUAL + STOP produced saveable offsets. Two slots saved/read back; two MCU software resets retained SEQ=2. Normal DUAL ran at displaced positions without forced alignment, low-speed +/-2 output RPM test and subsequent hold both stopped without faults. Mechanical absolute origin, loaded legs, cold power-cycle, power-fail/ECC and independent current calibration remain unverified. Motors left off.

## User-confirmed battery+USB disconnect/reconnect follow-up

User explicitly confirmed disconnecting BOTH battery and USB until LEDs off,
then reconnecting. CINFO: VALID=1 SEQ=2 ZERO=16220,12679 RAM=0. This confirms
retention across that user-reported cold reconnect; the physical disconnect
itself was not instrumented. Normal DUAL startup telemetry showed no angle
change and approximately zero Iq. It did not execute the alignment branch.

Small +/-2-degree commands then produced only about 0.1-0.2 inferred output
degrees; the 0.8-second +/-1 RPM test was also inconclusive. No position
acceptance is claimed. STOP succeeded. Diagnostics after stop: VBUS_ADC=2604,
about 23.1 V using nominal 3.3-V ADC and 11:1 divider; both DRV status clear.
ADC diagnostic required MCU reset to restore injected configuration.

Same-limit explicit fresh CALDUAL (no Flash save) produced raw zeros 6858,
3386. Relative to stored offsets at 7 pole pairs, modulo electrical-cycle
differences were about 0.044 and 10.657 degrees respectively. Fresh-alignment
small positions moved to approximately +1.4/-1.4 output degrees; return M2
retained about -1 degree. This does not isolate a single root cause. Current
conversion, friction, sensor/alignment accuracy remain possible contributors.

Flash was NOT overwritten: SEQ=2 and stored zeros unchanged. Subsequent normal
DUAL speed runs therefore used Flash, not the temporary RAM candidate.
+3 and -3 output RPM runs (2.5 s, heartbeat) gave signed motor angle travel
about +230.7/+257.1 and -248.4/-253.9 degrees over late sample windows; both
then ramped to zero and STOP returned without faults. Max sampled nominal Iq
0.38 A. These starts were after the comparison calibration had repositioned
the rotor, so they are not an independent pristine cold-start speed test.
No control parameters, current limits or stored calibration changed in this
follow-up. Outputs left disabled. Small-angle performance remains unresolved;
not authorization for leg attachment or loaded operation.
