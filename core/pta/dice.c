// SPDX-License-Identifier: BSD-2-Clause
/*
 * Copyright (c) 2026, EPAM Systems
 */

#include <compiler.h>
#include <kernel/pseudo_ta.h>
#include <pta_dice.h>
#include <tee_api_defines.h>

#define PTA_NAME "dice.pta"

static TEE_Result cmd_get_chain(uint32_t param_types,
				TEE_Param params[TEE_NUM_PARAMS] __unused)
{
	uint32_t exp_pt = TEE_PARAM_TYPES(TEE_PARAM_TYPE_MEMREF_OUTPUT,
					  TEE_PARAM_TYPE_NONE,
					  TEE_PARAM_TYPE_NONE,
					  TEE_PARAM_TYPE_NONE);

	if (param_types != exp_pt)
		return TEE_ERROR_BAD_PARAMETERS;

	return TEE_ERROR_BAD_STATE;
}

static TEE_Result cmd_sign(uint32_t param_types,
			   TEE_Param params[TEE_NUM_PARAMS])
{
	uint32_t exp_pt = TEE_PARAM_TYPES(TEE_PARAM_TYPE_MEMREF_INPUT,
					  TEE_PARAM_TYPE_MEMREF_OUTPUT,
					  TEE_PARAM_TYPE_NONE,
					  TEE_PARAM_TYPE_NONE);

	if (param_types != exp_pt ||
	    params[0].memref.size > PTA_DICE_SIGN_MAX_MESSAGE_SIZE)
		return TEE_ERROR_BAD_PARAMETERS;

	if (params[1].memref.size < PTA_DICE_SIGNATURE_SIZE) {
		params[1].memref.size = PTA_DICE_SIGNATURE_SIZE;
		return TEE_ERROR_SHORT_BUFFER;
	}

	return TEE_ERROR_BAD_STATE;
}

static TEE_Result cmd_get_lifecycle(uint32_t param_types,
				    TEE_Param params[TEE_NUM_PARAMS])
{
	uint32_t exp_pt = TEE_PARAM_TYPES(TEE_PARAM_TYPE_VALUE_OUTPUT,
					  TEE_PARAM_TYPE_NONE,
					  TEE_PARAM_TYPE_NONE,
					  TEE_PARAM_TYPE_NONE);

	if (param_types != exp_pt)
		return TEE_ERROR_BAD_PARAMETERS;

	params[0].value.a = 0;
	params[0].value.b = 0;

	return TEE_SUCCESS;
}

/*
 * The stub checks the parameters but not the caller, and gives every
 * client the default answers: DICE is unavailable, and the Life Cycle
 * state is not a production one.
 */
static TEE_Result invoke_command(void *sess_ctx __unused, uint32_t cmd_id,
				 uint32_t param_types,
				 TEE_Param params[TEE_NUM_PARAMS])
{
	switch (cmd_id) {
	case PTA_DICE_CMD_GET_CHAIN:
		return cmd_get_chain(param_types, params);
	case PTA_DICE_CMD_SIGN:
		return cmd_sign(param_types, params);
	case PTA_DICE_CMD_GET_LIFECYCLE:
		return cmd_get_lifecycle(param_types, params);
	default:
		return TEE_ERROR_NOT_IMPLEMENTED;
	}
}

pseudo_ta_register(.uuid = PTA_DICE_UUID, .name = PTA_NAME,
		   .flags = PTA_DEFAULT_FLAGS,
		   .invoke_command_entry_point = invoke_command);
