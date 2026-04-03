TARGET = 6_band_EQ

CPP_SOURCES = 6_band_EQ.cpp

LIBDAISY_DIR = C:/Users/Jeff/libDaisy
DAISYSP_DIR  = C:/Users/Jeff/DaisySP

SYSTEM_FILES_DIR = $(LIBDAISY_DIR)/core

vpath %.cpp C:/Users/Jeff/6_band_EQ

include $(LIBDAISY_DIR)/core/Makefile