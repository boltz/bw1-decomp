#ifndef BW1_DECOMP_DESIRE_FUNCTIONS_INCLUDED_H
#define BW1_DECOMP_DESIRE_FUNCTIONS_INCLUDED_H

#include <assert.h>
#include <stdint.h> /* For uint8_t */

#include <chlasm/Enum.h> /* For TOWN_DESIRE_INFO_LAST */

#include "TownDesire.h"

class DesireFunctions
{
public:
	char*                          Name;
	uint8_t                        field_0x4[0xc];
	TownDesireCalculation          CalculateDesire;
	TownDesireAmount               CalculateActualAmount;
	TownDesireAmount               CalculateDesiredAmount;
	uint8_t                        field_0x40[0x10];
	TownDesireVillagerModification GetVillagerModification;
	uint8_t                        field_0x60[0x8];

	// Static data

	// BW1W120 00da32c8
	static DesireFunctions Infos[TOWN_DESIRE_INFO_LAST];

	// Static methods

	// BW1W120 inlined BW1M119 0105ffe0
	static DesireFunctions* GetInfo() { return Infos; }
};
static_assert(sizeof(DesireFunctions) == 0x68, "Data type is of wrong size");

#endif /* BW1_DECOMP_DESIRE_FUNCTIONS_INCLUDED_H */
