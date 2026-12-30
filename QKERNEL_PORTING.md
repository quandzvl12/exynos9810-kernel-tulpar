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
- Keep stock CAL/ECT, ASV/FVMAP voltage data, OCP, thermal trips and active-core limits.
- Build with SELinux enforcing and KernelSU-Next enabled.
- Do not apply CPU/GPU overclock changes in the baseline commit.

## Porting order

1. Build and boot the unmodified TULPAR 2.0 Note9 baseline with the Q-Kernel config overlay.
2. Port the Note9 CPU ceilings (Little 2,002,000 kHz / Big 2,886,000 kHz) as requested ceilings only. Preserve firmware CAL/ECT and ASV voltage sources; clamp to real OPPs and device-tree limits; preserve OCP, thermal and active-big-core ceilings.
3. Port the required MIF/INT constraint updates only after validating the corresponding firmware tables and the new TULPAR APIs.
4. Port GPU DVFS changes only when every requested clock maps to a real CAL/DT entry. Keep the upstream fallback that limits the GPU maximum to the highest level present in both tables.
5. Review and selectively port memory, ZRAM, reclaim, scheduler, battery, USB/DP, touchscreen and other Note9 improvements. Do not transplant unrelated or incompatible code wholesale.

## Validation gates

- CI success proves compilation and packaging only; it does not prove device boot.
- Compare generated `.config` against the intended Note9 policy.
- Inspect the resulting Image/DTB and package metadata.
- Test the baseline on the N960N before enabling OC or broad backports.
- Keep the previous known-good boot image available for recovery.
