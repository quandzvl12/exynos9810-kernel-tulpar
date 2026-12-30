# Q-Kernel — Exynos9810 / Galaxy Note9

## Base

- Upstream: Duhan DS-TULPAR V2.0.
- Kernel source: Linux 4.9.337.
- Target device for the first baseline: SM-N960N (CrownLTE KOR).
- Working branch: `qkernel-n960n-2.0-port`.
- Upstream branch `upstream-main` is kept untouched.

## KernelSU preinit build preparation

- When KernelSU-Next is enabled, run the kernel's standard `headers_install` target before Kbuild evaluates KernelSU, including initial clean/mrproper passes; re-export headers after `mrproper` removes `usr/`, then verify the preinit runner was generated, exporting to the in-tree `usr` directory. This supplies `usr/include/linux/unistd.h` required by KernelSU-Next's preinit runner. The build must fail early if that exported UAPI header is still missing, and CI must verify that `drivers/kernelsu/preinit/runner.elf` was generated.

## Additional parity fixes

- Keep the battery `lrp` sysfs attribute read-only (0444, no store callback), matching the old Note9 source. Its display handler returns a fixed value and the store handler has no `LRP` case, so write permission was not useful.

## First-stage baseline

- Use Duhan's native Note9 build target and its CrownLTE device tree.
- Apply the Q-Kernel config overlay after Duhan's common config fragment.
- Keep `CONFIG_SEC_INPUT_BOOSTER` disabled.
- Match the Q-Kernel 1.16 CPU ceiling implementation: `cpu_max_c1/c2` and `cpu_min_c1/c2` boot arguments, ACME clamping to CAL/ECT plus DTS, and `policy->max` clamped to the effective domain ceiling. CPU frequencies/voltages remain CAL/ASV sourced; no OPP or voltage is synthesized. Keep thermal trips and Hotplug Governor active-core limits unchanged.
- Build with SELinux enforcing and KernelSU-Next enabled.
- Restore the old Q-Kernel 7-step GPU DVFS profile (up to 598 MHz) with an explicit CAL/ASV fallback: if the top DT row is absent from the runtime CAL table, both GPU max and max-limit are clamped to the highest matched OPP. GPU voltages remain CAL/ASV sourced; no OPP or voltage is fabricated. Thermal frequency throttling levels follow the old profile, while thermal-zone trip temperatures remain unchanged.
- Keep `/proc/PID/reclaim` write access owner-only (`S_IWUSR`); retain TULPAR's newer reclaim implementation and writeback mode.
- The known-good baseline remains unchanged in upstream and in the earlier baseline artifact; Q-Kernel-specific CPU ceilings are applied only on this working branch.

## Porting order

1. Build and boot the unmodified TULPAR 2.0 Note9 baseline with the Q-Kernel config overlay.
2. Match the Q-Kernel 1.16 CPU policy: default boot ceilings Little 2,002,000 kHz and Big 2,886,000 kHz (`cpu_max_c1/c2` may override them); default minimum floors Little 455,000 kHz and Big 650,000 kHz (`cpu_min_c1/c2` may override them). ACME clamps the requested max against CAL/ECT and DTS, filters the existing CAL/ASV table, and clamps policy max. The DTS UFC cross-cluster tables and Little MIF-performance constraint are updated to the same OPP envelope. Hotplug Governor keeps CAL maximum for one BIG core and DTS ceilings dual=0x234f10, triple/quad=0x202290. No voltage or OPP is fabricated.
3. Preserve the MIF/INT ACPM + ECT MINLOCK path while keeping the Q-Kernel 1.16 Little-cluster MIF performance and UFC tables synchronized with the requested CPU envelope.
4. Port the seven-row Mali DVFS table and set 598 MHz as the interactive high-speed target at 75% GPU utilization. The governor checks this threshold before normal per-step ramp logic and accepts table index 0, so the highest OPP is eligible. Set the 598 MHz OPP's minimum down-threshold to 75% as well, avoiding an immediate downshift at the trigger floor. The high-speed jump is permitted only when 598 MHz exists in CAL/ASV and the platform maximum clock limit allows it. If 598 MHz is absent, clamp both GPU max values to the first valid (highest) CAL-backed row. GPU voltages remain CAL/ASV sourced; no OPP or voltage is fabricated. Keep thermal-zone trip temperatures unchanged.
5. Keep `/proc/PID/reclaim` owner-only while retaining TULPAR's newer per-process reclaim and writeback implementation.
6. Review and selectively port remaining memory, ZRAM, scheduler, battery, USB/DP, touchscreen and other Note9 improvements. Avoid duplicate or incompatible backports.

## Validation gates

- CI success proves compilation and packaging only; it does not prove device boot.
- Compare generated `.config` against the intended Note9 policy.
- Inspect the resulting Image/DTB and package metadata.
- Test the baseline on the N960N before enabling OC or broad backports.
- Keep the previous known-good boot image available for recovery.
