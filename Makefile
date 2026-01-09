# Makefile for carbon2cocoa
#
# Carbon to Cocoa XIB Converter
#
# This Makefile builds the carbon2cocoa command-line tool on macOS and Linux.
#
# Targets:
#   all       - Build the tool (default)
#   clean     - Remove build artifacts
#   install   - Install to /usr/local/bin
#   uninstall - Remove from /usr/local/bin
#   test      - Run basic functionality test
#
# Usage:
#   make              # Build with default settings
#   make DEBUG=1      # Build with debug symbols
#   make clean        # Remove build artifacts
#   make install      # Install to /usr/local/bin
#

# Program name
PROGRAM = carbon2cocoa

# Source files
SOURCES = main.c util.c base64.c xmlparser.c parser.c generator.c

# Object files (derived from sources)
OBJECTS = $(SOURCES:.c=.o)

# Compiler
CC ?= gcc

# Detect operating system
UNAME_S := $(shell uname -s)

# Base compiler flags
CFLAGS = -Wall -Wextra -Wpedantic -std=c99

# Platform-specific flags
ifeq ($(UNAME_S),Darwin)
    # macOS
    CFLAGS += -D_DARWIN_C_SOURCE
    LDFLAGS =
else ifeq ($(UNAME_S),Linux)
    # Linux
    CFLAGS += -D_POSIX_C_SOURCE=200809L
    LDFLAGS =
else
    # Other Unix-like systems
    LDFLAGS =
endif

# Debug or release build
ifdef DEBUG
    CFLAGS += -g -O0 -DDEBUG
else
    CFLAGS += -O2 -DNDEBUG
endif

# Installation prefix
PREFIX ?= /usr/local
BINDIR = $(PREFIX)/bin
MANDIR = $(PREFIX)/share/man/man1

# Default target
all: $(PROGRAM)

# Link the program
$(PROGRAM): $(OBJECTS)
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)
	@echo "Build complete: $(PROGRAM)"

# Compile source files
%.o: %.c carbon2cocoa.h
	$(CC) $(CFLAGS) -c -o $@ $<

# Clean build artifacts
clean:
	rm -f $(OBJECTS) $(PROGRAM)
	@echo "Clean complete"

# Install the program and man page
install: $(PROGRAM)
	@echo "Installing $(PROGRAM) to $(BINDIR)"
	install -d $(BINDIR)
	install -m 755 $(PROGRAM) $(BINDIR)/$(PROGRAM)
	@echo "Installing man page to $(MANDIR)"
	install -d $(MANDIR)
	install -m 644 $(PROGRAM).1 $(MANDIR)/$(PROGRAM).1
	@echo "Installation complete"

# Uninstall the program and man page
uninstall:
	@echo "Removing $(PROGRAM) from $(BINDIR)"
	rm -f $(BINDIR)/$(PROGRAM)
	@echo "Removing man page from $(MANDIR)"
	rm -f $(MANDIR)/$(PROGRAM).1
	@echo "Uninstallation complete"

# Basic test (requires a test file)
test: $(PROGRAM)
	@echo "Running basic tests..."
	@./$(PROGRAM) --version
	@echo "Tests passed"

# Show help
help:
	@echo "carbon2cocoa - Carbon to Cocoa XIB Converter"
	@echo ""
	@echo "Targets:"
	@echo "  all       - Build the tool (default)"
	@echo "  clean     - Remove build artifacts"
	@echo "  install   - Install to $(BINDIR)"
	@echo "  uninstall - Remove from $(BINDIR)"
	@echo "  test      - Run basic functionality test"
	@echo "  help      - Show this help message"
	@echo ""
	@echo "Options:"
	@echo "  DEBUG=1   - Build with debug symbols"
	@echo "  PREFIX=   - Set installation prefix (default: /usr/local)"
	@echo ""
	@echo "Examples:"
	@echo "  make"
	@echo "  make DEBUG=1"
	@echo "  make install PREFIX=/opt/local"

# Declare phony targets
.PHONY: all clean install uninstall test help
