# Q-Kernel — Exynos9810 / Galaxy Note9

## Base

- Upstream: Duhan DS-TULPAR V2.0.
- Kernel source: Linux 4.9.337.
- Target device for the first baseline: SM-N960N (CrownLTE KOR).
- Working branch: `qkernel-n960n-2.0-port`.
- Upstream branch `upstream-main` is kept untouched.

## First-stage baseline

- Use Duhan's native Note9 build target and its CrownLTE device tree.
- Apply the Q-Kernel config overlay after Duhan's common config fragment.
- Keep `CONFIG_SEC_INPUT_BOOSTER` disabled.
- Match the Q-Kernel 1.16 CPU ceiling implementation: `cpu_max_c1/c2` and `cpu_min_c1/c2` boot arguments, ACME clamping to CAL/ECT plus DTS, and `policy->max` clamped to the effective domain ceiling. CPU frequencies/voltages remain CAL/ASV sourced; no OPP or voltage is synthesized. Keep thermal trips and Hotplug Governor active-core limits unchanged.
- Build with SELinux enforcing and KernelSU-Next enabled.
- The known-good baseline remains unchanged in upstream and in the earlier baseline artifact; Q-Kernel-specific CPU ceilings are applied only on this working branch.

## Porting order

1. Build and boot the unmodified TULPAR 2.0 Note9 baseline with the Q-Kernel config overlay.
2. Match the Q-Kernel 1.16 CPU policy: default boot ceilings Little 2,002,000 kHz and Big 2,886,000 kHz (`cpu_max_c1/c2` may override them); default minimum floors Little 455,000 kHz and Big 650,000 kHz (`cpu_min_c1/c2` may override them). ACME clamps the requested max against CAL/ECT and DTS, filters the existing CAL/ASV table, and clamps policy max. The DTS UFC cross-cluster tables and Little MIF-performance constraint are updated to the same OPP envelope. Hotplug Governor keeps CAL maximum for one BIG core and DTS ceilings dual=0x234f10, triple/quad=0x202290. No voltage or OPP is fabricated.
3. Preserve the MIF/INT ACPM + ECT MINLOCK path while keeping the Q-Kernel 1.16 Little-cluster MIF performance and UFC tables synchronized with the requested CPU envelope.
4. Leave GPU DVFS unchanged in this CPU-only compatibility pass; audit the GPU table and CAL fallback separately before changing clocks.
5. Review and selectively port memory, ZRAM, reclaim, scheduler, battery, USB/DP, touchscreen and other Note9 improvements. Do not transplant unrelated or incompatible code wholesale.

## Validation gates

- CI success proves compilation and packaging only; it does not prove device boot.
- Compare generated `.config` against the intended Note9 policy.
- Inspect the resulting Image/DTB and package metadata.
- Test the baseline on the N960N before enabling OC or broad backports.
- Keep the previous known-good boot image available for recovery.
