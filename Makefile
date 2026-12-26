# make                    build image_tool with BMP, PNG and JPEG
# make PNG=0 JPEG=0       build with BMP only, no libraries needed
# make test               C tests
# make test-memory        the same tests with memory checks switched on
# make fuzz               feed thousands of damaged files to the drivers
# make clean
#
# Ubuntu: sudo apt install libpng-dev libjpeg-dev
# After changing PNG= or JPEG=, run "make clean" first.

CC     ?= gcc
CFLAGS ?= -O2
CFLAGS += -std=c11 -Wall -Wextra -pedantic -Iinclude
LDLIBS  = -lm
PNG    ?= 1
JPEG   ?= 1

ifeq ($(PNG),1)
CFLAGS += -DHAVE_LIBPNG
LDLIBS += -lpng
endif
ifeq ($(JPEG),1)
CFLAGS += -DHAVE_LIBJPEG
LDLIBS += -ljpeg
endif

LIB_SRC := $(filter-out src/main.c, $(wildcard src/*.c src/drivers/*.c))
HEADERS := $(wildcard include/*.h)
CHECKED := -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=all

.PHONY: all test test-memory fuzz clean
all: image_tool

image_tool: src/main.c $(LIB_SRC) $(HEADERS)
	$(CC) $(CFLAGS) -o $@ src/main.c $(LIB_SRC) $(LDLIBS)

build/tests: tests/tests.c $(LIB_SRC) $(HEADERS)
	@mkdir -p build
	$(CC) $(CFLAGS) -o $@ tests/tests.c $(LIB_SRC) $(LDLIBS)

build/tests-checked: tests/tests.c $(LIB_SRC) $(HEADERS)
	@mkdir -p build
	$(CC) $(CFLAGS) $(CHECKED) -o $@ tests/tests.c $(LIB_SRC) $(LDLIBS)

build/fuzz: tests/fuzz.c $(LIB_SRC) $(HEADERS)
	@mkdir -p build
	$(CC) $(CFLAGS) $(CHECKED) -o $@ tests/fuzz.c $(LIB_SRC) $(LDLIBS)

test: build/tests
	./build/tests build

test-memory: build/tests-checked
	./build/tests-checked build

fuzz: build/fuzz build/tests
	./build/tests build
	./build/fuzz build 20000

clean:
	rm -rf build image_tool image_tool.exe
