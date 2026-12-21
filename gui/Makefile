# winemanager: GTK3 program for adding wines to the winetracker database
#
# Needs the GTK3 and PostgreSQL client development files:
#    sudo dnf install gtk3-devel libpq-devel

PROG    = winemanager
OBJS    = main.o form.o db.o convert.o forms.o
PKGS    = gtk+-3.0 libpq
CC      = gcc
CFLAGS  = -O2 -g -Wall -Wextra $(shell pkg-config --cflags $(PKGS))
LIBS    = $(shell pkg-config --libs $(PKGS))
BINDIR  = $(HOME)/bin

all : $(PROG)

$(PROG) : $(OBJS)
	$(CC) -o $@ $(OBJS) $(LIBS)

%.o : %.c fields.h db.h form.h
	$(CC) $(CFLAGS) -c $<

install : $(PROG)
	mkdir -p $(BINDIR)
	cp $(PROG) $(BINDIR)

clean :
	rm -f $(PROG) $(OBJS)
