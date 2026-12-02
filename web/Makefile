DEST=/home/httpd/html/winetracker
INCLUDES=header.tt menu.tt footer.tt
all :   index.html
	cp cgi/*.cgi $(DEST)
	chmod +x $(DEST)/*.cgi
	cp cgi/*.pm $(DEST)
	cp htaccess $(DEST)/.htaccess
	cp *.sql  $(DEST)
	cp *.html $(DEST)
	cp *.css  $(DEST)
	cp *.tt   $(DEST)

index.html : index.tt $(INCLUDES)
	tpage $< >$@

