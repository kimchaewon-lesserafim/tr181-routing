include ../test_defines.mk

TEST_DIR = .
TEST_DIR_SOURCES += $(wildcard $(TEST_DIR)/*.c)

TARGET = run_test
SOURCES += $(wildcard ./*.c) #$(MOCK_SOURCES)
OBJECTS = $(addprefix $(OBJDIR)/,$(notdir $(SOURCES:.c=.o)))
LDFLAGS += -Wl,--wrap=amxb_subscription_delete,--wrap=amxb_subscription_new,--wrap=amxb_subscription_remove_it,--wrap=amxb_add,--wrap=amxb_del

include ../test_targets.mk

