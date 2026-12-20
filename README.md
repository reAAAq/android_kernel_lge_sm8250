# LG V60 ThinQ · LineageOS 24.0 kernel

**Linux 4.19.325 · ARM64 host kernel · Android 2.3.7 ARM32 userspace**

This project adds a compatibility target to the Android 17 kernel used by
LineageOS 24.0 on the LG V60 ThinQ (`timelm`). It aims to run CyanogenMod 7.2
binaries natively on the Snapdragon 865 while keeping the device kernel,
board support and Qualcomm drivers on their LineageOS baseline.

## Status

The development branch has booted the [CM7.2 device build](https://github.com/reAAAq/android_device_lge_timelm/tree/android-2.3.7/cm7.2)
on a V60 rev 1.02. The upstream baseline is pinned below. The engineering
boot image is specific to the test phone.

## Source baseline

| Component | Revision |
| --- | --- |
| Development branch | `android-2.3.7` |
| Device | LG V60 ThinQ · `timelm` · Qualcomm SM8250 |
| Kernel | Linux 4.19.325 · ARM64 |
| Upstream | [LineageOS 24.0 · Android 17](https://github.com/LineageOS/android_kernel_lge_sm8250/tree/e97fe6cc15ce6ab908f19bc13f853db34037af29) |
| Base commit | [`e97fe6cc15ce`](https://github.com/LineageOS/android_kernel_lge_sm8250/commit/e97fe6cc15ce6ab908f19bc13f853db34037af29) |
| Device configuration | [LineageOS timelm BoardConfig.mk](https://github.com/LineageOS/android_device_lge_timelm/blob/8edf676c4bd4d4a32ee692b315cf091428dcbef8/BoardConfig.mk) |
| Target userspace | [CyanogenMod 7.2](https://github.com/CyanogenMod/android/tree/gb-release-7.2) · Android 2.3.7 · API 10 · ARMv7-A |

## Checkout

Use a case-sensitive filesystem. Some upstream paths differ only in case.

```sh
git clone --branch android-2.3.7 --single-branch \
  https://github.com/reAAAq/android_kernel_lge_sm8250.git
cd android_kernel_lge_sm8250
```

The device configuration selects [kona-perf_defconfig](arch/arm64/configs/vendor/kona-perf_defconfig)
followed by [timelm.config](arch/arm64/configs/vendor/timelm.config).
Keep the kernel toolchain and build output separate from the Gingerbread
userspace build. The device expects an `Image.gz` kernel, a DTB in the boot
image, and a separate DTBO image.

## Compatibility boundary

The branch name identifies the userspace target. Kernel development starts
from the LineageOS commit above. Keep the stock kernel configuration available
for regression tests and isolate any Gingerbread-specific settings in a
separate configuration fragment.

- **Execution:** use ARM64 compatibility mode for ARM32 executables. Validate
  the original linker, Bionic and Dalvik before changing runtime code.
- **IPC:** compare the Binder ABI used by each endpoint, including object
  sizes and offsets. Any protocol 7 support must leave protocol 8 working
  for clients that require it.
- **Hardware:** retain the V60 display and KGSL drivers. Validate buffer
  allocation, display and touch independently of GPU acceleration.

## Validation plan

1. Reproduce the upstream kernel, device trees and required modules. Confirm
   early boot and USB diagnostics on the target hardware.
2. Exercise static and dynamically linked ARM32 binaries, then verify Bionic
   and Dalvik against the running kernel.
3. Check Binder transaction layouts, service registration and file descriptor
   passing. Gingerbread expects Binder protocol 7. The default kernel ABI
   uses protocol 8. Verify both the protocol and the data structures.
4. Test ashmem, logging, display buffers and touch input before attempting
   hardware-accelerated rendering through KGSL.

## Attribution and license

This work builds on the Linux kernel and the LG SM8250 device support
maintained by LineageOS and its contributors. See [COPYING](COPYING) and
[LICENSES](LICENSES/) for license terms. The original [kernel README](README)
and [documentation](Documentation/) remain available.
