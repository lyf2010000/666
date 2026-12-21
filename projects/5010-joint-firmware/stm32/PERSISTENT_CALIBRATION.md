# Persistent electrical calibration and no-align DUAL

Normal DUAL now REQUIRES a valid electrical calibration record and skips
forced alignment. No valid record: ERR=16, no runtime current-loop cycles.
All old GO/CAL1/CAL2/FOC/POS/VEL/LIVE/phase-pulse alignment paths are blocked
by JOINT_ALLOW_LEGACY_ALIGNMENT=0. Explicit CALDUAL is still a moving
calibration operation and must only be used with NO legs/linkages attached.

## Commands

- CINFO: report Flash validity, sequence, both raw electrical zeros and RAM flag.
- CALDUAL: explicitly perform the old 400-ms soft alignment then enter DUAL.
- STOP: disable both outputs; a successfully completed CALDUAL then supplies
  a RAM calibration candidate. Faulted/incomplete calibration is not saveable.
- CSAVE: save that candidate ONLY while idle, both MOE bits and enables off.
- DUAL: read the stored electrical zero; initialize current electrical angle
  from the present motor encoder and stored offset, with no forced alignment.

Saving an alignment offset is not independent proof of calibration accuracy.
Current gain, full-angle electrical accuracy and load performance are not
certified by these tests. Signature is fixed for 7/7 pole pairs, directions
+1/-1; firmware rejects different configured parameters. Recalibrate after
motor, phase wiring, magnet or encoder mounting changes. No automatic save.

## Flash layout

Inspected board: 512-KiB STM32G474, DBANK=1, BFB2=0, unswapped banks.
Other configurations refuse access. No option bytes changed.
Linker region reduced to 0x7e000 bytes; last 8 KiB reserved. Record slots at
0x0807e000 and 0x0807f000. Each save erases one 2-KiB Bank-2 page only,
retains the previous slot, writes 32 bytes with magic/version programmed
last, and verifies readback. Record contains version, sequence, motor
signature, raw zeros, checksum and commit marker. Checksum is for accidental
corruption, not authentication. Slot selection uses newest valid sequence.

Power-loss interruption, flash wear, brownout and uncorrectable ECC recovery
are NOT hardware tested; do not treat redundant slots as certified power-fail
protection. Restore the backup if necessary. Preserve the reserved area when
programming; chip erase deletes calibration and normal DUAL will refuse.
Reapplying CubeMX generation must preserve the reserved linker/project sizes
and joint_calibration.c in the build; the existing IOC timing mismatch also
remains relevant. Do not load an older full-size linker configuration blindly.

## Verification

Host: blank/valid record, all 256 single-bit record changes, wrong version,
wrong signature and out-of-range zeros tested. Keil 0 errors/warnings; map
shows load/execution max 0x7e000. ST-LINK program/readback verification passed.
Blank-record CINFO invalid; DUAL ERR=16 CYC=0; CSAVE before calibration refused.
Explicit CALDUAL + STOP succeeded, two saves read back SEQ=1 then SEQ=2.
Actual zeros for THIS board: 16220,12679; do not copy to another board.
Software MCU reset cleared RAM flag; CINFO still loaded SEQ=2 from Flash.
Normal DUAL ran +2/-2 output RPM with heartbeat and stopped without faults.
After a further reset at displaced motor positions, normal DUAL held with
reported DEG=0,0 and IQ approximately 0, then STOP ERR=0 FLT=0,0.
This was software reset testing, not a user-disconnected battery+USB cold boot.

## Mechanical reference remains separate

Motor electrical calibration is NOT reducer absolute mechanical zero.
A single-turn motor encoder with 8:1 gearing cannot uniquely recover output
angle after power loss. JZ1/JZ2 and JARM still reset each DUAL session; travel
cutoff is unarmed until explicitly referenced. A known safe mechanical pose,
homing method or output encoder is needed before dependable leg positioning.
Hardware BKIN, calibrated current, voltage/temperature protection and loaded
leg validation remain incomplete. No permission to run assembled legs implied.
