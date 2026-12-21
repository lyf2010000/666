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
