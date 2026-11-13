/* SPDX-License-Identifier: BSD-2-Clause */
/*
 * Copyright (c) 2026, EPAM Systems
 */

#ifndef __PTA_DICE_H
#define __PTA_DICE_H

/*
 * Any client can open a session. PTA_DICE_CMD_GET_CHAIN and
 * PTA_DICE_CMD_SIGN serve only DICE consumers, the TAs that OP-TEE's
 * platform code lists by UUID, for example Widevine and KeyMint (RKP);
 * other callers get TEE_ERROR_ACCESS_DENIED. PTA_DICE_CMD_GET_LIFECYCLE
 * serves any TA. A command the PTA does not have gives
 * TEE_ERROR_NOT_IMPLEMENTED.
 */
#define PTA_DICE_UUID { 0x1141f412, 0x0814, 0x4776, \
		{ 0xbe, 0x17, 0x2a, 0x13, 0xe8, 0x86, 0x02, 0xde } }

/* Size for ECDSA P-256 */
#define PTA_DICE_SIGNATURE_SIZE		64

/*
 * Largest message PTA_DICE_CMD_SIGN accepts
 *
 * The longest message a TA signs is the Sig_structure of an Android RKP
 * CSR: about 2.4 KB with 20 keys, the minimum an RKP HAL must support.
 * The 4096-byte limit leaves room for about 40 keys.
 */
#define PTA_DICE_SIGN_MAX_MESSAGE_SIZE	4096

/*
 * Largest chain PTA_DICE_CMD_GET_CHAIN returns
 *
 * A degenerated DICE chain, UDS_Pub and the TA's certificate, takes at
 * most 1102 bytes. In a full DICE chain each certificate takes about 500
 * bytes, so 4096 bytes hold UDS_Pub and about eight certificates.
 */
#define PTA_DICE_CHAIN_MAX_SIZE		4096

/* Bit mask of the flag in value[0].a of PTA_DICE_CMD_GET_LIFECYCLE */
#define PTA_DICE_LCS_PRODUCTION		0x1

/*
 * Get the caller's DICE certificate chain
 *
 * The chain is Android's DiceCertChain, as the RKP HAL defines it,
 * encoded in CBOR:
 *
 *   DiceCertChain = [
 *       PubKeyECDSA256,  ; UDS_Pub, a COSE_Key: EC2, P-256, ES256; x and y
 *                        ; are 32-byte big-endian byte strings
 *       + DiceChainEntry ; untagged COSE_Sign1, ES256, signed with the key
 *                        ; of the entry before it; its payload is a CWT
 *                        ; per the Android Profile for DICE
 *   ]
 *
 * The last entry certifies the caller's leaf key, the key
 * PTA_DICE_CMD_SIGN signs with. The entries before it, if any, certify
 * the layers from the first boot stage down to the caller, and their
 * number depends on the platform. A TA gets the same bytes on every call
 * while it stays loaded. Its leaf key stays the same across reboots as
 * long as its DICE inputs and those of the layers before it do: a new
 * binary, version or signing key of the TA gives it a new one.
 *
 * [out]    memref[0]        The DICE chain in CBOR encoding, at most
 *                           PTA_DICE_CHAIN_MAX_SIZE bytes; memref[0].size
 *                           is set to its length in bytes
 *
 * Return codes:
 * TEE_SUCCESS
 * TEE_ERROR_ACCESS_DENIED - The caller is not a DICE consumer
 * TEE_ERROR_BAD_PARAMETERS - Incorrect parameters
 * TEE_ERROR_BAD_STATE - DICE is unavailable
 * TEE_ERROR_GENERIC - A crypto, encoding or security processor error
 *                     while DICE derives the caller's chain
 * TEE_ERROR_OUT_OF_MEMORY - Not enough memory
 * TEE_ERROR_SHORT_BUFFER - Output buffer too small, required size in
 *                          memref[0].size
 */
#define PTA_DICE_CMD_GET_CHAIN		0x0

/*
 * Sign a message with the caller's leaf key
 *
 * The leaf key is the private key that matches the public key in the last
 * entry of the caller's chain. The PTA hashes the message with SHA-256 and
 * signs the digest with ECDSA P-256, COSE algorithm ES256. For a
 * COSE_Sign1 the caller passes the encoded Sig_structure (RFC 9052,
 * section 4.4) as the message.
 *
 * [in]     memref[0]        Message itself; its length is memref[0].size,
 *                           at most PTA_DICE_SIGN_MAX_MESSAGE_SIZE
 * [out]    memref[1]        Signature: r || s, each a 32-byte big-endian
 *                           integer, as COSE encodes ES256 (RFC 9053,
 *                           section 2.1); memref[1].size is set to
 *                           PTA_DICE_SIGNATURE_SIZE
 *
 * Return codes:
 * TEE_SUCCESS
 * TEE_ERROR_ACCESS_DENIED - The caller is not a DICE consumer
 * TEE_ERROR_BAD_PARAMETERS - Incorrect parameters or message too long
 * TEE_ERROR_BAD_STATE - DICE is unavailable
 * TEE_ERROR_GENERIC - A crypto, encoding or security processor error
 *                     while DICE derives the caller's leaf key or signs
 * TEE_ERROR_OUT_OF_MEMORY - Not enough memory
 * TEE_ERROR_SHORT_BUFFER - Output buffer too small, required size in
 *                          memref[1].size
 */
#define PTA_DICE_CMD_SIGN		0x1

/*
 * Tell whether the platform's Life Cycle state is a production one
 *
 * The answer stays the same until the next boot.
 *
 * [out]    value[0].a       Flags; the other bits are 0:
 *                           - PTA_DICE_LCS_PRODUCTION: the state is a
 *                             production one
 * [out]    value[0].b       0
 *
 * Return codes:
 * TEE_SUCCESS
 * TEE_ERROR_ACCESS_DENIED - The caller is not a TA
 * TEE_ERROR_BAD_PARAMETERS - Incorrect parameters
 * TEE_ERROR_BAD_STATE - OP-TEE could not read the Life Cycle state
 */
#define PTA_DICE_CMD_GET_LIFECYCLE	0x2

#endif /* __PTA_DICE_H */
