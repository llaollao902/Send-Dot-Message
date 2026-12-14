# MorseWave builds 32-bit x86 executables. See README.md for toolchain setup.

ifeq ($(origin CC),default)
  CC := gcc
endif
NASM    ?= nasm
CFLAGS  ?= -O2
CPPFLAGS += -Iinclude
ARCHFLAGS := -m32
C_WARNINGS := -std=c11 -Wall -Wextra -Wpedantic

# Keep ELF and COFF objects separate so a cross-build can follow a Linux build.
TARGET := $(shell $(CC) -dumpmachine)
ifneq (,$(findstring mingw,$(TARGET)))
  ifneq (,$(filter x86_64-%,$(TARGET)))
    $(error Use the i686 MinGW compiler for Windows, such as i686-w64-mingw32-gcc)
  endif
  NASMFMT := win32
  EXE     := .exe
  ifeq ($(MSYSTEM),MINGW32)
    PKG_CONFIG ?= pkg-config
  else
    PKG_CONFIG ?= $(TARGET)-pkg-config
  endif
else
  NASMFMT := elf32
  EXE     :=
  PKG_CONFIG ?= pkg-config
endif

# pkg-config can find a 64-bit PortAudio installation on a multilib host.
# Enable audio only if the selected 32-bit compiler can link the library.
PA_LIBS := $(shell $(PKG_CONFIG) --libs portaudio-2.0 2>/dev/null)
ifneq ($(PA_LIBS),)
  PA_CFLAGS := $(shell $(PKG_CONFIG) --cflags portaudio-2.0)
  PA_AVAILABLE := $(shell probe=$$(mktemp -d) && { \
    printf '%s\n' 'extern int Pa_GetVersion(void);' 'int main(void) { return Pa_GetVersion(); }' | \
      $(CC) $(ARCHFLAGS) $(LDFLAGS) -x c - -x none $(PA_LIBS) -o "$$probe/check.exe" >/dev/null 2>&1 && printf yes; \
    rm -f "$$probe/check.exe"; rmdir "$$probe"; })
endif
ifeq ($(PA_AVAILABLE),yes)
  CPPFLAGS += $(PA_CFLAGS) -DMW_HAVE_PORTAUDIO=1
else
  PA_LIBS :=
  $(warning 32-bit PortAudio unavailable. Microphone and speaker support is disabled.)
endif

OBJDIR   := build/$(NASMFMT)
ASM_SRC  := $(wildcard asm/*/*.asm)
CORE_SRC := $(wildcard c/common/*.c c/encoder/*.c c/decoder/*.c c/audio/*.c) c/ui/terminal.c
UI_SRC   := $(filter-out c/ui/terminal.c,$(wildcard c/ui/*.c))
ASM_OBJ  := $(patsubst %,$(OBJDIR)/%.o,$(ASM_SRC))
C_OBJ    := $(patsubst %,$(OBJDIR)/%.o,$(CORE_SRC) $(UI_SRC))

all: morsewave$(EXE)

morsewave$(EXE): $(ASM_OBJ) $(C_OBJ)
	$(CC) $(CFLAGS) $(LDFLAGS) $(ARCHFLAGS) -o $@ $^ $(LDLIBS) $(PA_LIBS) -lm

$(OBJDIR)/%.c.o: %.c Makefile
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(C_WARNINGS) $(ARCHFLAGS) -MMD -MP -c $< -o $@

$(OBJDIR)/%.asm.o: %.asm asm/common/mw_abi.inc Makefile
	@mkdir -p $(@D)
	$(NASM) -f $(NASMFMT) -I asm/common/ $< -o $@

check: morsewave$(EXE)
	./morsewave$(EXE) --help

clean:
	rm -rf build morsewave morsewave.exe

-include $(C_OBJ:.o=.d)

.PHONY: all check clean
