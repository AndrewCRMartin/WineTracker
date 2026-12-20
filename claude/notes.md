
examine the WineTracker repository that we are now in. Elements of this have been written by Claude and used as ideas for what was written by me. The auth code was
  wrtitten recently by you and has not, as yet been integrated at all. Do not do anything to the code yet

Fix the adduser.pl and SQL injection problems

Add a full-width login button to the web page above the large browse buttons. At the moment this should have a null action associated with it

fix the order in create.sql and drop.sql, and add the missing GRANT

use psql to create the drunk table and grant public access

On the wine page (wine.tt), add a button under the 'In Stock' button called 'Remove'. This button should run a Perl CGI script that:
(1) uses the 'collectionid' ('$wineid' in 'wine.tt') to increment the 'bottles' value in the 'drunk' table. If the 'collectionid' is not present in the 'drunk' table,
  insert it as a new tuple first (2) Grant permission for the web user ('apache') to do inserts and updates on the 'drunk' table. (3) The button should not open a new page.
  (4) The display of the number of bottles (the 'In stock' value: $data{'Bottles'}) should be updated. (4) Wherever the number of bottles 'In stock' is displayed, this
  should be the number of bottles in the 'collection' table minus the number in the 'drunk' table.


 /export

Connect the login button to the auth code

The web directory is /home/httpd/html/ - all files here are accessible to the outside world including /home/httpd/html/winetracker/ which is where this software is installed. /var/www is not used on this system and where it is installed by the Makefile. The passwd and secret files can also live in this directory. 

On the 'wine.tt' page when not logged in, rather than 'Log in to remove bottles', display the 'Remove' button but grey it out

Change the text of the 'Remove' button to read 'Remove a bottle'

Change the login time from 8 hours to 365 days and show it in days, but also, only allow logins from the local (192.168.0.0/255.255.255/0) network

That didn't work becasue all external internet access runs through a proxy (proxy.stagleys.co.uk, on 192.168.0.200). Consequently the web server is seeing a local network address which also needs to be blocked. Ensure that this blocking ability and necessary parameters are set through options in a config file.

----------------------------------------------------------------------

Todo
====

----------------------------------------------------------------------
Setup
=====

Create a user with:
   adduser.pl /home/httpd/html/winetracker/.htpasswd <your-username>
   sudo chown apache:apache /home/httpd/html/winetracker/.htpasswd
   sudo chown apache:apache /home/httpd/html/winetracker/.htsecret

