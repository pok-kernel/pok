ifeq ($(TOPDIR),)
CFLAGS += -I$(POK_PATH)/libpok/include -I.
else
CFLAGS += -I$(TOPDIR)/libpok/include -I.
endif

ifneq ($(LUSTRE_DIRECTORY),)
CFLAGS += -I$(LUSTRE_DIRECTORY)
endif

ifneq ($(DEPLOYMENT_HEADER),)
COPTS += -include $(DEPLOYMENT_HEADER)
endif

ifeq ($(TARGET_LIBPOK),) # This variable should identify the path to the copied libpok.a file. Put a dummy value if empty
TARGET_LIBPOK = $(POK_PATH)/libpok/libpok.a
endif

# This target produces libpok and a new library consisting of the contents of libpok and the partition's object files.
libpok: $(TARGET_LIBPOK)

# Ocarina reuses the legacy build tree across deployments. Do not reuse
# objects compiled with another kernel's or partition's deployment header.
ifeq ($(POK_OCARINA_BUILD),1)
.PHONY: ocarina-rebuild-partition
$(TARGET_LIBPOK): ocarina-rebuild-partition
endif

$(TARGET_LIBPOK): $(DEPLOYMENT_HEADER)
ifeq ($(POK_OCARINA_BUILD),1)
	$(CD) $(POK_PATH)/libpok && $(MAKE) distclean
endif
	$(CD) $(POK_PATH)/libpok && $(MAKE) all
	$(ECHO) $(ECHO_FLAGS) $(ECHO_FLAGS_ONELINE) "[AR] libpart.a "
	$(AR) -x $(TARGET_LIBPOK)
	$(AR) -csr $(TARGET_LIBPOK) *.lo
	if test $$? -eq 0; then $(ECHO) $(ECHO_FLAGS) $(ECHO_GREEN) " OK "; else $(ECHO) $(ECHO_FLAGS) $(ECHO_RED) " KO"; fi
	rm *.lo

$(TARGET): $(OBJS) $(TARGET_LIBPOK)
	$(ECHO) $(ECHO_FLAGS) $(ECHO_FLAGS_ONELINE) "[Assemble partition $@ "
	$(LD) $(LDFLAGS) -T $(POK_PATH)/misc/ldscripts/$(ARCH)/$(BSP)/partition.lds $+ -o $@ -L$(dir $(TARGET_LIBPOK)) -lpok -Map $@.map
	if test $$? -eq 0; then $(ECHO) $(ECHO_FLAGS) $(ECHO_GREEN) " OK "; else $(ECHO) $(ECHO_FLAGS) $(ECHO_RED) " KO"; fi

libpok-clean:
	$(CD) $(POK_PATH)/libpok && $(MAKE) clean
	$(RM) $(TARGET_LIBPOK) $(shell pwd)/libpart.a 
