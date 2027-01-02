Q-Kernel N960N BOOT Restore
================================

Before Q-Kernel writes to the BOOT partition, its installer saves the current
BOOT image and a SHA-256 checksum under:

  /data/media/0/Q-Kernel-Backups/

When Android is booted, this folder is also visible as /sdcard/Q-Kernel-Backups/.

This package restores the newest checksum-verified N960N BOOT backup whose
image size also matches the BOOT partition. It does not write DTBO, recovery,
modem, EFS, or other partitions.

Use this package from a compatible custom recovery on SM-N960N only. The
recovery must be able to mount/decrypt /data so the backup can be read. If
there is no valid backup, the package aborts before writing BOOT.

Keep this ZIP and the Q-Kernel install ZIP on internal storage before trying
the new kernel. If the new kernel does not boot, return to recovery and flash
this restore ZIP.
