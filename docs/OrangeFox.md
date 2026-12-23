# Linux 6.18.0-spes-alpha.2 for OrangeFox

**รุ่นทดสอบเฉพาะ Redmi Note 11 4G รหัส `spes` บอร์ด SM5602 (0x40022) เท่านั้น** ยังไม่มีผลบูต Android หรือ OrangeFox บนโทรศัพท์จริง การสลับไปสล็อตที่แก้ไขอาจทำให้บูตไม่ขึ้นหรือเข้า Recovery ในสล็อตนั้นไม่ได้

## เริ่มจากไฟล์ Check

1. สำรองข้อมูลสำคัญและเก็บอิมเมจเดิมของทั้งสองสล็อตไว้นอกโทรศัพท์ ถ้ายังไม่มีวิธีกลับสู่สล็อตเดิมผ่านคอมพิวเตอร์ ให้ใช้เฉพาะไฟล์ Check
2. ตรวจค่า SHA-256 ของไฟล์กับ `SHA256SUMS` แล้วเปิด OrangeFox เลือก ZIP ที่ลงท้ายด้วย `Check.zip` แยกไฟล์เดียว ตัวตรวจจะอ่านข้อมูลเครื่องและจำลองการเปลี่ยนเคอร์เนลใน RAM โดยไม่เขียนพาร์ทิชัน ถ้าเห็น `STOP` ให้หยุดและเก็บข้อความนั้นไว้ อย่าข้ามการตรวจ
3. `CHECK PASSED` ยืนยันเฉพาะเงื่อนไขการติดตั้ง หากต้องการทดสอบบนเครื่องสำรองและยอมรับความเสี่ยง ให้เลือก `Install-Inactive.zip` แยกต่างหาก โปรแกรมจะแสดงสล็อตปัจจุบันและปลายทางก่อนเขียนเฉพาะ `boot` ของอีกสล็อต ไม่สลับสล็อตให้และไม่รีบูต การบูตตามปกติจึงยังใช้เคอร์เนลเดิม
4. หากต้องการย้อนกลับ ให้เข้า OrangeFox จากสล็อตเดิมก่อน จากนั้นเลือก `Restore-Inactive.zip` รุ่นเดียวกัน โปรแกรมจะตรวจและคืนไฟล์สำรองของอีกสล็อต ห้ามล้างข้อมูลหรือลบโฟลเดอร์สำรอง ไม่ต้องแฟลชไฟล์ดิบ ไม่ต้อง Wipe และไม่ต้องแก้ `vbmeta`

## What the three ZIPs do

| File suffix | Result |
| --- | --- |
| **Check.zip** | Reads the live board, boot metadata and both slots. Rebuilds the inactive boot image in memory only. |
| **Install-Inactive.zip** | Saves the full inactive boot partition and verifies the backup, replaces its kernel, then reads back every byte. A write or readback error triggers a rollback attempt. |
| **Restore-Inactive.zip** | From the original slot, verifies the original boot, current recovery and vendor pair against the backup before restoring the inactive boot. Refuses unrelated changes. |

When running on A, the only boot target is `boot_b` and the backup is `/data/spes-alpha2-boot_b/`. On B, these become `boot_a` and `/data/spes-alpha2-boot_a/`. Keep the private folder with both `boot.img` and `state.bin`. The installer will never replace an existing backup. A power loss during a write can still leave the target unusable.

## Eligibility

- Physical `spes` without NFC, SM6225, SM5602 fuel gauge and board ID `0x40022`. Other `spes` boards and `spesn` are excluded.
- Already unlocked bootloader. OrangeFox must expose the live FDT, device and slot properties, battery capacity, and `bootctl` with the boot HAL 1.2 queries. The current slot must be marked successful, also selected for next boot, with no OTA merge pending.
- At least 50% battery. Mount the real ext4 or F2FS `/data` with at least 192 MiB free. Keep a separate off-device backup and a tested route back to the original slot.
- A/B with 128 MiB boot, 96 MiB vendor_boot and 24 MiB dtbo per slot. Both vendor_boot copies and both DTBO copies must match. Android v3 headers, reference offsets, gzip kernels, populated ramdisks and matching boot OS fields are required. The target boot must be unsigned and zero-padded. Extra data such as an AVB footer stops installation. No AVB settings are changed.

## Scope of testing

The kernel carries its SM5602 device tree. For supported downstream trees it imports the firmware memory map, fixed reservations, command line and initrd addresses. The bootloader still gets its original vendor_boot and DTBO. The recovery ZIP keeps the target ramdisk and header fields other than kernel length.

The release workflow checks the five kernel profiles, exercises failure and recovery paths on files, and runs the three ARM64 update binaries from the ZIPs on a disposable GPT disk under QEMU with simulated recovery properties. The test checks the staged kernel and compares the six boot-related partitions after restore. It cannot verify Xiaomi bootloader acceptance, real storage, charging, touch, display, wireless firmware, OrangeFox compatibility or an Android userspace. No ROM build has been validated. The rear camera and unverified speaker amplifiers remain disabled.

Use the ZIPs only in a compatible custom recovery, one at a time. Keep automatic recovery reinstallation and other queued operations off. No ZIP activates a slot, formats a partition, or writes vendor_boot, dtbo, vbmeta or the running boot. If a check fails, keep the original slot selected. Share the STOP line and the ROM version for diagnosis. Keep raw backups and personal device details private.

The raw files and corresponding patched source are for developers. See `README.md` in the release assets and `recovery/build.sh` in the tag. The kernel build revision and packaging revision are recorded separately in `build.txt`.
