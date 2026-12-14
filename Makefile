CC ?= clang
CFLAGS = -std=c11 -O2 -g -Wall -Wextra -Werror -I Sources/CVietTelexCore/include
SANFLAGS = -fsanitize=address,undefined

CORE_SRCS = \
	Sources/CVietTelexCore/src/unicode_vn.c \
	Sources/CVietTelexCore/src/phonology_vn.c \
	Sources/CVietTelexCore/src/telex_engine.c

.PHONY: all cli test clean macos

all: cli test

build:
	mkdir -p build

cli: build $(CORE_SRCS) tools/bogo_cli.c
	$(CC) $(CFLAGS) $(SANFLAGS) $(CORE_SRCS) tools/bogo_cli.c -o build/bogo_cli

test: build cli $(CORE_SRCS) tests/test_viet_telex.c
	$(CC) $(CFLAGS) $(SANFLAGS) $(CORE_SRCS) tests/test_viet_telex.c -o build/test_viet_telex
	./build/test_viet_telex
	./build/bogo_cli --smart-w "xin chaof Vieejt Nam, vaof web www.apple.com xem view mowis"

macos:
	./scripts/build-macos.sh

clean:
	rm -rf build dist .build
