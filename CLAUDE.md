# CLAUDE.md

For anyone, human or AI assistant, about to change a kernel here. `AGENTS.md` is a symlink to this
file.

The branch `openipc` holds only this file and the README. **Each SoC family has a branch of its own,
`<vendor>-<family>`**, with its own kernel version, and a pull request goes to that branch. The
[firmware][firmware] downloads the branch as a tarball, so a merge reaches every camera of the family
with the next nightly build. Nobody can walk up to most of those cameras: a kernel that does not boot
is a dead camera.

Kernel configs of the boards are in the firmware, `br-ext-chip-<vendor>/board/<family>/`. An option
that is new here does nothing until it is set there.

## What every kernel branch must have

A plain vendor or mainline kernel has none of this. Check the list when you add a branch or move a
family to a newer kernel; each item was once missing somewhere. Take the code from the branch
nearest in version. The pull requests are examples to copy from.

| What | Why | Examples |
| --- | --- | --- |
| Split NOR layout | finds kernel and rootfs wherever they are | #270, #443; 7.x: #921 |
| `dtoverlay=` | one image for boards that differ in a few pins | #859, #888; 7.x: #937 |
| Unknown NOR sized by SFDP, then JEDEC ID | a new flash chip must not stop the boot | #598, #620; 7.x: #950 |
| Unknown SPI NAND from the shared table, then ONFI | the same | #645; 7.x: #948, #950 |
| Write protection cleared at probe | vendors lock the flash; writes then "succeed" and change nothing | #679 with #769, #801, #819; 7.x: #995 |
| NOR over 16 MiB at full size, and `reboot` works | the boot ROM sends 3-byte addresses | #835, #871 |
| Flash clock and width limits | bad boards and cheap chips | #516, #541, #641 |
| Root mounted as the filesystem it holds | trying every filesystem can crash | #215 |
| overlayfs reports readdir errors and syncs the upper directory | lost settings | #181, #182 |

### Split NOR layout (mtdsplit)

`firmware.bin` is the uImage, then the squashfs at the next 64 KB. The kernel reads the uImage header
and makes `kernel`, `rootfs` and `rootfs_data` from one `firmware` partition.

- Kernels up to 6.x: `drivers/mtd/split_layout.c`. 7.x: `drivers/mtd/parsers/parser_openipc_uimage.c`,
  `CONFIG_MTD_PARSER_OPENIPC_UIMAGE`, `compatible = "openipc,uimage-firmware"`.
- **There is no 2048 KB limit for the kernel.** Only the whole image is bounded. Do not move drivers to
  modules to fit an old slot.
- Look for the image where the boot arguments put it, then at 0x50000, then at every 64 KB: a vendor's
  boot loader can have another size (#443).
- Never write only a kernel of another size to a camera. The rootfs is no longer where the kernel
  looks for it, and the camera does not boot.
- **The erase size must not change.** The JFFS2 with the owner's settings was written for it. Ingenic's
  older T series kernels erase 32 KB at a time, most others 64 KB. Compare `cat /proc/mtd` of the old
  and the new kernel.

### dtoverlay=

- `CONFIG_OF_DTOVERLAY`, `drivers/of/dtoverlay.c` and its hooks in `drivers/of/fdt.c`. Overlays are in
  `arch/<arch>/boot/dts/openipc-overlays/<name>.dtso`. The owner picks one with
  `fw_setenv dtoverlay <name>`.
- A kernel with a device tree has it from its first pull request. The firmware's
  `check-dtoverlay.py` fails otherwise.
- If the platform changes its tree early in boot (memory, boot arguments), do it again after an overlay
  or a whole board tree was applied.
- A pin, clock or mode that one board needs is an overlay, not a change of the family's tree. How to
  write one: [the firmware's CLAUDE.md][fw-claude].

### SPI NOR

- A chip in no table: size from its SFDP; without SFDP, from the third ID byte as U-Boot does
  (0x14-0x1c is 2^n bytes, 0x20-0x22 is 64-256 MiB).
- Where the same controller can have a SPI NAND, size an unknown NOR by SFDP only. A NAND's ID can look
  like a NOR's (#742, #764).
- Clear the write protection of **every** chip, also of an unknown one. The registers differ by maker,
  so copy the code with all its corrections (#995 on 7.x) and do not write your own:
  - On Macronix the second status byte is the configuration register, with the dummy cycles in it. A
    Winbond-style two-byte write breaks reading.
  - Some chips take exactly one byte per command and ignore two (#801, #819).
  - Keep the quad enable bit, which is in SR1 or SR2.
  - 0xff from a status register means that nothing answered. Write nothing.
- Before a reboot, a chip over 16 MiB goes back to 3-byte addresses and the first bank.

### SPI NAND

- The shared table is `include/linux/mtd/openipc-spinand.h`. It is generated in OpenIPC/u-boot
  (`shared/gen-spinand.py`). Add a chip there and copy the file; do not edit it here.
- A chip in neither table: read its ONFI parameter page and check the CRC.
- Chips with two planes need the plane bit in the column once, not twice (#951).
- Never guess how ECC status is encoded. Wrong, it hides bad data or reports good data as bad.

### Flash clock and width

- `OPENIPC_FLASH_READ_HZ` 50 MHz, `OPENIPC_FLASH_WRITE_HZ` 25 MHz, `CONFIG_OPENIPC_FLASH_WIDTH` 1. With
  a device tree, the same by `spi-max-frequency` and `spi-rx-bus-width`.
- **Do not turn on quad reads.** They use the WP# and HOLD# pins, which many boards wire to something
  else.
- At 50 MHz use the fast read command. The plain one (0x03) is too slow on many chips.

## Size and RAM

The list of options to turn off, with measured gains, and of what must stay (NFS, crash dumps, swap
and zram, `KALLSYMS`, IPv6) is in [the firmware's CLAUDE.md][fw-claude], "Keep a kernel small in flash
and RAM". Do not patch code out of the kernel for size.

## Before you open a pull request

- Build with the firmware's config and toolchain for the family, not only with a defconfig.
- Boot it in [qemu-bench][qemu-bench] with a whole firmware image: login, network, a file in
  `rootfs_data` that is still there after a reboot, and `reboot` itself.
- For a flash change also test a chip in no table, a locked chip, and one over 16 MiB if the driver
  supports it. Run the old kernel too: the test must fail there.
- Say in the description what ran on a camera, what only in QEMU, and what only compiled.
- The same fault is often in other families. Name the branches you checked; one pull request for each.
- A new branch starts as the unmodified source in a base branch. The port is a pull request on top, so
  that it can be read. Add the branch to the README.

[firmware]: https://github.com/OpenIPC/firmware
[fw-claude]: https://github.com/OpenIPC/firmware/blob/master/CLAUDE.md
[qemu-bench]: https://github.com/OpenIPC/qemu-bench
