# Redmi Note 11 4G · Linux 6.18 diagnostic archive

> [!CAUTION]
> **Do not flash these images to a phone.** They run a memory-only test and request a restart after 30 seconds. Overwriting Android or recovery can cause a boot loop and loss of recovery access.
>
> **ห้ามแฟลชลงโทรศัพท์** ไฟล์ชุดนี้ใช้ทดสอบในหน่วยความจำและสั่งรีสตาร์ตเมื่อครบ 30 วินาที หากเขียนทับ Android หรือ recovery เครื่องอาจบูตวนจนเข้า recovery ไม่ได้

## Read the result

Open `qemu.log` and look for `SPES PROBE | Linux 6.18 | initramfs reached`. This confirms that the kernel reached the test program on a virtual ARM64 machine. The phone’s bootloader, display, battery and storage have not been validated.

เปิด `qemu.log` แล้วค้นหา `initramfs reached` ข้อความนี้ยืนยันว่าเครื่องจำลองบูตถึงโปรแกรมทดสอบแล้ว ยังยืนยันการบูตบนเครื่องจริงไม่ได้

## Verify the files

Extract the archive and run this command inside the directory containing `SHA256SUMS`. For a local build, use `linux-6.18/probe/`.

```bash
sha256sum -c SHA256SUMS
```

Each listed file should report `OK`. This compares the payloads with the included hashes. The images have no Android Verified Boot signature.

| File | Purpose |
| --- | --- |
| `qemu.log` and `kernel.config` | Boot output and the kernel configuration used for this run |
| `Image.gz` and `initramfs.cpio.gz` | Compressed kernel and the small test filesystem |
| `sm6225-xiaomi-spes-sm5602.dtb` | Device tree built for the target board. QEMU uses its own tree |
| `spes-6.18-probe-v2.img` | Standalone v2 container for checking the image layout |
| `boot-spes-probe.img` and `vendor_boot-spes-probe.img` | v3 pair with an empty vendor ramdisk |
| `layout.txt` | v3 section sizes, partition limits and address differences from the reference board |
| `header.txt`, `boot-header.txt`, `vendor-header.txt` | Header information from the unpacked images |

The offsets are experimental. This archive contains no Android installer, matching DTBO or vendor firmware. See the [project and test results](https://github.com/game6789y-wq/Kernel-6.18-redmi-note-11-4g-) for current progress.
