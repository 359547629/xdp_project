CLANG := clang

CLANG_FLAGS += -D__BPF_TRACING__
CLANG_FLAGS += -Wall -Werror -Wno-unused-function -Wno-deprecated-declarations
CLANG_FLAGS += -O2

LLC := llc
XDP_PROG_SRC := $(wildcard *.c)
XDP_PROG_OBJ := $(XDP_PROG_SRC:%.c=%.ll)
XDP_PROG_TARGET := $(XDP_PROG_OBJ:%.ll=%.o)
#XDP_PROG_DEBUG := -DKERN_DEBUG -g

all: prog

prog: $(XDP_PROG_TARGET)

$(XDP_PROG_TARGET): $(XDP_PROG_OBJ)
	$(LLC) -march=bpf -filetype=obj -o $@ $<
	@chmod a+x $@

$(XDP_PROG_OBJ): %.ll:%.c
	$(CLANG) -S -target bpf $(GD_XDP_FLAGS) $(CLANG_FLAGS) $(LIBBPF_INCLUDE)  -emit-llvm -c -o $@ $<

clean:
	rm -rf $(XDP_PACKET_OBJ) $(XDP_PACKET_TARGET) $(XDP_PROG_TARGET) $(XDP_PROG_OBJ)

.PHONY: all clean prog
