# Camera, audio, SIM and LTE checks

[Project](../README.md) · [ภาษาไทย](README.th.md) · [Build instructions](building.md)

Run `PROFILE=android-check bash build.sh` in a fresh checkout. No phone is needed. The test boots a virtual ARM64 machine, keeps the SM5602 device tree separate and never loads Xiaomi firmware. **Do not flash the diagnostic images.**

## Reading the results

[Board checks](../tests/phone-nodes.sh) compare each compiled device tree with its expected links and look up drivers in the linked kernel. The verified second stage launches a [temporary child process](../tests/phone-guest.c) for the following runtime checks. The parent requires a clean exit.

| Evidence in `qemu.log` | What the guest did |
| --- | --- |
| `PASS V4L2 vivid YUYV frame` | Negotiated a capture format, read a complete generated frame and checked for variation in luma. |
| `PASS ALSA Loopback S16_LE playback and capture` | Sent an 8 kHz mono ramp through the kernel loopback card and matched 256 consecutive samples. |
| `PASS QRTR simulated UIM SIM1 present SIM2 absent` | Discovered a local UIM service over QRTR, sent Get Card Status and decoded two synthetic slots. |
| `PASS QRTR simulated NAS LTE and WDS connected` | Read registration, packet attach, radio interface and packet service state from two more local services. |
| `PASS RMNET mux 7 UDP transmit to dummy0` | Created a kernel RMNET interface with mux ID 7, sent a UDP datagram to a documentation address and checked TX counters at both layers. |

These tests exercise Linux interfaces. Hardware results require an actual device running this kernel. The virtual machine has no cellular uplink or SIM.

## Camera

The [SM6225 CAMSS resources](../board/camera/camss-sm6225.h) use the 6.18 CSID/VFE 340 operations and three PHY paths. The driver requests the MX and CX domains required by the 460.8 MHz OPP before streaming. The [sensor patch](../board/patches/camera.patch) adapts the pinned S5KJN1 source to the 6.18 V4L2 and allocation APIs. The sensor checks chip ID 0x38e1. The kernel also builds the GC08A3 driver without assigning an unverified endpoint.

Only the [separate camera tree](../board/camera/sm6225-xiaomi-spes-camera.dts) connects the rear sensor to CCI0 and CSIPHY0. It models four data lanes, a 700 MHz link and three WL2866D supplies. The main DTB keeps CCI and CAMSS disabled. No camera DTB is packaged for a phone.

The [SM5602 overlay](https://github.com/mi-sdm680/android_kernel_xiaomi_sm6225/blob/509b23034d9742a69a6a80114f23e7a18f5a5cca/arch/arm64/boot/dts/vendor/qcom/spes-sm5602.dtsi) includes the Khaje IDP definitions. Its [camera description](https://github.com/mi-sdm680/android_kernel_xiaomi_sm6225/blob/509b23034d9742a69a6a80114f23e7a18f5a5cca/arch/arm64/boot/dts/vendor/qcom/camera/khaje-camera-sensor-idp.dtsi) agrees on MCLK0 GPIO 20, reset GPIO 18 and PMIC enable GPIO 26. It also references GPIOs 54 and 66 and specifies 19.2 MHz. The [spesn reference](https://github.com/GuidixX/kernel_xiaomi_sm6225-mainline/blob/b19df8dc65fe015a18b626b634d0750d66b41c33/arch/arm64/boot/dts/qcom/sm6225-xiaomi-spesn.dts) and the sensor driver use 24 MHz. Verify the fitted module, clock, I/O supply, sequencing, reset and physical CSI routing before powering it. Autofocus, flash, calibration, the other cameras and Android Camera HAL integration remain open.

## Audio

The board uses the QDSP6 APR services, LPASS RX/TX/VA macros, SoundWire and WCD9370. The SM6225 protection-domain mapping and LPASS matches follow the pinned [board kernel](https://github.com/GuidixX/kernel_xiaomi_sm6225-mainline/tree/b19df8dc65fe015a18b626b634d0750d66b41c33). The standalone codec sits at `/codec`, outside the MMIO bus. The playback path requests a 0 dB upper limit on the three RX digital volume controls.

The [downstream audio overlay](https://github.com/mi-sdm680/android_kernel_xiaomi_sm6225/blob/509b23034d9742a69a6a80114f23e7a18f5a5cca/arch/arm64/boot/dts/vendor/qcom/bengal-audio-overlay.dtsi) describes Awinic amplifiers at 0x58 and 0x5b. Their family name covers several chips. Keep those nodes disabled and off the card's auxiliary device list until their IDs, gain profiles and routing are known. Verify ADSP firmware, codec supplies, mic bias, jack detection, playback and recording on the phone. The source trees disagree about mic bias.

## SIM and LTE

The [Khaje SoC description](https://github.com/mi-sdm680/android_kernel_xiaomi_sm6225/blob/509b23034d9742a69a6a80114f23e7a18f5a5cca/arch/arm64/boot/dts/vendor/qcom/khaje.dtsi) identifies IPA 4.2 and level-high interrupts 257 and 259. The kernel includes MPSS PAS, GLINK, QRTR, the PD mapper, RMTFS shared memory, IPA and RMNET. The host checks the reserved regions and modem control links. The shared memory driver alone cannot supply the modem's remote filesystem.

The firmware paths still refer to SPESN. Firmware and RMTFS services are absent. Check memory reservations and firmware for the exact variant, then verify physical SIM state, carrier registration, APN and data on the phone. Android still needs its radio userspace. The status tool below cannot place calls, unlock a SIM, select a network or establish a session.

### Standalone status tool

Build and run the parser tests on a Linux host with GCC and Linux UAPI headers.

```bash
gcc -O2 -Wall -Wextra -Werror -Itools tests/test-radio.c tools/radio.c -o /tmp/test-radio
/tmp/test-radio
```

Build the optional status reader for an ARM64 Linux target with a running modem and accessible QRTR socket.

```bash
aarch64-linux-gnu-gcc -Os -static -Wall -Wextra -Werror tools/spes-radio.c tools/radio.c -o spes-radio
```

Run `./spes-radio NODE` with the numeric QRTR modem node from the device's service listing. The tool requests UIM, NAS and WDS status on that node and reports each unavailable service separately. Exit code 0 means all three queries returned valid replies. A disconnected modem can still return valid replies. Exit code 1 signals a failed query and 2 signals a usage error.

Only card presence, registration, LTE indication and data status are printed. The parser skips application identifiers and PIN fields and checks transaction, response type, message ID, lengths and result TLV. See [libqmi message definitions](https://github.com/linux-mobile-broadband/libqmi/tree/main/data) for the wire format.
