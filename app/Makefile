PROG1 = lpv_simulator
OBJS1 = $(PROG1).o

# Only use pkg-config for glib and axevent
PKGS = glib-2.0 axevent

DEBUG_DIR ?= $(CURDIR)

CFLAGS += -Wall -Wextra -Werror
CFLAGS += $(shell PKG_CONFIG_PATH=$(PKG_CONFIG_PATH) pkg-config --cflags $(PKGS))
CFLAGS += -I/opt/civetweb/include

LDLIBS += $(shell PKG_CONFIG_PATH=$(PKG_CONFIG_PATH) pkg-config --libs $(PKGS))

# Link against static civetweb library
LDFLAGS += -L./lib -L/opt/civetweb/lib
LDFLAGS += -Wl,--no-as-needed,-rpath,'$$ORIGIN/lib'

.PHONY: all clean

all: $(PROG1)

$(PROG1): $(OBJS1)
	$(CC) $^ $(CFLAGS) $(LDFLAGS) -lcivetweb $(LDLIBS) -lm -lpthread -o $@
	$(STRIP) $@

clean:
	rm -f $(PROG1) $(OBJS1) $(DEBUG_DIR)/$(PROG1)
