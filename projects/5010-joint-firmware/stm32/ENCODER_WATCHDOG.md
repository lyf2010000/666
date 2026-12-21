# Encoder freshness guard (2026-12-21)

Candidate firmware change; hardware timing and fault injection NOT yet verified.

Single-axis FOC and DUAL now count active current-loop interrupts since the last
CRC-valid encoder angle update. At 125 cycles (nominal 5 ms at 25 kHz), the
interrupt latches JOINT_FAULT_ENCODER (FLT=6), clears both MOE outputs and drives
both gate-driver enables low. Refresh and angle update share a critical section.
A refresh cannot clear an existing fault. Explicit next-run initialization still
uses the existing firmware recovery path; there is no automatic restart here.

Scope: closed-loop runtime only. Startup alignment and calibration are unchanged.
This does not detect every magnet/status error or frozen but CRC-valid sensor,
and cannot guarantee shutdown if interrupts or the CPU stop executing. It does
not replace hardware BKIN/current protection. The threshold is provisional.

Host tests cover 124/125-cycle boundary, refresh, latch preservation, independent
axis state, disabled state, invalid threshold and preservation of earlier faults.

Gearbox: user confirms 8:1, encoders on motor shafts, no leg/linkage attached.
Existing P/V commands and DEG/RPM telemetry STILL use motor-shaft coordinates.
Do not interpret them as output-shaft coordinates. Mechanical zero, persistent
electrical calibration, joint limits and output-shaft commands are not implemented.
