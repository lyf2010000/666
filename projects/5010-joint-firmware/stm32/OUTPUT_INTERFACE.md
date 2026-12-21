# Current startup behavior (supersedes earlier alignment notes below)

Normal DUAL requires saved electrical calibration and does not force-align.
See [persistent calibration](PERSISTENT_CALIBRATION.md). Only explicit
CALDUAL aligns; legacy alignment commands are disabled. Mechanical session
zero and JARM still require explicit setup after each new DUAL.

# 8:1 output-shaft bench interface

Encoders remain on motor shafts. New commands are accepted only while DUAL
is active. Start with DUAL; startup still performs electrical alignment.

- JP1=2 / JP2=-2: output position in degrees, accepted range +/-5 degrees.
- JV1=5 / JV2=-5: output speed in RPM, accepted range +/-7.5 RPM.
- STOP: disables both outputs.
- JDEG / JRPM: motor-derived output coordinates (motor measurement / 8).
- JERR: cumulative rejected J-command count since reset; not a per-command ACK.

Position zero is relative to this DUAL session's post-alignment reference,
NOT an absolute mechanical zero. No output sensor or backlash compensation.
The +/-5 degree bound applies to JP command targets only, NOT actual travel.
Speed mode can travel beyond +/-5 degrees. These are not joint soft limits.
Legacy P1/P2/V1/V2/T1/T2 retain their prior motor units and limits and can
bypass the new bench limits. No legs/linkages should be installed yet.

Malformed or out-of-range new J commands leave existing targets unchanged;
thus an invalid command does NOT stop a running motor. STOP is required.
No autonomous restart is introduced. JP/JV do not automatically start DUAL.

Verification: strict parser and range tests passed on host; Keil 0 errors,
0 warnings; ST-LINK programming/readback verification passed. Hardware test:
JP1/JP2=2 responded; late JDEG=1.1,1.6, after JP=0 JDEG=0.8,1.3.
These errors remain unresolved; interface test is not precision acceptance.
JP1=99 and JV2=NAN rejected, targets held, JERR incremented to 2.
JV1/JV2=5 rotated both motors; JV=0 stopped, final STOP ERR=0 FLT=0,0.
Nominal current conversion is uncalibrated. Electrical zero persistence,
mechanical limits, full encoder shutdown timing and load validation remain
incomplete. The earlier motion-timing candidate remains reverted.

## Printed reducer command ramp

User reports a PLA/PETG printed reducer. JV1/JV2 now limit commanded
output acceleration/deceleration to 3 RPM/s (24 motor RPM/s at 8:1),
using actual outer-loop elapsed time. 0 to 5 output RPM takes nominally
1.67 seconds in the command ramp, not a guarantee of physical acceleration.
STOP still disables outputs immediately, bypassing the ramp. JV=0 instead
requests a controlled ramp to zero. Motor-unit legacy V commands retain
prior behavior and can bypass this softer ramp. Target limits are not
measured overspeed or travel protection. No load-bearing approval implied.
Current gains/limits and the position PD controller remain unchanged.
The rejected position-integral candidate has not been reintroduced.

Host ramp/parser tests passed; Keil 0 errors/warnings and ST-LINK verify passed.
Soft-ramp bench +5 and -5 output RPM responded; both zero segments stopped.
Late-window encoder-derived means: +4.27/+5.78 and -4.94/-5.38 output RPM.
Peak sampled nominal Iq <=0.51 A; telemetry does not bound actual peaks.
Final STOP ERR=0 FLT=0,0. This does not validate instantaneous speed precision,
actual output position, gear strength or operation with legs/linkages.

## JV link watchdog (new behavior)

When either axis is in JV speed mode, send JH heartbeat every 100 ms.
More than 500 ms without a valid control command or JH disables BOTH axes,
with DUAL_END RES=3 ERR=14. This also applies to JV=0 while outputs remain
active. Expiry bypasses the acceleration ramp. Heartbeat alone never starts
or restarts DUAL. Legacy V modes and position/algorithm modes keep their
existing timeouts; this is not a universal link guard or hardware watchdog.

Bench: continued heartbeat kept +/- output-speed control alive; withholding
heartbeat during +3 output RPM produced ERR=14 received about 0.526 s after
last host send. Resuming JH alone did not restart. This host observation is
not a hardware shutdown latency measurement. Encoder/current guards remain.

A bounded helper is included: install pyserial, then explicitly run
python tools/joint_run.py --port COM5 --rpm 3 --seconds 3
It starts DUAL (with alignment), runs both axes, sends heartbeat, ramps to
zero and sends STOP in finally. No legs/linkages; require secured hardware.
It uses uncalibrated sampled Iq as an additional 0.60-A nominal host guard,
which is not independent phase-current protection. Compile/help checked;
serial control sequence separately verified in the watchdog bench test.

## Session zero and travel cutoff

New JZ1 / JZ2 requests capture the present motor-derived position as the
selected output coordinate zero. Accepted only while DUAL is active in FREE
position mode, filtered motor speed strictly between -2 and +2 RPM. It also
sets that axis target to the captured pose; it does not change electrical
zero, current gains or motor calibration. JERR increments on rejection.
JARM bit 0 indicates M1 armed, bit 1 M2; 3 means both.

Once armed, relative motor-derived output displacement outside +/-10 degrees
causes immediate dual-output disable and ERR=15. It bypasses the speed ramp.
The cutoff applies to all DUAL algorithms and legacy DUAL commands on armed
axes, but NOT standalone FOC/calibration/open-loop commands. It is sampled
software protection, not a guaranteed physical travel bound: coast, gearbox
backlash and compliance are not measured. No hardware endstop or certified
shutdown latency. Heartbeat alone does not restart after expiry/cutoff.

Every new DUAL session resets both origins and JARM=0. JZ must be repeated.
Startup alignment occurs BEFORE JZ and is NOT limited by these coordinates.
No reference is saved in Flash. Do not attach legs/linkages based on this.
JP commands use captured origin when set, defaulting to alignment origin
otherwise. JV itself does not arm travel limits. The earlier joint_run.py
helper does not send JZ and remains a free-rotation speed bench tool.

Bench: JZ1/JZ2 yielded JARM=3; small +/-2-degree targets responded, retaining
known position error. M1 +3 output RPM and M2 -3 output RPM (separate runs,
100-ms heartbeat) each triggered expected ERR=15. Subsequent heartbeat did
not restart. No phase-current fault reported, both outputs left disabled.
Raw logs document the final encoder readings; no external output encoder.
