include ../test_defines.mk

TARGET = run_test
TARGET_MODULE = ../modules_under_test/target_module.so
TARGET_SOURCES = $(wildcard ./*.c)
TARGET_OBJECTS = $(addprefix $(OBJDIR)/,$(notdir $(TARGET_SOURCES:.c=.o)))

WRAP_FUNC=-Wl,--wrap=
MOCK_WRAP=rtnl_route_add \
		  rtnl_rule_add \
		  if_nametoindex

LDFLAGS += -g $(addprefix $(WRAP_FUNC),$(MOCK_WRAP))

include ../test_targets.mk
