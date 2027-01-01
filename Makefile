NAME = ariane.ko
MOD_NAME = $(basename $(NAME))
MAKE = make --no-print-directory

KVER ?= $(shell uname -r)
KDIR ?= /lib/modules/$(KVER)/build
ARCH ?= $(shell uname -m)
DEBUG ?= false
_ENABLEDFLAGS =

SRCS = $(wildcard $(addsuffix /*.c, src))
HDRS = $(wildcard $(addsuffix /*.h, src includes includes/uapi/drm))

BIN_DIR = build
OBJ_DIR = build/objs/$(KVER)
STAGED_SRCS := $(addprefix $(OBJ_DIR)/, $(SRCS))
TARGET = $(BIN_DIR)/$(NAME)

ifeq ($(DEBUG), true)
	_ENABLEDFLAGS += DEBUG ARIANE_DEBUG
endif

RM = rm -rf

TPUT = tput -T xterm-256color
_RESET := $(shell $(TPUT) sgr0 2>/dev/null)
_BOLD := $(shell $(TPUT) bold 2>/dev/null)
_ITALIC := $(shell $(TPUT) sitm 2>/dev/null)
_UNDER := $(shell $(TPUT) smul 2>/dev/null)
_GREEN := $(shell $(TPUT) setaf 2 2>/dev/null)
_YELLOW := $(shell $(TPUT) setaf 3 2>/dev/null)
_RED := $(shell $(TPUT) setaf 1 2>/dev/null)
_GRAY := $(shell $(TPUT) setaf 8 2>/dev/null)
_PURPLE := $(shell $(TPUT) setaf 5 2>/dev/null)

ifeq ($(DEBUG), true)
	MODE := $(_RESET)$(_PURPLE)$(_BOLD)Debug$(_RESET)$(_PURPLE)
	COLOR := $(_PURPLE)
else
	MODE := $(_RESET)$(_GREEN)$(_BOLD)Release$(_RESET)$(_GREEN)
	COLOR := $(_GREEN)
endif

all: _printbuildinfos
	@$(MAKE) $(TARGET)

$(OBJ_DIR)/Kbuild: Kbuild
	@mkdir -p $(dir $@)
	@ln -sf $(CURDIR)/$< $@

$(OBJ_DIR)/%.c: %.c
	@mkdir -p $(dir $@)
	@ln -sf $(CURDIR)/$< $@

$(TARGET): $(OBJ_DIR)/Kbuild $(STAGED_SRCS) $(HDRS)
	@mkdir -p $(BIN_DIR)
	@printf "$(COLOR)Building $(_BOLD)$(NAME)$(_RESET)\n"
	@$(MAKE) -C $(KDIR) \
		M=$(abspath $(OBJ_DIR)) \
		MOD_NAME=$(MOD_NAME) \
		ARIANE_ROOT=$(CURDIR) \
		ARIANE_OBJS="$(SRCS:.c=.o)" \
		ENABLED_FLAGS="$(_ENABLEDFLAGS)" \
		DEBUG=$(DEBUG) \
		modules
	@cp $(OBJ_DIR)/$(NAME) $(TARGET)
	@printf "$(_BOLD)$(TARGET)$(_RESET) compiled $(COLOR)$(_BOLD)successfully$(_RESET)\n"

_printbuildinfos:
	@printf "$(_PURPLE)$(_BOLD)ArianeKMD $(_RESET)Compiling in $(_BOLD)$(MODE)$(_RESET) mode for $(_BOLD)$(KVER) ($(ARCH))$(_RESET) | flags: $(_BOLD)$(_ENABLEDFLAGS)$(_RESET)\n"

debug:
	@$(MAKE) all DEBUG=true -j$(shell nproc)

load: $(TARGET)
	@modprobe drm
	@insmod $(TARGET)
	@printf "Loaded $(_BOLD)$(TARGET)$(_RESET)\n"

unload:
	@rmmod $(MOD_NAME)
	@printf "Unloaded $(_BOLD)$(MOD_NAME)$(_RESET)\n"

reload:
	@-rmmod $(MOD_NAME) 2>/dev/null || true
	@$(MAKE) load

clean:
	@$(RM) $(OBJ_DIR)
	@printf "Cleaned $(_BOLD)$(OBJ_DIR)$(_RESET)\n"

fclean: clean
	@$(RM) $(BIN_DIR)
	@printf "Cleaned $(_BOLD)$(BIN_DIR)$(_RESET)\n"

re: fclean _printbuildinfos
	@$(MAKE) $(TARGET)

.PHONY: all clean debug fclean load unload reload re _printbuildinfos
