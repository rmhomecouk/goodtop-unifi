#define MACHINE_CHIPSET RTL8373
#define MACHINE_POE_CHIP RTL8238C
#define MACHINE_UNIFI_MODEL USWED37
// The Makefile reads the three names above from this file; the included PCB
// source supplies the definitions.
#include "2M_PCB51_ML_V1_1.c"

// One PSE controller on the PoE daughterboard, at 0x20 (ports 1-4) and 0x21
// (ports 5-8) on I2C bus 0. The switch comes with one of two daughterboards:
// StandardPOE8-SKY-V1.3 (RTL8238C) or StandardPOE8-V1.0 (RTL8238B). The driver
// sends each chip the image it asks for. The channel order is the one in the
// init table of the vendor firmware; it was run on both daughterboards with
// the RTLPlayground PoE driver (pull request 712), not with this build.
__code const struct poe_cfg poe_cfg = {
	.i2c_bus = I2CBUS(GPIO47_I2C_SDA0, GPIO46_I2C_SCL0),
	.i2c_dev_addr_base = 0x20,
	.port_map = {
		POE_PORT(0, 3), POE_PORT(0, 2), POE_PORT(0, 1), POE_PORT(0, 0),
		POE_PORT(1, 0), POE_PORT(1, 1), POE_PORT(1, 2), POE_PORT(1, 3),
	},
};
