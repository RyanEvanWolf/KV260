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

### BMP180 Demo

The BMP180 demo uses the IIC_PMOD AXI-IIC hardware with a BMP180 sensor connected over I2C. It consists of:

- [BMP180 firmware](Petalinux/project-spec/meta-user/recipes-firmware/bmp180), which loads the hardware and configures the I2C controller as a single master.
- [BMP180 userspace polling app](Petalinux/project-spec/meta-user/recipes-apps/bmp180-poll), which reads the sensor ID and reports temperature, pressure, and altitude.

Load the firmware, then run the polling app:

```bash
xmutil loadapp bmp180
bmp180-poll
```

### MPU6050 Demo

The MPU6050 demo uses the IIC_PMOD AXI-IIC hardware with an MPU6050 connected over I2C. It consists of:

- [MPU6050 firmware](Petalinux/project-spec/meta-user/recipes-firmware/mpu6050), which loads the hardware and I2C device tree overlay.
- [MPU6050 kernel driver](Petalinux/project-spec/meta-user/recipes-modules/mpu6050-drv), which provides access to the sensor registers.
- [MPU6050 userspace demo](Petalinux/project-spec/meta-user/recipes-apps/mpu6050-demo), which reads and reports temperature, gyroscope, and accelerometer values.

Load the firmware and kernel module, then run the demo:

```bash
xmutil loadapp mpu6050
insmod /lib/modules/6.1.5-xilinx-v2023.1/extra/mpu6050.ko
mpu6050-demo
```

### Vitis

`Vitis` contains test builds used to confirm that the hardware is working.

