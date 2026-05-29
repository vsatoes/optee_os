PLATFORM_FLAVOR ?= generic_dt

include core/arch/arm/cpu/cortex-armv8-0.mk

$(call force,CFG_SECURE_TIME_SOURCE_CNTPCT,y)
$(call force,CFG_WITH_ARM_TRUSTED_FW,y)
$(call force,CFG_SCIF,y)
$(call force,CFG_GIC,y)
$(call force,CFG_CORE_LARGE_PHYS_ADDR,y)
$(call force,CFG_CORE_ARM64_PA_BITS,36)
$(call force,CFG_ARM64_core,y)
$(call force,CFG_WITH_LPAE,y)

ifeq ($(PLATFORM_FLAVOR), x5h)
$(call force,CFG_RCAR_GEN5, y)
else ifeq ($(PLATFORM_FLAVOR), spider_s4)
$(call force,CFG_RCAR_GEN4, y)
else
$(call force,CFG_RCAR_GEN3, y)
endif

supported-ta-targets = ta_arm64

ifeq ($(CFG_RCAR_GEN3), y)
CFG_TZDRAM_START ?= 0x44100000
CFG_TZDRAM_SIZE  ?= 0x03D00000
CFG_TEE_RAM_VA_SIZE ?= 0x100000
$(call force,CFG_TEE_CORE_NB_CORE,8)
CFG_DT ?= y
ifeq ($(CFG_RCAR_GEN3_HWRNG), y)
$(warning "Warning: Use of HWRNG can cause crashes on some Renesas SoCs")
CFG_WITH_SOFTWARE_PRNG ?= n
CFG_HWRNG_QUALITY ?= 1024
CFG_HWRNG_PTA ?= y
$(call force,CFG_RCAR_ROMAPI, y)
endif
endif

ifeq ($(CFG_RCAR_GEN4), y)
CFG_TZDRAM_START ?= 0x44100000
CFG_TZDRAM_SIZE  ?= 0x2200000
CFG_TEE_RAM_VA_SIZE ?= 0x100000
# 1xx - for SCIFxx
# 2xx - for HSCIFxx
CFG_RCAR_UART ?= 200
$(call force,CFG_TEE_CORE_NB_CORE,8)
$(call force,CFG_RCAR_ROMAPI, n)
$(call force,CFG_CORE_CLUSTER_SHIFT, 1)
$(call force,CFG_ARM_GICV3, y)
endif

ifeq ($(CFG_RCAR_GEN5), y)
# 1xx - for SCIFxx
# 2xx - for HSCIFxx
CFG_TZDRAM_START ?= 0x8C400000
CFG_TZDRAM_SIZE  ?= 0x02000000
CFG_TEE_RAM_VA_SIZE ?= 0x300000
CFG_SHMEM_START ?= 0x1E00000 # (0x00100000U + 0x1D00000U)
CFG_SHMEM_SIZE ?= 0x00100000
CFG_RCAR_UART ?= 200
CFG_CRYPTO_WITH_CE ?= n
CFG_DT ?= n
CFG_WITH_SOFTWARE_PRNG ?= y
CFG_MMAP_REGIONS ?= 21
$(call force,CFG_TEE_CORE_NB_CORE,32)
CFG_NUM_THREADS ?= $(CFG_TEE_CORE_NB_CORE)
$(call force,CFG_CORE_CLUSTER_SHIFT, 2)
$(call force,CFG_ARM_GICV3, y)
# Disable core ASLR for two reasons:
# 1. There is no source for ALSR seed, as Rcar platform
# does not provide DTB to OP-TEE. Also, there is no
# publically available documentation on integrated
# hardware RNG, so we can't use it either.
# 2. OP-TEE crashes during boot with enabled CFG_CORE_ASLR.
$(call force,CFG_CORE_ASLR,n)
$(call force,CFG_RCAR_ROMAPI, n)
endif
