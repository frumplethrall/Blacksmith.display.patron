/*
 * Blacksmith/patrons/patron_display/include/p_display_contract.h
 * Sealed Pure-C11 API for Tier-1 Forge Subsystem "display.v1".
 *
 * ZERO Metal, AppKit, Win32, Vulkan, or legacy ring headers.
 * Exports strictly ONE subsystem getter: p_display_get_contract_v1().
 * Publishes versioned service P_DISPLAY_SERVICE_NAME ("display.v1") via bs_forge_lookup_service().
 */
#ifndef P_DISPLAY_CONTRACT_H
#define P_DISPLAY_CONTRACT_H

#include "bs_abi_patron_services.h"
#include "bs_forge_services_contract.h"

#ifdef __cplusplus
extern "C" {
#endif

const bs_forge_services_contract_v1_t *p_display_get_contract_v1(void);

#ifdef __cplusplus
}
#endif

#endif /* P_DISPLAY_CONTRACT_H */
