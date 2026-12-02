// SPDX-License-Identifier: BSD-2-Clause
/*
 * Copyright (c) 2026, BayLibre
 */

#include <assert.h>
#include <compiler.h>
#include <config.h>
#include <ctype.h>
#include <inttypes.h>
#include <kernel/panic.h>
#include <kernel/pseudo_ta.h>
#include <kernel/tee_ta_manager.h>
#include <kernel/ts_manager.h>
#include <printk.h>
#include <pta_boot_info.h>
#include <string.h>
#include <tee_api_defines.h>
#include <tee_api_defines_extensions.h>
#include <trace.h>
#include <util.h>

#define PTA_NAME "boot_info.pta"

#define UUID_STR_LEN 36

static_assert(sizeof(struct pta_boot_info) == 96);

/* Space-separated UUIDs of the TAs that can get the boot info */
static const char allowed_ta_uuids[] = TO_STR(CFG_BOOT_INFO_PTA_TA_UUIDS);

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

static uint32_t caller_login(void)
{
	return to_ta_session(ts_get_current_session())->clnt_id.login;
}

static bool caller_can_set(void)
{
	uint32_t login = caller_login();

	if (login == TEE_LOGIN_REE_KERNEL)
		return true;

	/* Development only, see CFG_BOOT_INFO_PTA_SET_FROM_REE */
	if (IS_ENABLED(CFG_BOOT_INFO_PTA_SET_FROM_REE) &&
	    login != TEE_LOGIN_TRUSTED_APP) {
		IMSG("Boot info set from the normal world, login %#" PRIx32,
		     login);
		return true;
	}

	return false;
}

static bool ta_is_allowed(const TEE_UUID *uuid)
{
	char str[UUID_STR_LEN + 1] = { };
	const char *p = allowed_ta_uuids;
	size_t len = 0;
	size_t i = 0;

	snprintk(str, sizeof(str), "%pUl", (void *)uuid);

	while (*p) {
		len = 0;
		while (p[len] && p[len] != ' ')
			len++;

		if (len == UUID_STR_LEN) {
			for (i = 0; i < len; i++)
				if (tolower(p[i]) != str[i])
					break;
			if (i == len)
				return true;
		}

		p += len;
		while (*p == ' ')
			p++;
	}

	return false;
}

static bool key_is_zero(const struct pta_boot_info *bi)
{
	uint8_t acc = 0;
	size_t i = 0;

	for (i = 0; i < sizeof(bi->verified_boot_key); i++)
		acc |= bi->verified_boot_key[i];

	return !acc;
}

static bool boot_info_is_valid(const struct pta_boot_info *bi)
{
	bool locked = bi->flags & PTA_BOOT_INFO_FLAG_LOCKED;
	size_t i = 0;

	if (bi->version != PTA_BOOT_INFO_VERSION ||
	    bi->flags & ~PTA_BOOT_INFO_FLAG_LOCKED)
		return false;

	for (i = 0; i < ARRAY_SIZE(bi->reserved); i++)
		if (bi->reserved[i])
			return false;

	/* The KeyMint RootOfTrust: no key when unlocked */
	if (!locked && !key_is_zero(bi))
		return false;

	switch (bi->verified_boot_state) {
	case PTA_BOOT_INFO_STATE_GREEN:
	case PTA_BOOT_INFO_STATE_YELLOW:
		return locked && !key_is_zero(bi);
	case PTA_BOOT_INFO_STATE_ORANGE:
		return !locked;
	case PTA_BOOT_INFO_STATE_RED:
		return true;
	default:
		return false;
	}
}

static TEE_Result open_session(uint32_t param_types __unused,
			       TEE_Param params[TEE_NUM_PARAMS] __unused,
			       void **sess_ctx __unused)
{
	struct tee_ta_session *s = to_ta_session(ts_get_current_session());

	if (s->clnt_id.login == TEE_LOGIN_TRUSTED_APP &&
	    !ta_is_allowed(&s->clnt_id.uuid))
		return TEE_ERROR_ACCESS_DENIED;

	return TEE_SUCCESS;
}

static TEE_Result cmd_set(uint32_t param_types,
			  TEE_Param params[TEE_NUM_PARAMS])
{
	uint32_t exp_pt = TEE_PARAM_TYPES(TEE_PARAM_TYPE_MEMREF_INPUT,
					  TEE_PARAM_TYPE_NONE,
					  TEE_PARAM_TYPE_NONE,
					  TEE_PARAM_TYPE_NONE);
	struct pta_boot_info bi = { };

	if (!caller_can_set())
		return TEE_ERROR_ACCESS_DENIED;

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

	if (caller_login() != TEE_LOGIN_TRUSTED_APP)
		return TEE_ERROR_ACCESS_DENIED;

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
	switch (cmd_id) {
	case PTA_BOOT_INFO_CMD_SET:
		return cmd_set(param_types, params);
	case PTA_BOOT_INFO_CMD_GET:
		return cmd_get(param_types, params);
	default:
		return TEE_ERROR_NOT_IMPLEMENTED;
	}
}

pseudo_ta_register(.uuid = PTA_BOOT_INFO_UUID, .name = PTA_NAME,
		   .flags = PTA_DEFAULT_FLAGS,
		   .open_session_entry_point = open_session,
		   .invoke_command_entry_point = invoke_command);
