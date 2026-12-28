PROGS = fbdraw fbidle fbmatrix fbpower fbscroll fbshot promfb
CFLAGS = -O2 -Wall

all: $(PROGS)

clean:
	rm -f $(PROGS)
