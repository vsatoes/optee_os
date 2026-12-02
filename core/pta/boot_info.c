// SPDX-License-Identifier: BSD-2-Clause
/*
 * Copyright (c) 2026, BayLibre
 */

#include <assert.h>
#include <compiler.h>
#include <config.h>
#include <inttypes.h>
#include <kernel/panic.h>
#include <kernel/pseudo_ta.h>
#include <kernel/tee_ta_manager.h>
#include <kernel/ts_manager.h>
#include <pta_boot_info.h>
#include <string.h>
#include <tee_api_defines.h>
#include <tee_api_defines_extensions.h>
#include <trace.h>
#include <util.h>

#define PTA_NAME "boot_info.pta"

static_assert(sizeof(struct pta_boot_info) == PTA_BOOT_INFO_SIZE);

/* The only TA that can get the boot info */
static const TEE_UUID keymint_uuid = CFG_BOOT_INFO_PTA_KEYMINT_UUID;

enum boot_info_state {
	BOOT_INFO_UNSET,
	BOOT_INFO_SET,
	BOOT_INFO_SEALED_EMPTY,
};

/*
 * Per guest with CFG_NS_VIRTUALIZATION, as all the core's .data and .bss.
 * No lock: the framework runs one command at a time, the PTA is not
 * TA_FLAG_CONCURRENT.
 */
static enum boot_info_state boot_info_state;
static struct pta_boot_info boot_info;

static bool buf_is_zero(const void *buf, size_t len)
{
	const uint8_t *b = buf;
	size_t i = 0;

	assert(b || !len);

	for (i = 0; i < len; i++)
		if (b[i])
			return false;

	return true;
}

static bool boot_info_is_valid(const struct pta_boot_info *bi)
{
	bool locked = bi->flags & PTA_BOOT_INFO_FLAG_LOCKED;
	bool key_is_zero = buf_is_zero(bi->verified_boot_key,
				       sizeof(bi->verified_boot_key));

	/* Unknown version, flags or reserved: from a newer bootloader */
	if (bi->version != PTA_BOOT_INFO_VERSION)
		return false;
	if (bi->flags & ~PTA_BOOT_INFO_FLAG_LOCKED)
		return false;
	if (!buf_is_zero(bi->reserved, sizeof(bi->reserved)))
		return false;

	switch (bi->verified_boot_state) {
	case PTA_BOOT_INFO_STATE_GREEN:
	case PTA_BOOT_INFO_STATE_YELLOW:
		return locked && !key_is_zero;
	case PTA_BOOT_INFO_STATE_ORANGE:
		return !locked && key_is_zero;
	case PTA_BOOT_INFO_STATE_RED:
		/* Locked or not, but no key when unlocked */
		return locked || key_is_zero;
	default:
		return false;
	}
}

static TEE_Result open_session(uint32_t param_types __unused,
			       TEE_Param params[TEE_NUM_PARAMS] __unused,
			       void **sess_ctx __unused)
{
	struct tee_ta_session *s = to_ta_session(ts_get_current_session());
	uint32_t login = s->clnt_id.login;

	switch (login) {
	case TEE_LOGIN_REE_KERNEL:
		/* The bootloader */
		return TEE_SUCCESS;
	case TEE_LOGIN_TRUSTED_APP:
		/* Only the KeyMint TA */
		if (!memcmp(&s->clnt_id.uuid, &keymint_uuid,
			    sizeof(keymint_uuid)))
			return TEE_SUCCESS;
		break;
	default:
		/* Other normal world clients: development only */
		if (IS_ENABLED(CFG_BOOT_INFO_PTA_SET_FROM_REE)) {
			IMSG("Boot info session from the normal world, login %#"
			     PRIx32, login);
			return TEE_SUCCESS;
		}
	}

	return TEE_ERROR_ACCESS_DENIED;
}

