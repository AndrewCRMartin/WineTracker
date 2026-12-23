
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


Change the link from the 'Statistics' button to a new CGI-based web page (as a '.tt' file) following the style of the 'wine.tt'.  I don't want you to populate the page as yet - just create the styled page with a title.

Use the D3 library to create the following graphics on that statistics page using data obtained from the database. Each graphic should be encoded by its own subroutine:
(1) A pie chart by number of different wines from each region
(2) A pie chart by number of bottles from each region
(3) A pie chart by number of different wines for each wine type
(4) A pie chart by number of bottles for each wine type
(5) A pie chart by number of bottles 'in bond', 'at home' and 'other storage'
(6) A pie chart by value (number of bottles multiplied by price) for 'in bond', 'at home' and 'other storage'
(7) A histogram showing the distribution of the number of bottles stored at home in £5 price bands
(8) A histogram showing the distribution of the number of bottles stored elsewhere in £5 price bands

keep a local copy of the D3 library and deploy it with the Makefile

change the colour scheme of the D3 charts - currently it is too vivid to go with the rest of the design. Also, for the 'wines by type' charts make the colours appropriate for the wine types:
- Red	- Burgundy red
- White	- Very pale yellow (off-white)
- Dessert	- Dark yellow
- Rose	- Pale pink
- Port	- Dark magenta
- Sparkling - Pale yellow
Remember not to let these colours be too garish.

Add to the statistics page, a table of total values (number of bottles mutiplied by price) laid out as shown:
         | Red  | White | Dessert | ... (each of the wine types ...)
---------+------+-------+---------+----- 
Tax paid | £    | £     | £       | ... ...
In bond  | £    | £     | £       | ... ...
---------+------+-------+---------+-----
TOTAL    | £    | £     | £       | ... ...
---------+------+-------+---------+-----
GRAND TOTAL: £


move the table to be the first thing on the page after the title. Also change 'Tax Paid' to 'Duty Paid'

commit and push



Create a GTK3-based program in C that can be used to manage the winetracker database. This should provide a form where all the information for a wine can be entered:

status, size, region, bracket, type, producer, winename, vintage, drink, number of bottles (number), price, vendor, score, notes, current price (cprice), date updated, location

These are the column names used in the 'db/test.csv' file for which 'db/populate.pl' is used to populate the database. Do not create code that simply creates a CSV file and then uses 'populate.pl'.

For each of these, the form should provide pull-down menus to enter items that have been stored previously (for example, the name of a wine that has been seen before) plus a text box where a new entry can be provided. The form should have a 'Submit' button and a 'Clear' button. When 'Submit' has been pressed, the form should indicate that the wine has been added to the database, but retain all the information in the pull-downs/text boxes until 'Clear' has been pressed.

Ensure that each task is split into its own subroutine (with a general rule of no more than 65 lines of code in each), is fully documented with comments and has a header in front of each function to explain what it does in doxygen format.

The code needs to be sufficiently clear that it is easy to add extra fields and/or tables to the database and handle these.

The form is saying that 'Producer' must be filled in, but this is empty for many wines. For information, [2010] means an NV wine that was purchased in 2010.


Make the current form a tab called 'Add wine' and add another tab called 'Withdraw Wine' that allows the user to find a wine currently in bonded or other storage and move it to 'at home' status. If the wine is moved out of bonded storage, add duty and VAT at the current rates to the price (using an average duty rate for wines at 13-15% alcohol). 

Add a 'Config' tab to the 'winemanager' that allows the average duty rate (and other parameters) to be updated in the config file without having to edit it manually.

Improve the handling of data entered into the boxes when it matches data that are already in the database. Currently it checks the first letter and gives a list of matching wines, but as soon as a second letter is typed, no wines are listed.

Reorganise the fields in the 'Add Wine' tab such that they come in the following order:
1 Wine name
2 Type
3 Region
4 Producer
5 Vintage
6 Bottles
7 Location
8 Price
9 Status
10 Size
11 Vendor
12 Bracket
13 Drink
14 Score
15 Notes
16 Current price
Note that the 'Date updated' field should be populated automatically based on the current date when data are entered into the database.

Add a 'Resolve' tab. This lists wines from the 'drunk' table and the number of bottles drunk. That number can then be increased or reduced by the user. There should also be a 'Resolve' button that reduces the number of bottles in the 'collection' table for this wine by the amount selected and reduces the number in the 'drunk' table by the same amount. If the number in the 'drunk' table is zero, this tuple is deleted from the 'drunk' table. There should also be a 'delete' button to remove a row from the 'drunk' table without resolving it. At the bottom, provide a 'Resolve all' button that has the effect of clicking the 'Resolve' button for each entry.

The 'Resolve' tab should not show where the wine is held, but should show the year. Note that only wines held 'at home' can be drunk. Once that's done, add an 'Exit' button to the bottom left of each tab, then commit and push.

