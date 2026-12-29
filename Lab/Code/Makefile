# GNU Make build rules for NJU C-- Compiler (Lex / Yacc / Semantic / IR)

CC = gcc
FLEX = flex
BISON = bison
CFLAGS = -std=c99 -Wall -Wextra -MMD -MP
GEN_CFLAGS = -std=gnu99 $(filter -g% -O% -fsanitize=%,$(CFLAGS))

CFILES = $(filter-out lex.yy.c syntax.tab.c,$(wildcard *.c))
OBJS = $(CFILES:.c=.o)
LFILE = lexical.l
YFILE = syntax.y
LFC = lex.yy.c
YFC = syntax.tab.c
YFH = syntax.tab.h
YFO = syntax.tab.o

.PHONY: all clean test

all: parser

parser: $(YFO) $(OBJS)
	$(CC) $(CFLAGS) -o $@ $(YFO) $(OBJS)

$(YFO): $(YFC) $(LFC) tree.h
	$(CC) $(GEN_CFLAGS) -c $(YFC) -o $(YFO)

$(LFC): $(LFILE) $(YFH)
	$(FLEX) -o $(LFC) $(LFILE)

$(YFC): $(YFILE)
	$(BISON) -o $(YFC) -d -v $(YFILE)

$(YFH): $(YFC)
	@test -f $@ || $(BISON) -o $(YFC) -d -v $(YFILE)

-include $(OBJS:.o=.d)

test: parser
	./parser ../Test/test1.cmm -

clean:
	rm -f parser parser.exe $(LFC) $(YFC) $(YFH) syntax.output
	rm -f $(OBJS) $(OBJS:.o=.d) $(YFO)
	rm -f *~
