include $(GNUSTEP_MAKEFILES)/common.make
TOOL_NAME = nest
nest_OBJCC_FILES = nest_nsrunloop.mm
nest_CC_FILES = EventPump.cpp
ADDITIONAL_OBJCCFLAGS += -std=c++20 -fobjc-arc
ADDITIONAL_CCFLAGS += -std=c++20
nest_TOOL_LIBS += -lstdc++
include $(GNUSTEP_MAKEFILES)/tool.make
