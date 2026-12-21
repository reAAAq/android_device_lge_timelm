# SPDX-License-Identifier: Apache-2.0
# Generate EROFS separately from KitKat image tools. Keep 64-bit binaries out of TARGET_OUT.
timelm_vconf := $(TARGET_DEVICE_DIR)/vendor
timelm_vtree := vendor/lge/timelm
timelm_verofs := $(TARGET_DEVICE_DIR)/out/erofs
timelm_vimage := $(PRODUCT_OUT)/vendor.img
timelm_vblobs := $(shell awk '{print $$2}' $(timelm_vconf)/lineage.sha256)
timelm_vruntime := $(shell awk '{print $$2}' $(timelm_vconf)/platform.sha256)

$(timelm_vimage): $(addprefix $(timelm_vconf)/,image.mk build-image lineage.sha256 platform.sha256) \
        $(addprefix $(timelm_vtree)/proprietary/,$(timelm_vblobs)) \
        $(addprefix $(timelm_vtree)/cm10.1/platform/,$(timelm_vruntime)) \
        $(addprefix $(timelm_verofs)/,mkfs.erofs fsck.erofs ld-linux-x86-64.so.2)
	@echo "Target vendor fs image: $@"
	$(hide) $(timelm_vconf)/build-image $(timelm_vtree) $(timelm_verofs) $@

.PHONY: vendorimage
vendorimage: $(timelm_vimage)
droidcore: $(timelm_vimage)
