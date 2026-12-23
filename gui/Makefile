# winemanager: GTK3 program for managing the winetracker database
#
# Needs the GTK3 and PostgreSQL client development files:
#    sudo dnf install gtk3-devel libpq-devel

PROG    = winemanager
OBJS    = main.o form.o db.o convert.o forms.o message.o config.o \
          move.o withdraw.o configtab.o \
          drunk.o resolve.o csv.o import.o typecolour.o winelist.o edit.o \
          settings.o
PKGS    = gtk+-3.0 libpq
CC      = gcc
CFLAGS  = -O2 -g -Wall -Wextra $(shell pkg-config --cflags $(PKGS))
LIBS    = $(shell pkg-config --libs $(PKGS)) -lm
CONFDIR = $(HOME)/.config
HEADERS = fields.h db.h form.h message.h config.h move.h withdraw.h \
          configtab.h drunk.h resolve.h csv.h import.h typecolour.h \
          winelist.h edit.h dbconn.h settings.h
# The database used when none is given with -d or WINETRACKER_DB. For a
# database on this computer: make DBCONN="dbname=winetracker"
DBCONN  = dbname=winetracker host=db
BINDIR  = $(HOME)/bin

all : $(PROG)

$(PROG) : $(OBJS)
	$(CC) -o $@ $(OBJS) $(LIBS)

%.o : %.c $(HEADERS)
	$(CC) $(CFLAGS) -c $<

# DB_DEFAULT_CONNINFO, from DBCONN: rewritten only when DBCONN changes, so
# that changing it rebuilds the program
dbconn.h : FORCE
	@echo '/** \file dbconn.h Made by the Makefile from DBCONN: do not edit */' \
	  > $@.new
	@echo '/** Database used when none is given with -d or WINETRACKER_DB */' \
	  >> $@.new
	@echo '#define DB_DEFAULT_CONNINFO "$(DBCONN)"' >> $@.new
	@if cmp -s $@.new $@; then rm $@.new; else mv $@.new $@; fi

FORCE :

# The built-in settings are winemanager.conf, as a C string
config.o : defaults.h
defaults.h : winemanager.conf
	( echo '/* Made from winemanager.conf by the Makefile: do not edit */'; \
	  echo '#define CONFIG_DEFAULTS \'; \
	  sed 's/\\/\\\\/g; s/"/\\"/g; s/^/    "/; s/$$/\\n" \\/' $<; \
	  echo '    ""' ) > $@

.PHONY : all install clean FORCE

install : $(PROG)
	mkdir -p $(BINDIR)
	cp $(PROG) $(BINDIR)
	mkdir -p $(CONFDIR)
	test -f $(CONFDIR)/winemanager.conf || \
	  cp winemanager.conf $(CONFDIR)/winemanager.conf

clean :
	rm -f $(PROG) $(OBJS) defaults.h dbconn.h
