# KV260

Collection of PetaLinux and Vivado 2023.1 projects for reference on the KV260 demo board.

## Projects

### PetaLinux

[PetaLinux](Petalinux) is a common PetaLinux project.

Typical build flow:

```bash
petalinux-build
```

Package the WIC image:

```bash
petalinux-package --wic \
  --wks ../Utils/rootfs.wks \
  --bootfiles "boot.scr Image system.dtb"
```

### Utils

`Utils` contains commonly used PetaLinux utilities for booting and packaging, including the root filesystem WKS file, DTS generation, JTAG booting, QSPI booting, and timestamp conversion.

### IIC_PMOD

`IIC_PMOD` is a common hardware project that provides I2C connectivity on HDA14 and HDA13.

The [PMOD](Petalinux/project-spec/meta-user/recipes-firmware/pmod) hardware project tested the pin mapping.

### Vitis

`Vitis` contains test builds used to confirm that the hardware is working.

