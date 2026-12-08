ifeq ($(TOPDIR),)
CFLAGS += -I$(POK_PATH)/kernel/include -Werror
else
CFLAGS += -I$(TOPDIR)/kernel/include -Werror
endif

ifeq ($(INSTRUMENTATION),1)
CFLAGS += -DPOK_NEEDS_INSTRUMENTATION=1
endif

ifneq ($(DEPLOYMENT_HEADER),)
COPTS += -include $(DEPLOYMENT_HEADER) -include $(POK_PATH)/kernel/include/core/processor-count.h
endif

ifeq ($(TARGET_KERNEL),) # This variable should identify the path to the copied pok.lo file.
TARGET_KERNEL = $(POK_PATH)/kernel/pok.lo
endif

kernel: $(TARGET_KERNEL)

# Ocarina reuses the legacy build tree across deployments. Do not reuse
# objects compiled with another kernel's or partition's deployment header.
ifeq ($(POK_OCARINA_BUILD),1)
.PHONY: ocarina-rebuild-kernel
$(TARGET_KERNEL): ocarina-rebuild-kernel
endif

$(TARGET_KERNEL): $(DEPLOYMENT_HEADER)
ifeq ($(POK_OCARINA_BUILD),1)
	$(CD) $(POK_PATH)/kernel && $(MAKE) distclean
endif
	$(CD) $(POK_PATH)/kernel && $(MAKE) all

copy-kernel:
	$(CP) $(TARGET_KERNEL) $(shell pwd)/

kernel-clean:
	$(CD) $(POK_PATH)/kernel && $(MAKE) distclean
	$(RM) $(TARGET_KERNEL)