change remove.cgi and wine.tt so Remove only works for wines at home

Add the ability to add default values for each of the values in the config. These would appear on launching the software.

The 'Clear' button on 'Add Wine' should clear the form completely. Add a 'Reset' button that sets the form back to any defaults that have been set.

In the winemanager 'Withdraw Wine' tab, remove the Producer column and add a location column as the last column

Add an 'Import' tab to the winemanager. This should import a CSV file in which the columns can come in any order with headers in the first row (upper, lower or mixed case) to give the meaning of the column. There should be 3 buttons below the 'tab' buttons to spacify the 'status' ('In Bond', 'Duty-Paid Storage', 'At Home'). This should accept all of the fields present in the 'Add Wine' page and should document the legal columns names on the page. The wine's name, type, region, and number of bottles should be required fields with all others optional. The size should default to a standard 75cl bottle if not specified.

  
For in-bond wines, the location will be the name of the merchant. Consequently, whether 'Location' or 'Merchant' is specified when a CSV file is loaded as 'In bond', then both database fields should be populated. Line 56: Modify the location field in the database to allow 30 characters. Line 18: modify the score field to hold 120 characters. Line 35: round to the nearest integer bottle size if within 0.1 of a bottle.  Change "N&P" in the current vendor list to "Nickolls&Perks". Make Updated an importable field (unlike in the 'Add Wine' form)

Change all the dates to the 2026-12-22 format then commit and push

The 'Withdraw Wine' table should indicate the type of the wine using the same colour scheme used for the pie charts in the web interface. Make each column of the table sortable by clicking on the table headers.

Add an 'Edit' tab. This should provide a full list of the wines in the database and then, clicking a wine will bring up a form where all fields can be modified. The full list should have an 'Exit' button at the bottom left. The edit form should have an 'Exit' button bottom left and 'Cancel' and 'Save' buttons bottom right.

When the winemanager window doesn't have focus the name of the active tab is obvious (the others have a paler grey), but when the window has focus the active tab name isn't shown differently from the others. When I hover over a tab it has a paler background. Make this the case for whatever tab is active as well and change the active tab name to be in bold.

When the winemanager window doesn't have focus the name of the active tab is obvious (the others have a paler grey), but when the window has focus the active tab name isn't shown differently from the others. When I hover over a tab it has a paler background. Make this the case for whatever tab is active as well and change the active tab name to be in bold.

Back to the web site, I have renamed scrollable.tt to everything.tt and made the 'In Bond' button and
  navbar link to a currently non-existant inbond.cgi. The following instructions will relate to the web
  site.

The Region tables for individual regions should show wines that are not 'At Home' with a light grey background (or similar to fit with the colour scheme). Make these tables sortable on a column by clicking on the table headers.

Three things: (1) The shading for not-'At Home' wines is not showing up. (2) Rather than just saying 'In bond' when hovering over a not-'At Home' wine, show the 'Location'. (3) The sortable headings should not be obvious buttons - just clickable titles.

On Region tables for individual regions, add a button to Hide/Show not-'At Home' wines.

When the height of the window is small, we now have a scroll bar on the browser as well as on the table. I believe this is because of the additional information line and Show/Hide button.

Add the navbar to the 'Everything' table and style the page so it looks like the other tables and make it sortable on a column by clicking on the table headers.

Add linkes from the wine names to the wine pages.

The headings are missing the 'Wine name' heading

Make the wine name the first column

By default, exclude the wines that are all-drunk from the 'Everything' table, but add a button to show/hide the all-drunk wines, shading them as done on the Region tables for wines that were not-at-home.

The button to show/hide wines that are all drunk is not showing up on the everything page

Create the inbond.cgi page with styling to match the other pages. This should:
1. Provide a table of wines stored in-bond including: wine name, vintage, drinking window, location, price per 6 bottles, price per 12 bottles, amount of duty + VAT to pay on the actual number of bottles. The table should be sortable by clicking on the column headers. The wine names should be clickable to go to the relevant wine page.
2. Below the table should be the total of the price for all the bottles, the amount of duty and VAT to pay and the total value including all taxes.
3. Provide a set of pie-charts (similar to the statistics page) as follows:
a) Wines in bond by region
b) Bottles in bond by region
c) Wines in bond by location
d) Bottles in bond by location
e) Wines in bond by type
f) Bottles in bond by type



----------------------------------------------------------------------

Todo
====

Restart with
claude --resume 3444249d-74e7-41c8-a495-fdf61f0fd8ca


  




Provide an instruction document on how to install and configure the system.

----------------------------------------------------------------------
Setup
=====

Create a user with:
   adduser.pl /home/httpd/html/winetracker/.htpasswd <your-username>
   sudo chown apache:apache /home/httpd/html/winetracker/.htpasswd
   sudo chown apache:apache /home/httpd/html/winetracker/.htsecret

