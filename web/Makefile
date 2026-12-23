DEST=/home/httpd/html/winetracker
INCLUDES=header.tt footer.tt svg.tt navbar.tt
# The styles and scripts. Their links carry the time of the newest one
# (?v=...), so that browsers fetch them again after any of them changes
# rather than using an old copy they have kept.
STYLES=$(wildcard *.css) $(wildcard *.js)
VERSION:=$(shell stat -c %Y $(STYLES) | sort -n | tail -1)
TPAGE=tpage --define v=$(VERSION)
TARGETS=index.cgi listregions.cgi region.cgi everything.cgi \
        wine.cgi price.cgi search.cgi stats.cgi inbond.cgi

all :   $(TARGETS)


install	:
	cp *.cgi $(DEST)
	cp footer.tt $(DEST)
	chmod +x $(DEST)/*.cgi
	cp *.pm $(DEST)
	cp htaccess $(DEST)/.htaccess
	cp *.sql  $(DEST)
	cp *.css  $(DEST)
	cp *.js   $(DEST)

index.cgi : index.tt $(INCLUDES) $(STYLES)
	$(TPAGE) $< > $@

listregions.cgi : listregions.tt $(INCLUDES) $(STYLES)
	$(TPAGE) --define regionsactive='active' $< >$@

region.cgi : region.tt $(INCLUDES) $(STYLES)
	$(TPAGE) --define regionsactive='active' $< >$@

price.cgi : price.tt $(INCLUDES) $(STYLES)
	$(TPAGE) --define priceactive='active' $< >$@

everything.cgi : everything.tt $(INCLUDES) $(STYLES)
	$(TPAGE) --define allactive='active' $< >$@

search.cgi : search.tt $(INCLUDES) $(STYLES)
	$(TPAGE) --define searchactive='active' $< >$@

wine.cgi : wine.tt $(INCLUDES) $(STYLES)
	$(TPAGE) $< >$@

inbond.cgi : inbond.tt $(INCLUDES) $(STYLES)
	$(TPAGE) --define inbondactive='active' $< >$@

stats.cgi : stats.tt $(INCLUDES) $(STYLES)
	$(TPAGE) --define statsactive='active' $< >$@

clean :
	rm $(TARGETS)
