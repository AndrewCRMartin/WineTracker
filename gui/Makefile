# winemanager: GTK3 program for managing the winetracker database
#
# Needs the GTK3 and PostgreSQL client development files:
#    sudo dnf install gtk3-devel libpq-devel libxcrypt-devel

PROG    = winemanager
OBJS    = main.o form.o db.o convert.o forms.o message.o config.o \
          move.o withdraw.o configtab.o \
          drunk.o resolve.o csv.o import.o typecolour.o winelist.o edit.o \
          settings.o setuptab.o sudo.o webfiles.o dbsetup.o
PKGS    = gtk+-3.0 libpq
CC      = gcc
CFLAGS  = -O2 -g -Wall -Wextra $(shell pkg-config --cflags $(PKGS))
LIBS    = $(shell pkg-config --libs $(PKGS)) -lm -lcrypt -lutil
CONFDIR = $(HOME)/.config
HEADERS = fields.h db.h form.h message.h config.h move.h withdraw.h \
          configtab.h drunk.h resolve.h csv.h import.h typecolour.h \
          winelist.h edit.h settings.h setuptab.h sudo.h webfiles.h \
          dbsetup.h
BINDIR  = $(HOME)/bin

all : $(PROG)

$(PROG) : $(OBJS)
	$(CC) -o $@ $(OBJS) $(LIBS)

%.o : %.c $(HEADERS)
	$(CC) $(CFLAGS) -c $<

# The built-in settings are winemanager.conf, as a C string
config.o : defaults.h
defaults.h : winemanager.conf
	( echo '/* Made from winemanager.conf by the Makefile: do not edit */'; \
	  echo '#define CONFIG_DEFAULTS \'; \
	  sed 's/\\/\\\\/g; s/"/\\"/g; s/^/    "/; s/$$/\\n" \\/' $<; \
	  echo '    ""' ) > $@

# The SQL that makes the tables and brings them up to date, as C strings,
# for the Setup tab's Create or update database
dbsetup.o : sqlfiles.h
sqlfiles.h : ../db/create.sql ../db/update.sql
	( echo '/* Made from db/create.sql and db/update.sql by the Makefile */'; \
	  echo '#define CREATE_SQL \'; \
	  sed 's/\\/\\\\/g; s/"/\\"/g; s/^/    "/; s/$$/\\n" \\/' ../db/create.sql; \
	  echo '    ""'; \
	  echo '#define UPDATE_SQL \'; \
	  sed 's/\\/\\\\/g; s/"/\\"/g; s/^/    "/; s/$$/\\n" \\/' ../db/update.sql; \
	  echo '    ""' ) > $@

.PHONY : all install clean

install : $(PROG)
	mkdir -p $(BINDIR)
	cp $(PROG) $(BINDIR)
	mkdir -p $(CONFDIR)
	test -f $(CONFDIR)/winemanager.conf || \
	  install -m 600 winemanager.conf $(CONFDIR)/winemanager.conf

clean :
	rm -f $(PROG) $(OBJS) defaults.h sqlfiles.h
