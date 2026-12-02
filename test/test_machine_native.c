/* Actual Keeplink/DOTX board definitions with production SerDes mapping helpers.
 * This checks metadata/mapping only, not electrical reset timing or real links.
 */
#include <assert.h>
#include <stdio.h>
#include "machine.h"
#include "rtl837x_pins.h"
#include "unifi/uf_port.h"

extern const struct machine machine;

int main(void)
{
	assert(machine.isRTL8373);
	for (uint8_t front = 1; front <= 9; front++) {
		assert(machine.log_to_phys_port[front - 1] == front);
		assert(phys_to_log_port(front) == front - 1);
	}
	assert(phys_to_log_port(0) == -1);
	assert(phys_to_log_port(10) == -1);
	assert(phys_to_log_port(NOP) == -1);
	assert(port_to_sds(3) == 0);
	assert(port_to_sds(8) == 1);
	assert(port_to_sds(0) == -1);
	assert(port_to_sds_usage(3) == SDS_EPHY);
	assert(port_to_sds_usage(8) == SDS_SFP);
	assert(port_to_sds_usage(0) == SDS_NOT_A_SDS_PORT);
	assert(!is_slot_sfp(0) && is_slot_sfp(1));
	assert(machine.sds_settings[0].sds_settings_t.ephy.type == RTL8224);
#ifdef TEST_KEEPLINK
	assert(machine.sds_settings[0].sds_settings_t.ephy.reset_pin == GPIO30_ACL_BIT3_EN);
	assert(machine.sds_settings[1].sds_settings_t.sfp.pin_detect == GPIO38);
	assert(machine.reset_pin == GPIO48_I2C_SCL1);
#else
	assert(machine.sds_settings[0].sds_settings_t.ephy.reset_pin == GPIO_NA);
	assert(machine.sds_settings[1].sds_settings_t.sfp.pin_detect == GPIO30_ACL_BIT3_EN);
	assert(machine.reset_pin == GPIO_NA);
#endif
	assert(UF_PORT_DUMMY == 9 && UF_PORT_SFP == 10 && UF_POE_PORTS == 0);
	/* Same translation used after uf_hw excludes dummy9 and decrements port10. */
	assert(phys_to_log_port(UF_PORT_SFP - 1) == 8);
	puts("PASS: actual board, external PHY reset pin, SFP lane and UniFi10 mapping");
	return 0;
}
