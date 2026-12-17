# Bullhead (LG Nexus 5X) Android/Linux dual boot

This branch adds a staged Android/Linux dual-boot loader for the LG Nexus 5X
(Bullhead). It is based on the lk2nd `main` branch at the commit that added
Bullhead support (`6e9100b`) and is intended to be merged upstream eventually.

Unlike the usual lk2nd setup, where lk2nd itself is packed into an Android boot
image and then boots another image, this target replaces the whole boot flow.
The stock `boot` partition (32 MiB) is interpreted as a fixed layout:

| Offset       | Size      | Contents                                          |
|--------------|-----------|---------------------------------------------------|
| `0x00080000` | ...       | Android boot image (header v0)                    |
| `0x00dda000` | ...       | Linux boot image (header v0, gzip kernel + DTB)   |
| `0x01fff000` | `0x1000`  | Descriptor (see below)                            |

The descriptor page has the following format (all little endian):

```
0x00  "N5XDBT0\0"   magic
0x08  u32           version (0)
0x0c  u32           Linux image offset (must be 0x00dda000)
0x10  u32           Linux image length (multiple of 4096)
0x14  u32           CRC32 of the Linux image (IEEE, as in zlib)
0x18  zeros         reserved, must be zero
```

The first `0x2e000` bytes of the partition hold the lk2nd payload itself,
wrapped in an Android boot image header so the stock bootloader accepts it.

## Boot menu

On startup lk2nd shows a short menu on the continuous splash framebuffer:

```
Release keys, then tap
Volume Up: Linux
Volume Down: Android
No key: Linux in 3 seconds
```

- **Volume Up** selects Linux, **Volume Down** selects Android.
- Without a key Linux is started after a 3 second countdown that is redrawn
  on screen (`3`, `2`, `1`).
- A key is only accepted after all keys have been released for a few samples;
  both press and release are debounced. A press longer than 600 ms or a
  second, different key cancels the selection and falls back to Android.

## Boot image handling

The Linux slot is read **once**, in full, into the scratch buffer. Its CRC32
and boot header are validated on that same buffer, which the loader then
consumes directly. The CRC32 is computed with a 16-entry nibble lookup table
that produces the same results as a bit-wise implementation.

Any descriptor, read, CRC or header failure falls back to a fresh Android
load, so a broken Linux image does not prevent booting the device. Android is
always loaded from the partition through the unchanged boot image path.

The Linux handoff keeps lk2nd's device tree / command line handling (see
`lk2nd_init()`), so the kernel receives the same information as with a
regular lk2nd boot. lk2nd does not touch the USB PHY mux on this target;
the Linux USB driver is responsible for routing the PHY.

## Building

Follow the general [building instructions](building.md) for the tool chain
requirements. Then build this target with:

```
$ make TOOLCHAIN_PREFIX=arm-none-eabi- lk2nd-msm8994-bullhead-dualboot
```

The result is `build-lk2nd-msm8994-bullhead-dualboot/lk2nd.img`, an lk2nd
payload wrapped in an Android boot image header. It must be written to the
first `0x2e000` bytes of the `boot` partition; the Android and Linux images
and the descriptor follow behind it as described above.

The build was verified with `arm-none-eabi-gcc` 14.2 and produces identical
results from a clean checkout.

## Tested hardware

The layout and the loader have been tested on a Bullhead revision 10 board
(`qcom,board-id = <0x0a64 0>`). Other revisions may need a different DTS.

## Known limitations

- The on-screen countdown is redrawn synchronously. If a redraw takes longer
  than the 20 ms polling interval, a very short key press may be missed and
  the default (Linux) is booted instead.
- Only gzip-compressed Linux kernels are supported. The legacy
  `PATCHED_KERNEL_MAGIC` raw kernel format is rejected by the Linux loader.
- Verified boot (`VERIFIED_BOOT`, `VERIFIED_BOOT_2`) is not supported by this
  target; the build fails with an `#error` if it is enabled.
