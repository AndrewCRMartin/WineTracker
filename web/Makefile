DEST=/home/httpd/html/winetracker
INCLUDES=header.tt footer.tt svg.tt navbar.tt
TARGETS=index.html listregions.cgi region.cgi scrollable.cgi \
        wine.cgi price.cgi search.cgi

all :   $(TARGETS)
	cp *.cgi $(DEST)
	chmod +x $(DEST)/*.cgi
	cp *.pm $(DEST)
	cp htaccess $(DEST)/.htaccess
	cp *.sql  $(DEST)
	cp *.html $(DEST)
	cp *.css  $(DEST)

index.html : index.tt $(INCLUDES)
	tpage $< > $@

listregions.cgi : listregions.tt $(INCLUDES)
	tpage --define regionsactive='active' $< >$@

region.cgi : region.tt $(INCLUDES)
	tpage --define regionsactive='active' $< >$@

price.cgi : price.tt $(INCLUDES)
	tpage --define priceactive='active' $< >$@

scrollable.cgi : scrollable.tt $(INCLUDES)
	tpage --define allactive='active' $< >$@

search.cgi : search.tt $(INCLUDES)
	tpage --define searchactive='active' $< >$@

wine.cgi : wine.tt $(INCLUDES)
	tpage $< >$@

clean :
	rm $(TARGETS)
