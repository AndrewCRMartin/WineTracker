DEST=/home/httpd/html/winetracker
INCLUDES=header.tt menu.tt footer.tt svg.tt navbar.tt
all :   index.html claude.html listregions.cgi
	cp *.cgi $(DEST)
	chmod +x $(DEST)/*.cgi
	cp *.pm $(DEST)
	cp htaccess $(DEST)/.htaccess
	cp *.sql  $(DEST)
	cp *.html $(DEST)
	cp *.css  $(DEST)
	cp *.inc  $(DEST)

index.html : index.tt $(INCLUDES)
	tpage $< > $@

listregions.cgi : listregions.tt $(INCLUDES)
	tpage --define regionsactive='active' $< >$@

