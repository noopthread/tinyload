V ?= 0
ifeq ($(V),0)
  NULL := 2>/dev/null
  NULL2 := >/dev/null $(NULL)
  MAKEFLAGS += -s
endif

.SUFFIXES:
.PHONY: run clean bear all

run: all
	./main

clean:
	rm -fv main

bear:
	bear -- make all -B $(NULL)

all: main

main: main.cpp tinyload.h Makefile
	echo "  CXX    $<" >&2
	clang++ -o main main.cpp -std=c++20 -pipe -fuse-ld=lld -lraylib \
		-Wall -Wextra -Werror=implicit-fallthrough -Werror=return-type \
		-Werror=enum-conversion -Werror=switch -Werror=assign-enum
