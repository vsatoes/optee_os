/* SPDX-License-Identifier: BSD-2-Clause */
/*
 * Copyright (c) 2026, BayLibre
 */

#ifndef __PTA_BOOT_INFO_H
#define __PTA_BOOT_INFO_H

#include <stdint.h>

/*
 * The boot info PTA holds the Root of Trust of Android KeyMint, which the
 * bootloader passes after verified boot.
 *
 * The first PTA_BOOT_INFO_CMD_SET or PTA_BOOT_INFO_CMD_GET seals it: a GET
 * before any SET seals it empty. Until then the REE kernel can set it, so the
 * bootloader must set it on every boot, locked or not, before it starts the
 * OS, as it locks the boot state of the AVB TA.
 *
 * Without CFG_NS_VIRTUALIZATION, it stays sealed until OP-TEE is reset. With
 * it, each guest has its own boot info, sealed until the guest is destroyed.
 *
 * Only the REE kernel, to set it, and the KeyMint TA, to get it, can open a
 * session, or any normal world client with CFG_BOOT_INFO_PTA_SET_FROM_REE:
 * opening one from another client fails with TEE_ERROR_ACCESS_DENIED.
 */
#define PTA_BOOT_INFO_UUID { 0x3d7b7b84, 0xe9e4, 0x4e20, \
		{ 0xb8, 0xce, 0x37, 0x53, 0x8c, 0xdc, 0x40, 0x45 } }

#define PTA_BOOT_INFO_VERSION		1

/* Size of struct pta_boot_info, the size of memref[0] of the commands */
#define PTA_BOOT_INFO_SIZE		96

/* Bit of struct pta_boot_info flags: the bootloader is locked */
#define PTA_BOOT_INFO_FLAG_LOCKED	(1U << 0)

/*
 * Values of struct pta_boot_info verified_boot_state: the AVB boot states,
 * numbered as the KeyMint VerifiedBootState
 */
#define PTA_BOOT_INFO_STATE_GREEN	0 /* Verified */
#define PTA_BOOT_INFO_STATE_YELLOW	1 /* SelfSigned, user-set key */
#define PTA_BOOT_INFO_STATE_ORANGE	2 /* Unverified, unlocked */
#define PTA_BOOT_INFO_STATE_RED		3 /* Failed, also RED_EIO */

/*
 * struct pta_boot_info - Boot info, PTA_BOOT_INFO_SIZE bytes, native byte
 * order, no padding
 * @version:		PTA_BOOT_INFO_VERSION
 * @flags:		PTA_BOOT_INFO_FLAG_LOCKED, other bits 0
 * @verified_boot_state: PTA_BOOT_INFO_STATE_*
 * @boot_patchlevel:	YYYYMMDD, com.android.build.boot.security_patch
 * @reserved:		0
 * @verified_boot_key:	SHA-256 of the vbmeta public key if locked, 0 if
 *			unlocked
 * @verified_boot_hash:	vbmeta digest, the bytes of androidboot.vbmeta.digest
 */
struct pta_boot_info {
	uint32_t version;
	uint32_t flags;
	uint32_t verified_boot_state;
	uint32_t boot_patchlevel;
	uint32_t reserved[4];
	uint8_t verified_boot_key[32];
	uint8_t verified_boot_hash[32];
};

/*
 * Set the boot info, and seal it
 *
 * Only the REE kernel (TEE_LOGIN_REE_KERNEL), such as the bootloader, can set
 * it, or any normal world client with CFG_BOOT_INFO_PTA_SET_FROM_REE, for
 * development only. Setting the same boot info again succeeds.
 *
 * GREEN and YELLOW need PTA_BOOT_INFO_FLAG_LOCKED and a non-zero key. ORANGE
 * needs the flag clear. Unlocked needs a zero key. RED is accepted locked or
 * unlocked.
 *
 * [in]     memref[0]        struct pta_boot_info
 *
 * Return codes:
 * TEE_SUCCESS
 * TEE_ERROR_ACCESS_DENIED - The session was not opened from the REE
 * TEE_ERROR_BAD_PARAMETERS - Incorrect parameters or boot info
 * TEE_ERROR_ACCESS_CONFLICT - Other boot info is already set
 * TEE_ERROR_BAD_STATE - Sealed empty by an earlier PTA_BOOT_INFO_CMD_GET
 */
#define PTA_BOOT_INFO_CMD_SET		0

/*
 * Get the boot info
 *
 * Only the KeyMint TA, CFG_BOOT_INFO_PTA_KEYMINT_UUID, can get it. If no boot
 * info is set, the PTA is sealed empty: a later PTA_BOOT_INFO_CMD_SET fails.
 *
 * [out]    memref[0]        struct pta_boot_info
 *
 * Return codes:
 * TEE_SUCCESS
 * TEE_ERROR_ACCESS_DENIED - The session was not opened by the KeyMint TA
 * TEE_ERROR_BAD_PARAMETERS - Incorrect parameters
 * TEE_ERROR_ITEM_NOT_FOUND - No boot info is set; the PTA is sealed empty
 * TEE_ERROR_SHORT_BUFFER - Output buffer too small, required size in
 *                          memref[0].size; the PTA is not sealed
 */
#define PTA_BOOT_INFO_CMD_GET		1

#endif /* __PTA_BOOT_INFO_H */
