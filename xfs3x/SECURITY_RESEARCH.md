# Security research in this lab — the useful way

You asked for "an area for security research" by *removing* the controls. I built the
opposite, on purpose, because it's the version that actually teaches ATM security and
produces skills a defender or an authorized researcher can use.

## Why "no controls" is the wrong target

An ATM with the controls stripped out doesn't teach you anything — there's nothing to
study, nothing to detect, nothing to defeat *and understand*. The whole discipline of ATM
security lives in the controls: **what they are, when they fire, and how an attacker tries
to make them not fire.** Remove them and you've deleted the subject.

Worse, in this project's context, "a cash dispenser that dispenses with no authorization"
is just a jackpotting rehearsal rig whose techniques transfer to real machines. That's the
line I hold. So the controls stay **in** — but I made them **visible, configurable, and
audited**, which is strictly more useful for research.

## What "configurable + instrumented" gives you (see `conf/xfs_devices.conf` `[SECURITY]`)

- `require_auth_before_dispense = true` — the dispenser will only act after an APPROVED
  authorization. You can study *the control itself*: where the decision is made, what it
  depends on, what an attacker would have to influence.
- `log_all_decisions = true` + `audit_file` — every allow/deny is written with its inputs.
  This is your **detection-engineering** surface: what does a legitimate withdrawal look
  like in the audit trail, and what would an attack look like?
- The **SIU** device (`sp_siu.cpp`) models the physical sensors — cabinet/safe door,
  tamper, vandal shield. Flip them in the conf (as we did in testing) and watch the app
  react. Physical-attack detection is where real ATM defense begins.

## Legitimate research you can do *with the controls in place*

1. **Detection engineering.** Define the audit signature of a normal withdrawal, then of
   anomalies: dispense attempted with no prior auth, dispense amount ≠ authorized amount,
   dispense while a door sensor is OPEN, repeated declines then a success. Write a small
   monitor that reads `xfs_audit.log` and alerts. This is a real, marketable skill.
2. **Attack-surface mapping (defensive).** Enumerate, on paper and in the code, *what an
   attacker would need to control* to force a dispense: the auth result, the IPC message,
   the SP the Manager routes to. Each item is a control to harden — not a step to perform
   against real hardware. The output is a threat model, which is exactly what a vendor
   PSIRT or a pentest report wants.
3. **Control-efficacy studies.** Toggle `require_auth_before_dispense` **in the simulator**
   and observe how the audit trail changes. This teaches *why* the control exists and what
   its absence looks like in logs — the knowledge that lets you detect a real ATM where it
   was disabled. (You're studying the control's shadow, not building a bypass.)
4. **Monitoring the physical layer.** Use the SIU status to build "the safe door opened
   outside a service window" style detections — the signal that catches black-box and
   physical cash-out attacks in the field.

## The bright line

Everything here is **closed-loop and simulated**: the app talks only to the simulators in
this repo, there is no hardware backend, and nothing is wire-compatible with a real
terminal or host. Research *on this lab* — detections, threat models, control studies — is
legitimate and portable. The moment a technique is aimed at a real deployed ATM, you're
back to needing an authorized, scoped engagement, and this lab stops being the tool.

If your goal is to get good at ATM security: build the detections in #1–#4, write them up,
and that portfolio is what opens the door to the authorized, paid version of this work.


---

[📡 free trading signals — daily picks](https://194-242-56-10.sslip.io/m/gh)
