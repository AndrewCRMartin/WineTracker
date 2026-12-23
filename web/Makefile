DEST=/home/httpd/html/winetracker
INCLUDES=header.tt footer.tt svg.tt navbar.tt
TARGETS=index.cgi listregions.cgi region.cgi everything.cgi \
        wine.cgi price.cgi search.cgi stats.cgi

all :   $(TARGETS)


install	:
	cp *.cgi $(DEST)
	chmod +x $(DEST)/*.cgi
	cp *.pm $(DEST)
	cp htaccess $(DEST)/.htaccess
	cp *.sql  $(DEST)
	cp *.css  $(DEST)
	cp *.js   $(DEST)

index.cgi : index.tt $(INCLUDES)
	tpage $< > $@

listregions.cgi : listregions.tt $(INCLUDES)
	tpage --define regionsactive='active' $< >$@

region.cgi : region.tt $(INCLUDES)
	tpage --define regionsactive='active' $< >$@

price.cgi : price.tt $(INCLUDES)
	tpage --define priceactive='active' $< >$@

everything.cgi : everything.tt $(INCLUDES)
	tpage --define allactive='active' $< >$@

search.cgi : search.tt $(INCLUDES)
	tpage --define searchactive='active' $< >$@

wine.cgi : wine.tt $(INCLUDES)
	tpage $< >$@

stats.cgi : stats.tt $(INCLUDES)
	tpage --define statsactive='active' $< >$@

clean :
	rm $(TARGETS)
