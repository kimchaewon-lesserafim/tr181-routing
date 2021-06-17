include ../test_defines.mk

TEST_DIR = .
TEST_DIR_SOURCES += $(wildcard $(TEST_DIR)/*.c)

TARGET = run_test
SOURCES += $(TEST_DIR_SOURCES) #$(MOCK_SOURCES)
OBJECTS = $(addprefix $(OBJDIR)/,$(notdir $(SOURCES:.c=.o)))

include ../test_targets.mk

