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
- Keep stock CAL/ECT and ASV/FVMAP voltage data. CPU frequency entries and voltages continue to come from CAL/ASV; the DTS ceilings only filter that table. Keep thermal trips and the Hotplug Governor's multi-core limits unchanged. The base defconfig currently leaves `CONFIG_EXYNOS_OCP` disabled, so do not assume the OCP handler is active.
- Build with SELinux enforcing and KernelSU-Next enabled.
- The known-good baseline remains unchanged in upstream and in the earlier baseline artifact; Q-Kernel-specific CPU ceilings are applied only on this working branch.

## Porting order

1. Build and boot the unmodified TULPAR 2.0 Note9 baseline with the Q-Kernel config overlay.
2. Apply the Note9 CPU ceilings (Little 2,002,000 kHz / Big 2,886,000 kHz) as requested ceilings only. `exynos-acme` applies the namespaced `qkernel,max-freq` ceiling to CAL-provided OPPs; Hotplug Governor applies `qkernel,single-freq` for one active Big core. These namespaced properties avoid changing other Exynos9810 device targets. CAL/ECT and ASV remain the source of frequencies and voltages; no OPP or voltage is synthesized. Thermal trips and existing dual-/multi-core limits remain unchanged. Pending CI and on-device validation.
3. Keep the existing MIF/INT ACPM + ECT MINLOCK constraint path. Do not rewrite the firmware tables; change constraints only if device logs demonstrate a real mismatch.
4. Keep the existing GPU DVFS table and CAL fallback unchanged until a complete GPU CAL/DT frequency and voltage audit supports a change.
5. Review and selectively port memory, ZRAM, reclaim, scheduler, battery, USB/DP, touchscreen and other Note9 improvements. Do not transplant unrelated or incompatible code wholesale.

## Validation gates

- CI success proves compilation and packaging only; it does not prove device boot.
- Compare generated `.config` against the intended Note9 policy.
- Inspect the resulting Image/DTB and package metadata.
- Test the baseline on the N960N before enabling OC or broad backports.
- Keep the previous known-good boot image available for recovery.
