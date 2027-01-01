obj-m := $(MOD_NAME).o
$(MOD_NAME)-y := $(ARIANE_OBJS)

ccflags-y := -I$(ARIANE_ROOT)/includes -I$(ARIANE_ROOT)/includes/uapi -I$(ARIANE_ROOT)/src -Wall -Wextra
ccflags-y += $(addprefix -D, $(ENABLED_FLAGS))

ifeq ($(DEBUG), true)
	ccflags-y += -g3
endif