static TEE_Result cmd_set(uint32_t param_types,
			  TEE_Param params[TEE_NUM_PARAMS])
{
	uint32_t exp_pt = TEE_PARAM_TYPES(TEE_PARAM_TYPE_MEMREF_INPUT,
					  TEE_PARAM_TYPE_NONE,
					  TEE_PARAM_TYPE_NONE,
					  TEE_PARAM_TYPE_NONE);
	struct pta_boot_info bi = { };

	if (param_types != exp_pt || !params[0].memref.buffer ||
	    params[0].memref.size != sizeof(bi))
		return TEE_ERROR_BAD_PARAMETERS;

	/* Check a copy: the normal world can change the shared buffer */
	memcpy(&bi, params[0].memref.buffer, sizeof(bi));
	if (!boot_info_is_valid(&bi))
		return TEE_ERROR_BAD_PARAMETERS;

	switch (boot_info_state) {
	case BOOT_INFO_UNSET:
		boot_info = bi;
		boot_info_state = BOOT_INFO_SET;
		return TEE_SUCCESS;
	case BOOT_INFO_SET:
		if (memcmp(&boot_info, &bi, sizeof(bi)))
			return TEE_ERROR_ACCESS_CONFLICT;
		return TEE_SUCCESS;
	case BOOT_INFO_SEALED_EMPTY:
		return TEE_ERROR_BAD_STATE;
	default:
		panic();
	}
}

static TEE_Result cmd_get(uint32_t param_types,
			  TEE_Param params[TEE_NUM_PARAMS])
{
	uint32_t exp_pt = TEE_PARAM_TYPES(TEE_PARAM_TYPE_MEMREF_OUTPUT,
					  TEE_PARAM_TYPE_NONE,
					  TEE_PARAM_TYPE_NONE,
					  TEE_PARAM_TYPE_NONE);

	if (param_types != exp_pt)
		return TEE_ERROR_BAD_PARAMETERS;

	/* A size query does not seal */
	if (params[0].memref.size < sizeof(boot_info)) {
		params[0].memref.size = sizeof(boot_info);
		return TEE_ERROR_SHORT_BUFFER;
	}

	if (!params[0].memref.buffer)
		return TEE_ERROR_BAD_PARAMETERS;

	if (boot_info_state != BOOT_INFO_SET) {
		boot_info_state = BOOT_INFO_SEALED_EMPTY;
		return TEE_ERROR_ITEM_NOT_FOUND;
	}

	memcpy(params[0].memref.buffer, &boot_info, sizeof(boot_info));
	params[0].memref.size = sizeof(boot_info);

	return TEE_SUCCESS;
}

static TEE_Result invoke_command(void *sess_ctx __unused, uint32_t cmd_id,
				 uint32_t param_types,
				 TEE_Param params[TEE_NUM_PARAMS])
{
	struct tee_ta_session *s = to_ta_session(ts_get_current_session());
	/*
	 * open_session() lets in no other TA: a TA caller is the KeyMint TA,
	 * which can only GET, any other caller is the REE, which can only SET
	 */
	bool from_keymint_ta = s->clnt_id.login == TEE_LOGIN_TRUSTED_APP;

	switch (cmd_id) {
	case PTA_BOOT_INFO_CMD_SET:
		if (from_keymint_ta)
			return TEE_ERROR_ACCESS_DENIED;
		return cmd_set(param_types, params);
	case PTA_BOOT_INFO_CMD_GET:
		if (!from_keymint_ta)
			return TEE_ERROR_ACCESS_DENIED;
		return cmd_get(param_types, params);
	default:
		return TEE_ERROR_NOT_IMPLEMENTED;
	}
}

pseudo_ta_register(.uuid = PTA_BOOT_INFO_UUID, .name = PTA_NAME,
		   .flags = PTA_DEFAULT_FLAGS,
		   .open_session_entry_point = open_session,
		   .invoke_command_entry_point = invoke_command);
