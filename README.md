WineTracker
===========

V1.0 Andrew C.R. Martin (c) 2026
--------------------------------

WineTracker is a database for tracking and managing a collection of
wine.  Data are stored in a PostgreSQL database and it is driven by
the wines in the collection - none of the information on regions,
vendors, locations, etc. is hard-coded. The current version is
designed for Linux, but it should be straightforward to port to
Windows or Mac. 

WineTracker has two interfaces:

1. **The web interface** - this allows browsing and searching of the
collection and, if logged in, removing wines from the collection when
they are drunk.

2. **WineManager** - A desktop program for adding, changing, importing
and moving wines out of bond.

### Installing WineTracker

Details of how to install WineTracker are in
[INSTALL.md](./INSTALL.md).

Briefly, you can run the `./install.sh` script which will install and
missing packages (on Fedora, RHEL and equivalents, Debian, Ubuntu, and
any distributions based on them. Alternatively, it can be done
manually (details in [INSTALL.md](./INSTALL.md)). Note that you must
install as a normal user (not as root), but *sudo* access is needed to
install the packages and to initialize the database.

Once this is done, the `winemanager` software will create the
database, setup from where logins can be done, users who can log
in, etc. `winemanager` is also used to add wines to the collection -
either from a CSV file or individually through a form (see below).

[INSTALL.md](./INSTALL.md) also provides information on uninstalling
the spotware.

### WineManager

As well as setting up the database, user logins, and network access
rules, **WineManager** is used to load wine data into the database
(either through a CSV file, or individually) and to transfer wines
stored in bond, to stored at home. It also allows defaults for the
`Add Wine` tab to be set (so if, for example, you mostly collect red
Bordeaux, these can be set as defaults).

Configuration is done through the relevant tabs - information on where
the configuration information is stored can be found in the
[INSTALL.md](./INSTALL.md) document.

**WineManager** has tabs as follows:

* **Add wine** tab: one wine at a time. The pull-downs suggest names already in the
  database.

* **Import** tab: a whole spreadsheet, saved as a CSV file.
  * **The file:** its first row names the columns, in any order and any case. The tab
    lists the names it accepts: *Wine name*, *Type*, *Region*, *Bottles* (or *Cases*),
    *Vintage*, *Price* (or *Case price*), *Location*, *Vendor* (or *Merchant*), *Size*,
    *Drink*, *Score*, *Notes* and others.
  * **Where the wines are:** buttons at the top say whether they are in bond, in
    duty-paid storage or at home.
  * **Checking first:** every row is checked before anything is added, and problems are
    listed by line number.

* **Edit** tab: change any wine.

* **Withdraw Wine** tab: move wine home from bond or storage, adding duty and VAT.

* **Config** tab: the duty rate, strength, VAT and bottle sizes (shared with the web
  site), the status names, and the Add wine defaults.

* **Setup** tab: the database, the web site's settings, the users who can log in to
  the web site, and the networks logins work from ([section 5](#5-logins)).
* **Resolve** tab: take bottles removed on the web site (recorded as drunk) off the
  collection.

